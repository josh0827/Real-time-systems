/**
 * @file    drv_ultrasonic.c
 * @brief   HC-SR04 sobre TIM3, portado de la HAL a registros + Zephyr.
 *
 * Misma linea de tiempo que el original en cada periodo de 60 ms:
 *   CNT 0..10 us   TRIG en alto (CH2, PWM modo 1, CCR2 = 10)
 *   ~0,5 ms        sube ECHO  -> captura en CH1, el pin lee 1
 *   hasta 38 ms    baja ECHO  -> captura en CH1, el pin lee 0
 *   60 ms          desbordamiento -> se publica (bajada - subida)
 * Nuevo: al publicar, la ISR avisa al hilo del nivel (DRV_Ultra_SetNotify),
 * que ya no tiene que preguntar en cada vuelta.
 */
#include "drv_ultrasonic.h"
#include "rt.h"

#include <zephyr/kernel.h>
#include <zephyr/irq.h>
#include <zephyr/drivers/pinctrl.h>
#include <soc.h>

#define ULTRA_TIMER_HZ     1000000u
#define ULTRA_PERIOD_US    (DRV_ULTRA_PERIOD_MS * 1000u)
#define ULTRA_TRIG_US      10u
#define ULTRA_ECHO_FILTER  3u                 /* filtro digital de 8 muestras */
#define SOUND_MM_PER_MS    343u
#define ULTRA_IRQ_PRIO     1

/* ECHO esta en PB4 (overlay: tim3_ch1_pb4). La ISR lee el pin directamente. */
#define ECHO_IDR           (GPIOB->IDR)
#define ECHO_MASK          (1u << 4)

#define TIM_CLOCK_HZ       DT_PROP(DT_NODELABEL(rcc), clock_frequency)

PINCTRL_DT_DEFINE(DT_NODELABEL(ultra_tim));

static volatile uint16_t s_rise;
static volatile bool     s_has_rise;
static volatile bool     s_has_fall;
static volatile uint16_t s_fall;
static volatile uint32_t s_echo_us;
static volatile DRV_Ultra_Status_t s_status = DRV_ULTRA_NONE;
static volatile uint32_t s_seq;
static uint32_t s_seq_read;
static void (*s_notify)(void);

static volatile uint32_t s_isr_count;
static volatile uint32_t s_isr_max_cyc;

static void DRV_Ultra_Isr(const void *arg);

void DRV_Ultra_Init(void)
{
	(void)pinctrl_apply_state(PINCTRL_DT_DEV_CONFIG_GET(DT_NODELABEL(ultra_tim)),
				  PINCTRL_STATE_DEFAULT);

	RCC->APB1ENR1 |= RCC_APB1ENR1_TIM3EN;
	(void)RCC->APB1ENR1;

	TIM3->CR1   = TIM_CR1_ARPE;
	TIM3->PSC   = (TIM_CLOCK_HZ / ULTRA_TIMER_HZ) - 1u;
	TIM3->ARR   = ULTRA_PERIOD_US - 1u;
	/* CH1: captura directa desde TI1 con filtro; CH2: PWM modo 1 con precarga. */
	TIM3->CCMR1 = (1u << TIM_CCMR1_CC1S_Pos) |
		      (ULTRA_ECHO_FILTER << TIM_CCMR1_IC1F_Pos) |
		      (6u << TIM_CCMR1_OC2M_Pos) | TIM_CCMR1_OC2PE;
	TIM3->CCR2  = ULTRA_TRIG_US;
	TIM3->EGR   = TIM_EGR_UG;
	TIM3->SR    = 0u;
	TIM3->CR1  |= TIM_CR1_URS;
	/* CC1P + CC1NP = captura en los dos flancos; CC2 sale con polaridad alta. */
	TIM3->CCER  = TIM_CCER_CC1E | TIM_CCER_CC1P | TIM_CCER_CC1NP | TIM_CCER_CC2E;
	TIM3->DIER  = TIM_DIER_CC1IE | TIM_DIER_UIE;

	IRQ_CONNECT(TIM3_IRQn, ULTRA_IRQ_PRIO, DRV_Ultra_Isr, NULL, 0);
	irq_enable(TIM3_IRQn);
	TIM3->CR1  |= TIM_CR1_CEN;
}

void DRV_Ultra_SetNotify(void (*fn)(void))
{
	s_notify = fn;
}

DRV_Ultra_Status_t DRV_Ultra_GetSample(uint16_t *mm)
{
	unsigned int key = irq_lock();          /* seccion critica corta: 3 lecturas */
	uint32_t seq = s_seq;
	uint32_t echo_us = s_echo_us;
	DRV_Ultra_Status_t status = s_status;

	irq_unlock(key);

	if (seq == s_seq_read) {
		return DRV_ULTRA_NONE;
	}
	s_seq_read = seq;
	if ((status == DRV_ULTRA_OK) && (mm != NULL)) {
		*mm = DRV_Ultra_UsToMm(echo_us);
	}
	return status;
}

uint16_t DRV_Ultra_UsToMm(uint32_t echo_us)
{
	return (uint16_t)((echo_us * SOUND_MM_PER_MS) / 2000u);
}

uint32_t DRV_Ultra_LastEchoUs(void)
{
	return s_echo_us;
}

void DRV_Ultra_IsrStats(uint32_t *count, uint32_t *max_cyc, bool clear)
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

static void DRV_Ultra_Isr(const void *arg)
{
	uint32_t t0 = rt_dwt_now();
	uint32_t sr = TIM3->SR;
	uint32_t dt;

	ARG_UNUSED(arg);
	if ((sr & TIM_SR_CC1IF) != 0u) {
		uint16_t capture = (uint16_t)TIM3->CCR1;            /* leer CCR1 borra CC1IF */

		if ((ECHO_IDR & ECHO_MASK) != 0u) {                 /* ya alto: fue la subida */
			s_rise     = capture;
			s_has_rise = true;
			s_has_fall = false;
		} else if (s_has_rise) {
			s_fall     = capture;
			s_has_fall = true;
		}
		TIM3->SR = ~TIM_SR_CC1OF;
	}

	if ((sr & TIM_SR_UIF) != 0u) {
		TIM3->SR = ~TIM_SR_UIF;
		if (s_has_rise && s_has_fall && (s_fall > s_rise)) {
			s_echo_us = (uint32_t)(s_fall - s_rise);
			s_status  = DRV_ULTRA_OK;
		} else {
			s_status = DRV_ULTRA_NO_ECHO;
		}
		s_has_rise = false;
		s_has_fall = false;
		s_seq++;
		if (s_notify != NULL) {
			s_notify();
		}
	}

	s_isr_count++;
	dt = rt_dwt_now() - t0;
	if (dt > s_isr_max_cyc) {
		s_isr_max_cyc = dt;
	}
}
