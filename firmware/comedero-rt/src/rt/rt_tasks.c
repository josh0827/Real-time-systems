/**
 * @file    rt_tasks.c
 * @brief   Los hilos del comedero, el paro, el supervisor del watchdog y las
 *          estadisticas de tiempo real.
 *
 * El superloop de comedero-firmware llamaba en cada vuelta a todas las Update.
 * Aqui cada grupo de Update es una tarea con su periodo T, su deadline D y su
 * prioridad (deadline monotonic: menor D, mas prioridad; el paro va arriba de
 * todo por criticidad y porque su C es de microsegundos).
 *
 *   prio  tarea        T        D        que hace
 *   ISR   pasos        625 us*  625 us   un paso del motor y la rampa (TIM2)
 *   ISR   ultrasonido  60 ms    -        capturas del HC-SR04 (TIM3)
 *   1     paro         espor.   5 ms     S1 con el motor activo: EN alto y enclava
 *   2     display      2 ms     2 ms     un digito del 7 segmentos
 *   3     botones      5 ms     5 ms     antirrebote
 *   4     dosificador  10 ms    10 ms    FSM del dosificador
 *   5     interfaz     20 ms    20 ms    menu, LED, zumbador
 *   6     nivel        60 ms    60 ms    mediana del HC-SR04 (lo despierta TIM3)
 *   7     supervisor   100 ms   100 ms   alimenta el IWDG si todas reportan
 *   8     oled         50 ms    100 ms   envia por I2C las paginas que cambiaron
 *   9     reloj        200 ms   200 ms   RTC y horarios
 *   10    ajustes      100 ms   1 s      guarda en flash
 *   11    consola      evento   -        comandos
 *   12    carga        10 ms    -        carga sintetica (experimentos)
 *   14    registro     -        -        vacia el log por la UART
 *   (*) a la velocidad de crucero, 1600 pasos/s.
 *
 * Cada tarea periodica duerme hasta un instante absoluto (no k_msleep): el
 * periodo no se alarga con lo que dura el trabajo. Si un trabajo llega tarde
 * no duerme (trampa del lab 6: dormir hasta un instante pasado espera al
 * siguiente tick) y, si se salto liberaciones enteras, las cuenta como fallos.
 */
#include "rt.h"

#include <stdlib.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/watchdog.h>
#include <zephyr/drivers/hwinfo.h>
#include <zephyr/debug/thread_analyzer.h>
#include <soc.h>

#include "app_clock.h"
#include "app_feeder.h"
#include "app_level.h"
#include "app_schedule.h"
#include "app_settings.h"
#include "app_status.h"
#include "app_ui.h"
#include "drv_buttons.h"
#include "drv_buzzer.h"
#include "drv_display7.h"
#include "drv_log.h"
#include "drv_oled.h"
#include "drv_stepper.h"
#include "drv_store.h"
#include "drv_ultrasonic.h"

/* ---------------- Prioridades ---------------- */
#define PRIO_PARO      1
#define PRIO_DISPLAY   2
#define PRIO_BOTONES   3
#define PRIO_DOSIF     4
#define PRIO_UI        5
#define PRIO_NIVEL     6
#define PRIO_SUPERV    7
#define PRIO_OLED      8
#define PRIO_RELOJ     9
#define PRIO_AJUSTES   10
#define PRIO_CONSOLA   11
#define PRIO_CARGA     12
#define PRIO_REGISTRO  14

#define ESTOP_REARM_MS      100u     /* S1 suelto este tiempo para desenclavar */
#define ESTOP_DEBOUNCE_MS   30
#define HOLD_MAX_MS         100u
#define NO_PIN              RT_INSTR_COUNT

