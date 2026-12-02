/**
 * @file    drv_display7.c
 * @brief   Display de 4 digitos del shield (dos 74HC595), sobre la API GPIO de Zephyr.
 *
 * Mismo protocolo que el original: byte de segmentos, byte de seleccion y
 * pulso de latch. Cambia quien marca el ritmo: en el superloop
 * DRV_Disp7_Update() miraba el tick y salia si no tocaba; aqui la llama un
 * hilo periodico de 2 ms y cada llamada enciende el siguiente digito. Si el
 * hilo se atrasa, el digito se queda encendido mas tiempo y el display
 * parpadea: es el deadline que se ve a simple vista.
 *
 * La interfaz escribe los 4 patrones y el hilo del display los lee: la copia
 * de 4 bytes va con un spinlock, asi el hilo del display nunca espera al
 * cerrojo de la APP.
 */
#include "drv_display7.h"

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>

static const struct gpio_dt_spec s_latch = GPIO_DT_SPEC_GET(DT_NODELABEL(disp_latch), gpios);
static const struct gpio_dt_spec s_clk   = GPIO_DT_SPEC_GET(DT_NODELABEL(disp_clk), gpios);
static const struct gpio_dt_spec s_data  = GPIO_DT_SPEC_GET(DT_NODELABEL(disp_data), gpios);

static const uint8_t digit_seg[10] = { 0xC0, 0xF9, 0xA4, 0xB0, 0x99, 0x92, 0x82, 0xF8, 0x80, 0x90 };
static const uint8_t digit_select[DRV_DISP7_DIGITS] = { 0xF1, 0xF2, 0xF4, 0xF8 };

static uint8_t s_seg[DRV_DISP7_DIGITS];
static uint8_t s_current;
static struct k_spinlock s_lock;

static void DRV_Disp7_ShiftByte(uint8_t value);
static void DRV_Disp7_Write(uint8_t seg, uint8_t select);

void DRV_Disp7_Init(void)
{
	(void)gpio_pin_configure_dt(&s_latch, GPIO_OUTPUT_INACTIVE);
	(void)gpio_pin_configure_dt(&s_clk, GPIO_OUTPUT_INACTIVE);
	(void)gpio_pin_configure_dt(&s_data, GPIO_OUTPUT_INACTIVE);
	memset(s_seg, DRV_DISP7_BLANK, sizeof s_seg);
	DRV_Disp7_Write(DRV_DISP7_BLANK, 0x00);
}

void DRV_Disp7_Set(const uint8_t seg[DRV_DISP7_DIGITS])
{
	k_spinlock_key_t key = k_spin_lock(&s_lock);

	memcpy(s_seg, seg, DRV_DISP7_DIGITS);
	k_spin_unlock(&s_lock, key);
}

uint8_t DRV_Disp7_Digit(uint8_t value)
{
	return (value < 10u) ? digit_seg[value] : DRV_DISP7_DASH;
}

/* Cada llamada enciende el siguiente digito (el hilo marca los 2 ms). */
void DRV_Disp7_Update(uint32_t now)
{
	k_spinlock_key_t key;
	uint8_t seg;

	ARG_UNUSED(now);
	key = k_spin_lock(&s_lock);
	seg = s_seg[s_current];
	k_spin_unlock(&s_lock, key);

	DRV_Disp7_Write(seg, digit_select[s_current]);
	s_current = (uint8_t)((s_current + 1u) % DRV_DISP7_DIGITS);
}

/* Cada llamada a la API GPIO dura mas de los ~100 ns que pide el 74HC595
 * entre flancos, asi que no hacen falta los NOP del original. */
static void DRV_Disp7_ShiftByte(uint8_t value)
{
	for (uint8_t i = 0; i < 8u; i++) {
		(void)gpio_pin_set_dt(&s_data, (value & 0x80u) != 0u);
		(void)gpio_pin_set_dt(&s_clk, 1);
		(void)gpio_pin_set_dt(&s_clk, 0);
		value = (uint8_t)(value << 1);
	}
}

static void DRV_Disp7_Write(uint8_t seg, uint8_t select)
{
	(void)gpio_pin_set_dt(&s_latch, 0);
	DRV_Disp7_ShiftByte(seg);
	DRV_Disp7_ShiftByte(select);
	(void)gpio_pin_set_dt(&s_latch, 1);
	(void)gpio_pin_set_dt(&s_latch, 0);
}
