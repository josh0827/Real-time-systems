/**
 * @file    drv_stepper.c
 * @brief   A4988 con TIM2 en PWM modo 2, portado de la HAL a registros + Zephyr.
 *
 * La logica es la del original: el temporizador cuenta a 1 MHz, la salida
 * STEP queda alta los ultimos STEP_PULSE_US de cada periodo y la interrupcion
 * de actualizacion cuenta el paso y carga el periodo del siguiente (rampa
 * trapezoidal, ARR y CCR3 con precarga). Cambia solo como se configura:
 * pines por pinctrl desde el devicetree, IRQ con IRQ_CONNECT, DIR y EN con la
 * API GPIO de Zephyr.
 *
 * Nuevo para tiempo real:
 *  - DRV_Stepper_EStop(): para en seco, quita la corriente y enclava. Mientras
 *    esta enclavado, Move() y Enable(true) se rechazan. Se puede llamar desde
 *    cualquier hilo sin el cerrojo de la APP: las secciones que arrancan o
 *    paran el temporizador van con irq_lock, asi un paro no puede quedar en
 *    medio de un arranque.
 *  - La ISR levanta instr_pasos y mide su duracion con el DWT.
 */
#include "drv_stepper.h"
#include "rt.h"

#include <zephyr/kernel.h>
#include <zephyr/irq.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pinctrl.h>
#include <soc.h>

#define STEP_TIMER_HZ      1000000u   /* 1 cuenta = 1 us */
#define STEP_PULSE_US      4u         /* A4988: minimo 1 us en alto */
#define STEP_MIN_SPS       20u
#define STEP_MAX_SPS       20000u
#define STEP_IRQ_PRIO      0          /* la mas alta: un retraso aqui se oye */

/* TIM2 cuelga de APB1; con el prescaler de APB1 a 1 cuenta a HCLK. */
#define TIM_CLOCK_HZ       DT_PROP(DT_NODELABEL(rcc), clock_frequency)
BUILD_ASSERT(DT_PROP(DT_NODELABEL(rcc), apb1_prescaler) == 1,
	     "con APB1 dividido, el reloj de TIM2 es 2 x PCLK1: revisar el prescaler");

PINCTRL_DT_DEFINE(DT_NODELABEL(motor_tim));

static const struct gpio_dt_spec s_dir = GPIO_DT_SPEC_GET(DT_NODELABEL(motor_dir), gpios);
static const struct gpio_dt_spec s_en  = GPIO_DT_SPEC_GET(DT_NODELABEL(motor_en), gpios);

static volatile uint32_t s_total;
static volatile uint32_t s_done;
static volatile bool     s_busy;
static volatile bool     s_enabled;
static volatile bool     s_estop;      /* enclavado por un paro */
static uint32_t s_start_sps = 400u;
static uint32_t s_max_sps   = 1600u;
static uint32_t s_accel_sps = 8u;

static volatile uint32_t s_isr_count;
static volatile uint32_t s_isr_max_cyc;

static void DRV_Stepper_LoadPeriod(uint32_t sps);
static void DRV_Stepper_Isr(const void *arg);

void DRV_Stepper_Init(void)
{
	(void)gpio_pin_configure_dt(&s_en, GPIO_OUTPUT_INACTIVE);    /* sin corriente */
	(void)gpio_pin_configure_dt(&s_dir, GPIO_OUTPUT_INACTIVE);
	(void)pinctrl_apply_state(PINCTRL_DT_DEV_CONFIG_GET(DT_NODELABEL(motor_tim)),
				  PINCTRL_STATE_DEFAULT);

	RCC->APB1ENR1 |= RCC_APB1ENR1_TIM2EN;
	(void)RCC->APB1ENR1;

	TIM2->CR1  = TIM_CR1_ARPE;                                   /* ARR con precarga */
	TIM2->PSC  = (TIM_CLOCK_HZ / STEP_TIMER_HZ) - 1u;            /* 80 MHz / 80 */
	TIM2->ARR  = 999u;
	TIM2->CCMR2 = (TIM2->CCMR2 & ~(TIM_CCMR2_OC3M | TIM_CCMR2_CC3S)) |
		      (7u << TIM_CCMR2_OC3M_Pos) |                   /* PWM modo 2: bajo y luego alto */
		      TIM_CCMR2_OC3PE;                                /* CCR3 con precarga */
	TIM2->CCR3 = 1000u;                                          /* CCR > ARR: salida baja */
	TIM2->EGR  = TIM_EGR_UG;                                     /* carga PSC y ARR */
	TIM2->SR   = 0u;
	TIM2->CR1 |= TIM_CR1_URS;                                    /* solo el desbordamiento interrumpe */
	TIM2->CCER = TIM_CCER_CC3E;                                  /* OC3 al pin, polaridad alta */
	TIM2->DIER = TIM_DIER_UIE;

	IRQ_CONNECT(TIM2_IRQn, STEP_IRQ_PRIO, DRV_Stepper_Isr, NULL, 0);
	irq_enable(TIM2_IRQn);
}