struct rt_task rt_tasks[T_COUNT] = {
	[T_PARO]     = { .name = "paro",        .prio = PRIO_PARO,     .period_us = 0,       .deadline_us = 5000 },
	[T_DISPLAY]  = { .name = "display",     .prio = PRIO_DISPLAY,  .period_us = 2000,    .deadline_us = 2000,    .watch_ms = 500 },
	[T_BOTONES]  = { .name = "botones",     .prio = PRIO_BOTONES,  .period_us = 5000,    .deadline_us = 5000,    .watch_ms = 500 },
	[T_DOSIF]    = { .name = "dosificador", .prio = PRIO_DOSIF,    .period_us = 10000,   .deadline_us = 10000,   .watch_ms = 500 },
	[T_UI]       = { .name = "interfaz",    .prio = PRIO_UI,       .period_us = 20000,   .deadline_us = 20000,   .watch_ms = 500 },
	[T_NIVEL]    = { .name = "nivel",       .prio = PRIO_NIVEL,    .period_us = 60000,   .deadline_us = 60000,   .watch_ms = 500 },
	[T_SUPERV]   = { .name = "supervisor",  .prio = PRIO_SUPERV,   .period_us = 100000,  .deadline_us = 100000 },
	[T_OLED]     = { .name = "oled",        .prio = PRIO_OLED,     .period_us = 50000,   .deadline_us = 100000,  .watch_ms = 2000 },
	[T_RELOJ]    = { .name = "reloj",       .prio = PRIO_RELOJ,    .period_us = 200000,  .deadline_us = 200000,  .watch_ms = 1000 },
	[T_AJUSTES]  = { .name = "ajustes",     .prio = PRIO_AJUSTES,  .period_us = 100000,  .deadline_us = 1000000, .watch_ms = 2000 },
	[T_CONSOLA]  = { .name = "consola",     .prio = PRIO_CONSOLA },
	[T_CARGA]    = { .name = "carga",       .prio = PRIO_CARGA,    .period_us = 10000 },
	[T_REGISTRO] = { .name = "registro",    .prio = PRIO_REGISTRO },
};

/* ======================================================================== */
/* Instrumentacion                                                          */
/* ======================================================================== */

#define INSTR_PIN(lbl) GPIO_DT_SPEC_GET(DT_NODELABEL(lbl), gpios)

static const struct gpio_dt_spec s_instr[RT_INSTR_COUNT] = {
	[RT_INSTR_PARO]    = INSTR_PIN(instr_paro),
	[RT_INSTR_PASOS]   = INSTR_PIN(instr_pasos),
	[RT_INSTR_DISP]    = INSTR_PIN(instr_disp),
	[RT_INSTR_BOTONES] = INSTR_PIN(instr_botones),
	[RT_INSTR_DOSIF]   = INSTR_PIN(instr_dosif),
	[RT_INSTR_UI]      = INSTR_PIN(instr_ui),
	[RT_INSTR_CERROJO] = INSTR_PIN(instr_cerrojo),
	[RT_INSTR_CARGA]   = INSTR_PIN(instr_carga),
};

void rt_instr_init(void)
{
	for (int i = 0; i < RT_INSTR_COUNT; i++) {
		(void)gpio_pin_configure_dt(&s_instr[i], GPIO_OUTPUT_INACTIVE);
	}
}

void rt_instr_set(enum rt_instr pin, int value)
{
	if (pin < RT_INSTR_COUNT) {
		(void)gpio_pin_set_dt(&s_instr[pin], value);
	}
}

