/**
 * @file    fakes.h
 * @brief   Dobles de la capa BSP/DRV para probar la capa APP en el PC.
 * @ingroup PRUEBAS
 *
 * Sustituyen a los drivers con un modelo minimo: un tick que avanza a mano,
 * un motor que tarda lo que tardaria a 1600 pasos/s, un HC-SR04 que entrega
 * una lectura cada 60 ms, un RTC que cuenta con el tick, una flash en RAM y
 * una OLED que solo apunta el texto dibujado.
 */
#ifndef FAKES_H
#define FAKES_H

#include <stdbool.h>
#include <stdint.h>
#include "bsp.h"

/* Tick y botones */
extern uint32_t g_tick;
extern bool     g_btn[BSP_BTN_COUNT];

/* Motor */
extern int32_t  g_step_moves[64];     /* cada movimiento pedido */
extern uint32_t g_step_move_count;
extern int64_t  g_step_total;         /* suma con signo */
extern bool     g_step_enabled;
extern bool     g_step_stuck;         /* el motor no termina nunca */
extern uint32_t g_step_enable_events;

/* Ultrasonido: 0 = sin eco */
extern uint16_t g_ultra_mm;

/* RTC */
void fake_rtc_set(bool ready, bool valid, uint8_t h, uint8_t m, uint8_t s);
extern uint32_t g_rtc_set_calls;

/* Flash */
extern bool     g_store_has_data;
extern uint32_t g_store_saves;
void fake_store_wipe(void);

/* Zumbador */
extern uint32_t g_buzzer_plays;

/* OLED: texto de la ultima pantalla dibujada, separado por '|' */
extern char     g_screen[1024];

/* Registro: todo lo escrito desde el ultimo fake_reset o fake_log_clear (se recorta al llenarse) */
extern char     g_log[4096];
void fake_log_clear(void);

/* Reinicia todos los dobles (la flash solo si wipe_store). */
void fake_reset(uint32_t start_tick, bool wipe_store);
/* Avanza el modelo un milisegundo (motor, etc.). */
void fake_tick_1ms(void);

#endif /* FAKES_H */
