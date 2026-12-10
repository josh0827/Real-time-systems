/**
 * @file    rt.h
 * @brief   Nucleo de tiempo real del comedero: hilos, cerrojo de la APP,
 *          instrumentacion, paro, watchdog y estadisticas.
 *
 * Es lo unico nuevo respecto a comedero-firmware. La capa APP no sabe que
 * existe: cada hilo llama a las mismas funciones Update que llamaba el
 * superloop, con el instante de su liberacion como 'now'.
 */
#ifndef RT_H
#define RT_H

#include <stdbool.h>
#include <stdint.h>
#include <zephyr/kernel.h>
#include "bsp.h"

/* ---------------- Pines de instrumentacion (overlay) ---------------- */
enum rt_instr {
	RT_INSTR_PARO = 0,
	RT_INSTR_PASOS,
	RT_INSTR_DISP,
	RT_INSTR_BOTONES,
	RT_INSTR_DOSIF,
	RT_INSTR_UI,
	RT_INSTR_CERROJO,
	RT_INSTR_CARGA,
	RT_INSTR_COUNT
};

void rt_instr_init(void);
void rt_instr_set(enum rt_instr pin, int value);

/* ---------------- Conjunto de tareas ---------------- */
/* Orden = prioridad (deadline monotonic, con el paro arriba por criticidad). */
enum rt_task_id {
	T_PARO = 0,
	T_DISPLAY,
	T_BOTONES,
	T_DOSIF,
	T_UI,
	T_NIVEL,
	T_SUPERV,
	T_OLED,
	T_RELOJ,
	T_AJUSTES,
	T_CONSOLA,
	T_CARGA,
	T_REGISTRO,
	T_COUNT
};

struct rt_task {
	const char *name;
	int prio;
	uint32_t period_us;     /* 0 = esporadica o por evento */
	uint32_t deadline_us;   /* 0 = sin deadline vigilado */
	uint32_t watch_ms;      /* 0 = el supervisor no la vigila */
	k_tid_t tid;

	/* Estadisticas: solo las escribe el propio hilo. */
	uint32_t jobs;
	uint32_t misses;
	uint64_t c_sum_cyc;     /* suma de CPU gastada por trabajo (C) */
	uint32_t c_max_cyc;     /* peor C observado (incluye las ISR que lo interrumpen) */
	uint64_t r_sum_cyc;     /* suma de tiempos de respuesta */
	uint32_t r_max_cyc;     /* peor tiempo de respuesta: liberacion -> fin */
	uint32_t lat_max_cyc;   /* peor latencia: liberacion -> empieza a correr */
	uint32_t wait_max_cyc;  /* peor espera por el cerrojo de la APP (bloqueo) */
	uint32_t hold_max_cyc;  /* seccion critica mas larga con el cerrojo */
	uint32_t last_ok_ms;    /* ultimo trabajo terminado (para el supervisor) */
	bool miss_logged;
};

extern struct rt_task rt_tasks[T_COUNT];

/* Arranca los hilos (main lo llama al final de la inicializacion). */
void rt_start(void);

/* ---------------- Cerrojo de la APP ---------------- */
/* Todos los hilos que llaman a la capa APP lo toman alrededor de su Update:
 * en el superloop todo era secuencial y la APP no se protege sola. */
enum rt_lock_mode {
	RT_LOCK_MUTEX = 0,   /* k_mutex: herencia de prioridad */
	RT_LOCK_SEM,         /* k_sem binario: sin herencia (inversion sin cota) */
};

void app_lock(enum rt_task_id who);
void app_unlock(enum rt_task_id who);
void rt_lock_set_mode(enum rt_lock_mode mode);
enum rt_lock_mode rt_lock_get_mode(void);
const char *rt_lock_mode_name(enum rt_lock_mode mode);

/* ---------------- Experimentos de la consola ---------------- */
void rt_load_set(uint32_t pct, int prio);   /* carga sintetica: % de cada 10 ms */
uint32_t rt_load_pct(void);
int rt_load_prio(void);
void rt_hold_set(uint32_t ms);              /* el reloj retiene el cerrojo 'ms' */
uint32_t rt_hold_ms(void);
void rt_hang_ui(void);                      /* cuelga la interfaz: prueba del watchdog */

/* ---------------- Paro ---------------- */
void rt_estop_soft(void);                   /* dispara el paro sin el boton */
bool rt_estop_latched(void);
uint32_t rt_estop_count(void);

/* ---------------- Informes ---------------- */
void rt_stats_clear(void);
void rt_stats_print(void);
void rt_stacks_print(void);
void rt_status_print(void);
bool rt_watchdog_reset_at_boot(void);

/* Extension del BSP: el boton S1 lo usa tambien el paro (interrupcion). */
struct gpio_dt_spec;
const struct gpio_dt_spec *BSP_Button_Spec(BSP_Button_t btn);

/* Ciclos del reloj del sistema (80 MHz) a microsegundos. */
static inline uint32_t rt_cyc_to_us(uint64_t cyc)
{
	return (uint32_t)k_cyc_to_us_floor64(cyc);
}

/* Contador de ciclos del nucleo (DWT): para medir lo que dura una ISR. */
void rt_dwt_init(void);
uint32_t rt_dwt_now(void);

#endif /* RT_H */
