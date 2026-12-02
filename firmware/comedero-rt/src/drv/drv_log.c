/**
 * @file    drv_log.c
 * @brief   Registro por USART2 (COM virtual del ST-LINK), sobre Zephyr.
 *
 * Misma idea que el original: DRV_Log_Printf() formatea en una cola circular
 * y vuelve; si la cola se llena, el mensaje se descarta y se cuenta. Lo que
 * cambia es quien vacia la cola: un hilo de prioridad minima (DRV_Log_Drain)
 * que escribe por sondeo. Ese hilo solo gasta la CPU que nadie mas quiere, y
 * cualquier hilo de tiempo real lo expropia a mitad de un caracter.
 *
 * La cola la llenan varios hilos a la vez: el spinlock cubre solo la copia.
 */
#include "drv_log.h"

#include <stdarg.h>
#include <stdio.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/uart.h>

#define LOG_RING_SIZE   4096u
#define LOG_LINE_MAX    200u

static const struct device *const s_uart = DEVICE_DT_GET(DT_CHOSEN(zephyr_console));

static char s_ring[LOG_RING_SIZE];
static uint32_t s_head;          /* escribe Printf */
static uint32_t s_tail;          /* lee Drain */
static uint32_t s_dropped;
static struct k_spinlock s_lock;
static K_SEM_DEFINE(s_pending, 0, 1);

void DRV_Log_Init(uint32_t baud)
{
	ARG_UNUSED(baud);            /* la velocidad (115200) la fija el devicetree */
	s_head = s_tail = 0u;
}

void DRV_Log_Printf(const char *fmt, ...)
{
	char line[LOG_LINE_MAX];
	va_list ap;
	int n;
	k_spinlock_key_t key;

	va_start(ap, fmt);
	n = vsnprintf(line, sizeof line, fmt, ap);
	va_end(ap);
	if (n <= 0) {
		return;
	}
	if ((uint32_t)n >= sizeof line) {
		n = (int)sizeof line - 1;
	}

	key = k_spin_lock(&s_lock);
	if ((LOG_RING_SIZE - 1u) - (s_head - s_tail) < (uint32_t)n) {
		s_dropped++;
		k_spin_unlock(&s_lock, key);
		return;
	}
	for (int i = 0; i < n; i++) {
		s_ring[s_head % LOG_RING_SIZE] = line[i];
		s_head++;
	}
	k_spin_unlock(&s_lock, key);
	k_sem_give(&s_pending);
}

/* En el superloop mandaba lo pendiente; aqui eso lo hace el hilo del registro. */
void DRV_Log_Update(void)
{
}

uint32_t DRV_Log_Dropped(void)
{
	return s_dropped;
}

/* Cuerpo del hilo del registro: espera texto y lo saca caracter a caracter. */
void DRV_Log_Drain(void)
{
	static char prev;

	(void)k_sem_take(&s_pending, K_FOREVER);
	for (;;) {
		k_spinlock_key_t key = k_spin_lock(&s_lock);
		char c;

		if (s_tail == s_head) {
			k_spin_unlock(&s_lock, key);
			return;
		}
		c = s_ring[s_tail % LOG_RING_SIZE];
		s_tail++;
		k_spin_unlock(&s_lock, key);

		if ((c == '\n') && (prev != '\r')) {
			uart_poll_out(s_uart, '\r');           /* la APP ya manda \r\n; el resto, \n */
		}
		uart_poll_out(s_uart, c);
		prev = c;
	}
}