void rt_dwt_init(void)
{
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
	DWT->CYCCNT = 0u;
	DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

uint32_t rt_dwt_now(void)
{
	return DWT->CYCCNT;
}

/* ======================================================================== */
/* Medida de cada trabajo                                                   */
/* ======================================================================== */

struct rt_job {
	uint64_t release_cyc;
	uint64_t exec0;          /* CPU del hilo al empezar: C = lo que gasto este trabajo */
};

static uint64_t thread_exec_cycles(void)
{
	k_thread_runtime_stats_t st;

	(void)k_thread_runtime_stats_get(k_current_get(), &st);
	return st.execution_cycles;
}

static atomic_t s_miss_beep;

static void on_miss(struct rt_task *t, uint32_t r_cyc)
{
	BSP_Led_Set(BSP_LED_2, true);                    /* D2 fijo: hubo un fallo */
	atomic_set(&s_miss_beep, 1);
	if (!t->miss_logged) {
		t->miss_logged = true;
		DRV_Log_Printf("deadline perdido: %s R=%u us > D=%u us\n", t->name,
			       rt_cyc_to_us(r_cyc), t->deadline_us);
	}
}

static void job_start(enum rt_task_id id, struct rt_job *j, uint64_t release_cyc,
		      enum rt_instr pin)
{
	struct rt_task *t = &rt_tasks[id];
	uint64_t start = k_cycle_get_64();

	j->release_cyc = release_cyc;
	if (start > release_cyc) {
		uint32_t lat = (uint32_t)(start - release_cyc);

		if (lat > t->lat_max_cyc) {
			t->lat_max_cyc = lat;
		}
	}
	j->exec0 = thread_exec_cycles();
	rt_instr_set(pin, 1);
}

static void job_end(enum rt_task_id id, struct rt_job *j, enum rt_instr pin)
{
	struct rt_task *t = &rt_tasks[id];
	uint32_t r, c;

	rt_instr_set(pin, 0);
	c = (uint32_t)(thread_exec_cycles() - j->exec0);
	r = (uint32_t)(k_cycle_get_64() - j->release_cyc);
	t->c_sum_cyc += c;
	if (c > t->c_max_cyc) {
		t->c_max_cyc = c;
	}
	t->jobs++;
	t->r_sum_cyc += r;
	if (r > t->r_max_cyc) {
		t->r_max_cyc = r;
	}
	if ((t->deadline_us != 0u) && (r > (uint32_t)k_us_to_cyc_ceil64(t->deadline_us))) {
		t->misses++;
		on_miss(t, r);
	}
	t->last_ok_ms = k_uptime_get_32();
}

/* Bucle de una tarea periodica. 'body' recibe el instante de liberacion en ms
 * (multiplo exacto del periodo: los drivers que cuentan tiempo, como el
 * antirrebote, ven siempre 5 ms justos entre llamadas). */
static void periodic(enum rt_task_id id, enum rt_instr pin, void (*body)(uint32_t release_ms))
{
	struct rt_task *t = &rt_tasks[id];
	const int64_t period = (int64_t)k_us_to_ticks_floor64(t->period_us);
	int64_t next = (k_uptime_ticks() / period + 1) * period;

	for (;;) {
		struct rt_job j;
		int64_t now = k_uptime_ticks();

		if (next > now) {
			k_sleep(K_TIMEOUT_ABS_TICKS(next));
		} else if (now >= next + period) {
			int64_t skipped = (now - next) / period;   /* liberaciones perdidas enteras */

			/* Como en job_end(): una tarea sin deadline (la carga) no falla.
			 * Antes, al guardar en flash (21 ms en prio 10) la carga saltaba
			 * una liberacion y encendia D2 y el zumbador sin motivo. */
			if (t->deadline_us != 0u) {
				t->misses += (uint32_t)skipped;
				on_miss(t, (uint32_t)k_ticks_to_cyc_floor64(now - next));
			}
			next += skipped * period;
		}
		job_start(id, &j, k_ticks_to_cyc_floor64(next), pin);
		body((uint32_t)k_ticks_to_ms_floor64(next));
		job_end(id, &j, pin);
		next += period;
	}
}

/* Gasta 'us' microsegundos de CPU del propio hilo. Si otro hilo lo expropia,
 * tarda mas en tiempo de pared, como un calculo de verdad. (k_busy_wait mide
 * tiempo de pared: una seccion critica hecha con el no se alarga cuando la
 * expropian, y entonces mutex y sem dan lo mismo.) */
static void cpu_burn_us(uint32_t us)
{
	k_thread_runtime_stats_t st;
	uint64_t goal;

	(void)k_thread_runtime_stats_get(k_current_get(), &st);
	goal = st.execution_cycles + k_us_to_cyc_ceil64(us);
	do {
		(void)k_thread_runtime_stats_get(k_current_get(), &st);
	} while (st.execution_cycles < goal);
}

/* ======================================================================== */
/* Paro: S1 con el motor activo                                             */
/* ======================================================================== */

static K_SEM_DEFINE(s_estop_sem, 0, 1);
static volatile uint64_t s_estop_isr_cyc;
static atomic_t s_estop_pending;               /* el dosificador debe cancelar la tanda */
static uint32_t s_estop_count;                 /* paros con el motor activo */
static uint32_t s_estop_idle;                  /* pulsaciones de S1 con el motor parado */
static struct gpio_callback s_s1_cb;

static void s1_isr(const struct device *dev, struct gpio_callback *cb, uint32_t pins)
{
	ARG_UNUSED(dev);
	ARG_UNUSED(cb);
	ARG_UNUSED(pins);
	if (k_sem_count_get(&s_estop_sem) == 0u) {
		s_estop_isr_cyc = k_cycle_get_64();      /* primer flanco: desde aqui cuenta R */
		k_sem_give(&s_estop_sem);
	}
}

void rt_estop_soft(void)
{
	s_estop_isr_cyc = k_cycle_get_64();
	k_sem_give(&s_estop_sem);
}

bool rt_estop_latched(void)
{
	return DRV_Stepper_EStopLatched();
}

uint32_t rt_estop_count(void)
{
	return s_estop_count;
}

/* Sin el cerrojo de la APP: el paro no espera a nadie. */
static void paro_thread(void *a, void *b, void *c)
{
	for (;;) {
		struct rt_job j;
		bool active;
		uint32_t r_us;

		(void)k_sem_take(&s_estop_sem, K_FOREVER);
		job_start(T_PARO, &j, s_estop_isr_cyc, RT_INSTR_PARO);
		active = DRV_Stepper_EStop();          /* EN alto aqui: fin del camino duro */
		if (active) {
			DRV_Buttons_Suppress(BSP_BTN_S1);   /* que al soltar no sea un OK */
			atomic_set(&s_estop_pending, 1);
		}
		job_end(T_PARO, &j, RT_INSTR_PARO);

		r_us = rt_cyc_to_us(k_cycle_get_64() - j.release_cyc);
		if (active) {
			s_estop_count++;
			DRV_Log_Printf("PARO: motor sin corriente (R=%u us)\n", r_us);
		} else {
			s_estop_idle++;
		}
		k_sleep(K_MSEC(ESTOP_DEBOUNCE_MS));    /* rebotes del mismo toque */
		k_sem_reset(&s_estop_sem);
	}
}

/* ======================================================================== */
/* Cuerpos de las tareas                                                    */
/* ======================================================================== */

static void display_body(uint32_t ms)
{
	DRV_Disp7_Update(ms);
}

static void botones_body(uint32_t ms)
{
	DRV_Buttons_Update(ms);
}

static uint32_t s_rearm_t0;
static bool s_rearm_wait;

static void dosif_body(uint32_t ms)
{
	uint32_t now;

	ARG_UNUSED(ms);
	app_lock(T_DOSIF);
	now = k_uptime_get_32();              /* con el cerrojo: tiempos monotonos para la APP */
	if (atomic_cas(&s_estop_pending, 1, 0)) {
		APP_Feeder_Cancel();
		APP_Status_Sound(APP_SOUND_ERROR);
		DRV_Log_Printf("paro: tanda cancelada; suelta S1 para rearmar\r\n");
		s_rearm_wait = false;
	}
	APP_Feeder_Update(now);

	/* Desenclava cuando la tanda ya se cancelo y S1 lleva 100 ms suelto. */
	if (DRV_Stepper_EStopLatched() && (atomic_get(&s_estop_pending) == 0)) {
		if (BSP_Button_IsPressed(BSP_BTN_S1)) {
			s_rearm_wait = false;
		} else if (!s_rearm_wait) {
			s_rearm_wait = true;
			s_rearm_t0   = now;
		} else if ((uint32_t)(now - s_rearm_t0) >= ESTOP_REARM_MS) {
			DRV_Stepper_ClearEStop();
			s_rearm_wait = false;
		}
	}
	app_unlock(T_DOSIF);
}

static volatile bool s_hang;

static void ui_body(uint32_t ms)
{
	uint32_t now;

	ARG_UNUSED(ms);
	while (s_hang) {
		/* Prueba del watchdog: la interfaz se queda girando aqui para siempre
		 * y ahoga a todo lo que tiene menos prioridad, el supervisor incluido. */
	}
	app_lock(T_UI);
	now = k_uptime_get_32();
	APP_UI_Update(now);
	APP_Status_Update(now);
	DRV_Buzzer_Update(now);
	if (atomic_cas(&s_miss_beep, 1, 0)) {
		APP_Status_Sound(APP_SOUND_ERROR);
	}
	app_unlock(T_UI);
}

void rt_hang_ui(void)
{
	s_hang = true;
}

static void oled_body(uint32_t ms)
{
	app_lock(T_OLED);
	DRV_OLED_Snapshot();
	app_unlock(T_OLED);
	DRV_OLED_Update(ms);                  /* I2C sin el cerrojo: el hilo duerme */
}

static volatile uint32_t s_hold_ms;

void rt_hold_set(uint32_t ms)
{
	s_hold_ms = MIN(ms, HOLD_MAX_MS);
}

uint32_t rt_hold_ms(void)
{
	return s_hold_ms;
}

static void reloj_body(uint32_t ms)
{
	uint32_t now;

	ARG_UNUSED(ms);
	app_lock(T_RELOJ);
	if (s_hold_ms != 0u) {
		cpu_burn_us(s_hold_ms * 1000u);   /* experimento: seccion critica larga */
	}
	now = k_uptime_get_32();
	APP_Clock_Update(now);
	APP_Schedule_Update(now);
	app_unlock(T_RELOJ);
}

static void ajustes_body(uint32_t ms)
{
	app_lock(T_AJUSTES);
	APP_Settings_Update(k_uptime_get_32());
	app_unlock(T_AJUSTES);
	DRV_Store_Update(ms);                 /* borrado y escritura sin el cerrojo */
}

/* ---------------- Nivel: lo despierta la ISR del HC-SR04 ---------------- */

static K_SEM_DEFINE(s_level_sem, 0, 1);
static volatile uint64_t s_level_isr_cyc;

static void level_notify(void)
{
	s_level_isr_cyc = k_cycle_get_64();
	k_sem_give(&s_level_sem);
}

static void nivel_thread(void *a, void *b, void *c)
{
	for (;;) {
		struct rt_job j;

		(void)k_sem_take(&s_level_sem, K_FOREVER);
		job_start(T_NIVEL, &j, s_level_isr_cyc, NO_PIN);
		app_lock(T_NIVEL);
		APP_Level_Update(k_uptime_get_32());
		app_unlock(T_NIVEL);
		job_end(T_NIVEL, &j, NO_PIN);
	}
}

/* ---------------- Supervisor del watchdog ---------------- */

#if defined(CONFIG_COMEDERO_WATCHDOG)
static const struct device *const s_wdt = DEVICE_DT_GET(DT_NODELABEL(iwdg));
static int s_wdt_channel = -1;
#endif
static bool s_wdt_reset_at_boot;
static bool s_superv_logged;

bool rt_watchdog_reset_at_boot(void)
{
	return s_wdt_reset_at_boot;
}

static void superv_body(uint32_t ms)
{
	uint32_t now = k_uptime_get_32();
	const struct rt_task *late = NULL;

	ARG_UNUSED(ms);
	for (int i = 0; i < T_COUNT; i++) {
		const struct rt_task *t = &rt_tasks[i];

		if ((t->watch_ms != 0u) && ((uint32_t)(now - t->last_ok_ms) > t->watch_ms)) {
			late = t;
			break;
		}
	}
	if (late == NULL) {
#if defined(CONFIG_COMEDERO_WATCHDOG)
		if (s_wdt_channel >= 0) {
			(void)wdt_feed(s_wdt, s_wdt_channel);
		}
#endif
		s_superv_logged = false;
	} else if (!s_superv_logged) {
		s_superv_logged = true;
		DRV_Log_Printf("supervisor: '%s' lleva %u ms sin terminar un trabajo: no alimento el watchdog\n",
			       late->name, (unsigned)(now - late->last_ok_ms));
	}
}

/* ---------------- Carga sintetica ---------------- */

static volatile uint32_t s_load_pct;
static volatile int s_load_prio = PRIO_CARGA;

void rt_load_set(uint32_t pct, int prio)
{
	s_load_pct = MIN(pct, 100u);
	if ((prio >= 1) && (prio <= 14) && (rt_tasks[T_CARGA].tid != NULL)) {
		s_load_prio = prio;
		rt_tasks[T_CARGA].prio = prio;
		k_thread_priority_set(rt_tasks[T_CARGA].tid, prio);
	}
}

uint32_t rt_load_pct(void)
{
	return s_load_pct;
}

int rt_load_prio(void)
{
	return s_load_prio;
}

/* Gasta pct % de CPU de cada ventana de 10 ms. */
static void carga_body(uint32_t ms)
{
	ARG_UNUSED(ms);
	if (s_load_pct != 0u) {
		cpu_burn_us(s_load_pct * 100u);
	}
}

/* ======================================================================== */
/* Hilos                                                                    */
/* ======================================================================== */

static void display_thread(void *a, void *b, void *c)  { periodic(T_DISPLAY, RT_INSTR_DISP, display_body); }
static void botones_thread(void *a, void *b, void *c)  { periodic(T_BOTONES, RT_INSTR_BOTONES, botones_body); }
static void dosif_thread(void *a, void *b, void *c)    { periodic(T_DOSIF, RT_INSTR_DOSIF, dosif_body); }
static void ui_thread(void *a, void *b, void *c)       { periodic(T_UI, RT_INSTR_UI, ui_body); }
static void superv_thread(void *a, void *b, void *c)   { periodic(T_SUPERV, NO_PIN, superv_body); }
static void oled_thread(void *a, void *b, void *c)     { periodic(T_OLED, NO_PIN, oled_body); }
static void reloj_thread(void *a, void *b, void *c)    { periodic(T_RELOJ, NO_PIN, reloj_body); }
static void ajustes_thread(void *a, void *b, void *c)  { periodic(T_AJUSTES, NO_PIN, ajustes_body); }
static void carga_thread(void *a, void *b, void *c)    { periodic(T_CARGA, RT_INSTR_CARGA, carga_body); }

static void registro_thread(void *a, void *b, void *c)
{
	for (;;) {
		DRV_Log_Drain();
	}
}

extern void rt_console_thread(void *a, void *b, void *c);

#define RT_THREAD(name, stack, entry, prio) \
	K_THREAD_DEFINE(name, stack, entry, NULL, NULL, NULL, prio, 0, SYS_FOREVER_MS)

RT_THREAD(tid_paro,     1280, paro_thread,       PRIO_PARO);
RT_THREAD(tid_display,   768, display_thread,    PRIO_DISPLAY);
RT_THREAD(tid_botones,   768, botones_thread,    PRIO_BOTONES);
RT_THREAD(tid_dosif,    1536, dosif_thread,      PRIO_DOSIF);
RT_THREAD(tid_ui,       2048, ui_thread,         PRIO_UI);
RT_THREAD(tid_nivel,    1024, nivel_thread,      PRIO_NIVEL);
RT_THREAD(tid_superv,   1280, superv_thread,     PRIO_SUPERV);
RT_THREAD(tid_oled,     1280, oled_thread,       PRIO_OLED);
RT_THREAD(tid_reloj,    1280, reloj_thread,      PRIO_RELOJ);
RT_THREAD(tid_ajustes,  1280, ajustes_thread,    PRIO_AJUSTES);
RT_THREAD(tid_consola,  2048, rt_console_thread, PRIO_CONSOLA);
RT_THREAD(tid_carga,     768, carga_thread,      PRIO_CARGA);
RT_THREAD(tid_registro,  768, registro_thread,   PRIO_REGISTRO);

/* ======================================================================== */
/* Arranque                                                                 */
/* ======================================================================== */

static uint64_t s_stats_t0;
static uint64_t s_exec_base[T_COUNT];
static uint64_t s_idle_base;

void rt_start(void)
{
	const k_tid_t tids[T_COUNT] = {
		tid_paro, tid_display, tid_botones, tid_dosif, tid_ui, tid_nivel, tid_superv,
		tid_oled, tid_reloj, tid_ajustes, tid_consola, tid_carga, tid_registro,
	};
	const struct gpio_dt_spec *s1 = BSP_Button_Spec(BSP_BTN_S1);
	uint32_t cause = 0u;
	uint32_t now = k_uptime_get_32();

	if ((hwinfo_get_reset_cause(&cause) == 0) && ((cause & RESET_WATCHDOG) != 0u)) {
		s_wdt_reset_at_boot = true;
		DRV_Log_Printf("*** Reinicio por el watchdog: un hilo dejo de reportar ***\n");
	}
	(void)hwinfo_clear_reset_cause();

	for (int i = 0; i < T_COUNT; i++) {
		rt_tasks[i].tid = tids[i];
		rt_tasks[i].last_ok_ms = now;
		k_thread_name_set(tids[i], rt_tasks[i].name);
	}

	DRV_Ultra_SetNotify(level_notify);

	(void)gpio_pin_interrupt_configure_dt(s1, GPIO_INT_EDGE_TO_ACTIVE);
	gpio_init_callback(&s_s1_cb, s1_isr, BIT(s1->pin));
	(void)gpio_add_callback(s1->port, &s_s1_cb);

#if defined(CONFIG_COMEDERO_WATCHDOG)
	if (device_is_ready(s_wdt)) {
		const struct wdt_timeout_cfg cfg = {
			.window = { .min = 0u, .max = CONFIG_COMEDERO_WDT_TIMEOUT_MS },
			.callback = NULL,
			.flags = WDT_FLAG_RESET_SOC,
		};

		s_wdt_channel = wdt_install_timeout(s_wdt, &cfg);
		if ((s_wdt_channel < 0) || (wdt_setup(s_wdt, WDT_OPT_PAUSE_HALTED_BY_DBG) != 0)) {
			DRV_Log_Printf("watchdog: no se pudo configurar (%d)\n", s_wdt_channel);
			s_wdt_channel = -1;
		} else {
			DRV_Log_Printf("watchdog: IWDG a %u ms, lo alimenta el supervisor\n",
				       CONFIG_COMEDERO_WDT_TIMEOUT_MS);
		}
	}
#endif

	rt_stats_clear();
	for (int i = 0; i < T_COUNT; i++) {
		k_thread_start(tids[i]);
	}
}

/* ======================================================================== */
/* Informes                                                                 */
/* ======================================================================== */

void rt_stats_clear(void)
{
	k_thread_runtime_stats_t st;
	uint32_t c, m;

	for (int i = 0; i < T_COUNT; i++) {
		struct rt_task *t = &rt_tasks[i];

		t->jobs = t->misses = 0u;
		t->c_sum_cyc = 0u;
		t->c_max_cyc = 0u;
		t->r_sum_cyc = 0u;
		t->r_max_cyc = t->lat_max_cyc = 0u;
		t->wait_max_cyc = t->hold_max_cyc = 0u;
		t->miss_logged = false;
		if ((t->tid != NULL) && (k_thread_runtime_stats_get(t->tid, &st) == 0)) {
			s_exec_base[i] = st.execution_cycles;
		}
	}
	if (k_thread_runtime_stats_all_get(&st) == 0) {
		s_idle_base = st.idle_cycles;
	}
	s_stats_t0 = k_cycle_get_64();
	s_estop_count = s_estop_idle = 0u;
	DRV_Stepper_IsrStats(&c, &m, true);
	DRV_Ultra_IsrStats(&c, &m, true);
	BSP_Led_Set(BSP_LED_2, false);
}

/* Porcentaje con una decimal, sin coma flotante. */
static void pct10(uint64_t part, uint64_t whole, unsigned *ent, unsigned *dec)
{
	uint64_t x = (whole == 0u) ? 0u : (part * 1000u) / whole;

	*ent = (unsigned)(x / 10u);
	*dec = (unsigned)(x % 10u);
}

void rt_stats_print(void)
{
	k_thread_runtime_stats_t st;
	uint64_t wall = k_cycle_get_64() - s_stats_t0;
	uint32_t c, m;
	unsigned e, d;

	DRV_Log_Printf("\nventana: %u ms; cerrojo: %s; carga: %u %% en prio %d; retener: %u ms\n",
		       rt_cyc_to_us(wall) / 1000u, rt_lock_mode_name(rt_lock_get_mode()),
		       rt_load_pct(), rt_load_prio(), rt_hold_ms());
	DRV_Log_Printf("tarea        pr  T(ms)  D(ms) trabajos fallos Cmax(us) Cmed(us) Rmax(us) Rmed(us) lat(us)  B(us) sec(us)  CPU%%\n");
	for (int i = 0; i < T_COUNT; i++) {
		const struct rt_task *t = &rt_tasks[i];
		uint64_t exec = 0u;
		uint32_t n = t->jobs;

		if ((t->tid != NULL) && (k_thread_runtime_stats_get(t->tid, &st) == 0)) {
			exec = st.execution_cycles - s_exec_base[i];
		}
		pct10(exec, wall, &e, &d);
		DRV_Log_Printf("%-12s %2d %6u %6u %8u %6u %8u %8u %8u %8u %7u %6u %7u %3u.%u\n",
			       t->name, t->prio, t->period_us / 1000u, t->deadline_us / 1000u,
			       n, t->misses, rt_cyc_to_us(t->c_max_cyc),
			       (n != 0u) ? rt_cyc_to_us(t->c_sum_cyc / n) : 0u,
			       rt_cyc_to_us(t->r_max_cyc),
			       (n != 0u) ? rt_cyc_to_us(t->r_sum_cyc / n) : 0u,
			       rt_cyc_to_us(t->lat_max_cyc), rt_cyc_to_us(t->wait_max_cyc),
			       rt_cyc_to_us(t->hold_max_cyc), e, d);
	}
	if (k_thread_runtime_stats_all_get(&st) == 0) {
		pct10(st.idle_cycles - s_idle_base, wall, &e, &d);
		DRV_Log_Printf("CPU libre (idle): %u.%u %%\n", e, d);
	}
	DRV_Stepper_IsrStats(&c, &m, false);
	DRV_Log_Printf("ISR pasos (TIM2): %u veces, peor %u ciclos = %u.%02u us\n", c, m,
		       m / 80u, (m % 80u) * 100u / 80u);
	DRV_Ultra_IsrStats(&c, &m, false);
	DRV_Log_Printf("ISR HC-SR04 (TIM3): %u veces, peor %u ciclos = %u.%02u us\n", c, m,
		       m / 80u, (m % 80u) * 100u / 80u);
	DRV_Log_Printf("paros con motor: %u; S1 sin motor: %u; log perdido: %u\n",
		       s_estop_count, s_estop_idle, DRV_Log_Dropped());
	DRV_Log_Printf("B = espera maxima por el cerrojo; sec = seccion critica mas larga\n");
}

static void stack_cb(struct thread_analyzer_info *info)
{
	DRV_Log_Printf("%-12s pila %4u / %4u bytes (%u %%)\n", info->name,
		       (unsigned)info->stack_used, (unsigned)info->stack_size,
		       (unsigned)((info->stack_used * 100u) / info->stack_size));
}

void rt_stacks_print(void)
{
	thread_analyzer_run(stack_cb, 0);
}

void rt_status_print(void)
{
	uint32_t served, faults;
	uint8_t pending, pct;
	uint16_t mm;
	bool valid, low, busy;
	const APP_Time_t *t;
	uint8_t hh, mi, ss;
	bool tvalid;

	app_lock(T_CONSOLA);
	served  = APP_Feeder_Served();
	faults  = APP_Feeder_Faults();
	pending = APP_Feeder_Pending();
	busy    = APP_Feeder_IsBusy();
	valid   = APP_Level_IsValid();
	mm      = APP_Level_Mm();
	pct     = APP_Level_Percent();
	low     = APP_Level_IsLow();
	t       = APP_Clock_Now();
	hh = t->hour; mi = t->minute; ss = t->second; tvalid = t->valid;
	app_unlock(T_CONSOLA);

	DRV_Log_Printf("hora %02u:%02u:%02u%s | dosificador %s, pendientes %u, servidas %u, fallos %u\n",
		       hh, mi, ss, tvalid ? "" : " (sin ajustar)", busy ? "ocupado" : "libre",
		       pending, served, faults);
	DRV_Log_Printf("tolva %s: %u mm, %u %%%s | eco %u us | OLED %s\n",
		       valid ? "con lectura" : "SIN LECTURA", mm, pct, low ? " (BAJA)" : "",
		       DRV_Ultra_LastEchoUs(), DRV_OLED_IsOnline() ? "en linea" : "sin respuesta");
	DRV_Log_Printf("paro %s | motor %s | cerrojo %s\n",
		       DRV_Stepper_EStopLatched() ? "ENCLAVADO" : "armado",
		       DRV_Stepper_IsEnabled() ? "con corriente" : "sin corriente",
		       rt_lock_mode_name(rt_lock_get_mode()));
}
