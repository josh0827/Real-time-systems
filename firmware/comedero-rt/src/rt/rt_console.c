/**
 * @file    rt_console.c
 * @brief   Consola de comandos por el COM virtual (115200 8N1), tarea firme.
 *
 * La USART2 del L476 no tiene FIFO: un caracter que llega mientras nadie lee
 * se pierde con el siguiente. Por eso la recepcion va por interrupcion a una
 * cola, y el hilo de la consola se despierta solo cuando hay algo (no sondea).
 * Las respuestas salen por el registro, como todo lo demas.
 */
#include "rt.h"

#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/sys/reboot.h>

#include "app_feeder.h"
#include "drv_log.h"

#define LINE_MAX 48

static const struct device *const s_uart = DEVICE_DT_GET(DT_CHOSEN(zephyr_console));
K_MSGQ_DEFINE(s_rx_q, sizeof(char), 64, 1);

static void uart_isr(const struct device *dev, void *user_data)
{
	ARG_UNUSED(user_data);
	uart_irq_update(dev);
	while (uart_irq_rx_ready(dev)) {
		char c;

		if (uart_fifo_read(dev, (uint8_t *)&c, 1) != 1) {
			break;
		}
		(void)k_msgq_put(&s_rx_q, &c, K_NO_WAIT);
	}
}

static void help(void)
{
	DRV_Log_Printf(
		"comandos:\n"
		"  estado               hora, dosificador, tolva, paro, cerrojo\n"
		"  tareas               T, D, fallos, tiempos de respuesta, bloqueo y CPU por tarea\n"
		"  borrar               pone a cero las estadisticas y apaga el LED D2\n"
		"  pilas                uso de pila de cada hilo\n"
		"  servir <n>           pide n porciones (como 'Dar comida ahora')\n"
		"  paro                 dispara el paro sin el boton (sin el retardo de la ISR)\n"
		"  carga <pct> [prio]   carga sintetica: pct %% de cada 10 ms en la prioridad dada\n"
		"  cerrojo mutex|sem    cerrojo de la APP con o sin herencia de prioridad\n"
		"  retener <ms>         el reloj retiene el cerrojo ms en cada trabajo (max 100)\n"
		"  colgar               la interfaz se cuelga: el watchdog reinicia la placa\n"
		"  reiniciar            reinicio por software\n");
}

static void handle(char *line)
{
	char *arg = strchr(line, ' ');

	if (arg != NULL) {
		*arg++ = '\0';
	}

	if ((strcmp(line, "ayuda") == 0) || (strcmp(line, "help") == 0)) {
		help();
	} else if (strcmp(line, "estado") == 0) {
		rt_status_print();
	} else if (strcmp(line, "tareas") == 0) {
		rt_stats_print();
	} else if (strcmp(line, "borrar") == 0) {
		rt_stats_clear();
		DRV_Log_Printf("estadisticas a cero\n");
	} else if (strcmp(line, "pilas") == 0) {
		rt_stacks_print();
	} else if ((strcmp(line, "servir") == 0) && (arg != NULL)) {
		int n = atoi(arg);
		bool ok;

		app_lock(T_CONSOLA);
		ok = (n > 0) && (n < 256) && APP_Feeder_Request((uint8_t)n);
		app_unlock(T_CONSOLA);
		DRV_Log_Printf(ok ? "pedidas %d porciones\n" : "no caben %d porciones\n", n);
	} else if (strcmp(line, "paro") == 0) {
		rt_estop_soft();
	} else if ((strcmp(line, "carga") == 0) && (arg != NULL)) {
		char *p2 = strchr(arg, ' ');
		int prio = rt_load_prio();

		if (p2 != NULL) {
			*p2++ = '\0';
			prio = atoi(p2);
		}
		rt_load_set((uint32_t)atoi(arg), prio);
		DRV_Log_Printf("carga: %u %% de cada 10 ms en prioridad %d\n", rt_load_pct(),
			       rt_load_prio());
	} else if ((strcmp(line, "cerrojo") == 0) && (arg != NULL)) {
		if (strcmp(arg, "mutex") == 0) {
			rt_lock_set_mode(RT_LOCK_MUTEX);
		} else if (strcmp(arg, "sem") == 0) {
			rt_lock_set_mode(RT_LOCK_SEM);
		}
		DRV_Log_Printf("cerrojo: %s\n", rt_lock_mode_name(rt_lock_get_mode()));
	} else if ((strcmp(line, "retener") == 0) && (arg != NULL)) {
		rt_hold_set((uint32_t)atoi(arg));
		DRV_Log_Printf("el reloj retiene el cerrojo %u ms\n", rt_hold_ms());
	} else if (strcmp(line, "colgar") == 0) {
		DRV_Log_Printf("la interfaz se cuelga; el watchdog deberia reiniciar en < 1,5 s\n");
		rt_hang_ui();
	} else if (strcmp(line, "reiniciar") == 0) {
		sys_reboot(SYS_REBOOT_COLD);
	} else if (line[0] != '\0') {
		DRV_Log_Printf("? (escribe 'ayuda')\n");
	}
}

void rt_console_thread(void *a, void *b, void *c)
{
	char line[LINE_MAX];
	size_t len = 0u;

	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);

	uart_irq_callback_user_data_set(s_uart, uart_isr, NULL);
	uart_irq_rx_enable(s_uart);
	DRV_Log_Printf("escribe 'ayuda'\n> ");

	for (;;) {
		char ch;

		(void)k_msgq_get(&s_rx_q, &ch, K_FOREVER);
		if ((ch == '\r') || (ch == '\n')) {
			if (len == 0u) {
				continue;                   /* el \n que sigue al \r */
			}
			line[len] = '\0';
			DRV_Log_Printf("\n");
			handle(line);
			len = 0u;
			DRV_Log_Printf("> ");
		} else if ((ch == '\b') || (ch == 0x7F)) {
			if (len > 0u) {
				len--;
				DRV_Log_Printf("\b \b");
			}
		} else if (len < (LINE_MAX - 1u)) {
			line[len++] = ch;
			DRV_Log_Printf("%c", ch);
		}
	}
}