void DRV_Stepper_SetProfile(uint32_t start_sps, uint32_t max_sps, uint32_t accel_sps)
{
	if (start_sps < STEP_MIN_SPS) { start_sps = STEP_MIN_SPS; }
	if (max_sps > STEP_MAX_SPS)   { max_sps = STEP_MAX_SPS; }
	if (max_sps < start_sps)      { max_sps = start_sps; }
	s_start_sps = start_sps;
	s_max_sps   = max_sps;
	s_accel_sps = accel_sps;
}

void DRV_Stepper_Enable(bool on)
{
	unsigned int key = irq_lock();

	if (on && s_estop) {
		irq_unlock(key);
		return;                                              /* enclavado: no se da corriente */
	}
	s_enabled = on;
	(void)gpio_pin_set_dt(&s_en, on ? 1 : 0);
	irq_unlock(key);
}

bool DRV_Stepper_Move(int32_t steps)
{
	uint32_t total;
	unsigned int key;

	if (s_busy || s_estop) {
		return false;
	}
	if (steps == 0) {
		return true;
	}
	total = (steps > 0) ? (uint32_t)steps : (uint32_t)(-steps);
	(void)gpio_pin_set_dt(&s_dir, (steps > 0) ? 1 : 0);

	key = irq_lock();
	if (s_estop) {                                               /* el paro llego entre medias */
		irq_unlock(key);
		return false;
	}
	s_total = total;
	s_done  = 0u;
	DRV_Stepper_LoadPeriod(DRV_Stepper_RateFor(0u, total, s_start_sps, s_max_sps, s_accel_sps));
	TIM2->CNT = 0u;
	TIM2->EGR = TIM_EGR_UG;                                      /* precarga -> registros activos */
	DRV_Stepper_LoadPeriod(DRV_Stepper_RateFor(1u, total, s_start_sps, s_max_sps, s_accel_sps));
	TIM2->SR  = ~TIM_SR_UIF;
	s_busy = true;
	TIM2->CR1 |= TIM_CR1_CEN;
	irq_unlock(key);
	return true;
}

bool DRV_Stepper_IsBusy(void)
{
	return s_busy;
}

void DRV_Stepper_Stop(void)
{
	unsigned int key = irq_lock();

	TIM2->CR1 &= ~TIM_CR1_CEN;
	TIM2->CNT  = 0u;                                             /* con CNT en 0, STEP queda bajo */
	s_busy = false;
	irq_unlock(key);
}

uint32_t DRV_Stepper_StepsDone(void)
{
	return s_done;
}

/* ---------------- Paro ---------------- */

bool DRV_Stepper_EStop(void)
{
	unsigned int key = irq_lock();
	bool active = s_busy || s_enabled;

	s_estop = true;
	TIM2->CR1 &= ~TIM_CR1_CEN;
	TIM2->CNT  = 0u;
	s_busy    = false;
	s_enabled = false;
	(void)gpio_pin_set_dt(&s_en, 0);                             /* EN alto: bobinas sin corriente */
	irq_unlock(key);
	return active;
}

void DRV_Stepper_ClearEStop(void)
{
	s_estop = false;
}

bool DRV_Stepper_EStopLatched(void)
{
	return s_estop;
}

bool DRV_Stepper_IsEnabled(void)
{
	return s_enabled;
}

void DRV_Stepper_IsrStats(uint32_t *count, uint32_t *max_cyc, bool clear)
{
	unsigned int key = irq_lock();

	*count   = s_isr_count;
	*max_cyc = s_isr_max_cyc;
	if (clear) {
		s_isr_count   = 0u;
		s_isr_max_cyc = 0u;
	}
	irq_unlock(key);
}

/* ---------------- Internas ---------------- */

static void DRV_Stepper_LoadPeriod(uint32_t sps)
{
	uint32_t arr = (STEP_TIMER_HZ / sps) - 1u;

	TIM2->ARR  = arr;
	TIM2->CCR3 = arr + 1u - STEP_PULSE_US;
}

/* Fin de cada periodo = fin de un pulso de STEP. */
static void DRV_Stepper_Isr(const void *arg)
{
	uint32_t t0 = rt_dwt_now();
	uint32_t dt;

	ARG_UNUSED(arg);
	if ((TIM2->SR & TIM_SR_UIF) == 0u) {
		return;
	}
	rt_instr_set(RT_INSTR_PASOS, 1);
	TIM2->SR = ~TIM_SR_UIF;

	s_done++;
	if (s_done >= s_total) {
		TIM2->CR1 &= ~TIM_CR1_CEN;
		s_busy = false;
	} else {
		DRV_Stepper_LoadPeriod(DRV_Stepper_RateFor(s_done + 1u, s_total, s_start_sps,
							   s_max_sps, s_accel_sps));
	}
	rt_instr_set(RT_INSTR_PASOS, 0);

	s_isr_count++;
	dt = rt_dwt_now() - t0;
	if (dt > s_isr_max_cyc) {
		s_isr_max_cyc = dt;
	}
}
