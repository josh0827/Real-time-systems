/**
 * @file    bsp.c
 * @brief   BSP sobre Zephyr: misma interfaz que en comedero-firmware.
 *
 * Los pines salen del devicetree (boards/nucleo_l476rg.overlay), no de
 * defines: el reloj a 80 MHz y el SysTick los configura Zephyr. Las capas de
 * arriba siguen pidiendo "LED 3" o "boton 2" sin saber el puerto.
 *
 * El zumbador (PB3) sale del reset como JTDO y suena hasta que se configura;
 * por eso las salidas se ponen en reposo en un SYS_INIT justo despues de los
 * drivers GPIO, antes de main.
 */
#include "bsp.h"
#include "rt.h"

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <zephyr/drivers/gpio.h>

#define PIN(lbl) GPIO_DT_SPEC_GET(DT_NODELABEL(lbl), gpios)

static const struct gpio_dt_spec s_led[BSP_LED_COUNT] = {
	PIN(led_d1), PIN(led_d2), PIN(led_d3), PIN(led_d4),
};
static const struct gpio_dt_spec s_btn[BSP_BTN_COUNT] = {
	PIN(boton_s1), PIN(boton_s2), PIN(boton_s3),
};
static const struct gpio_dt_spec s_buzzer = PIN(zumbador);
static const struct gpio_dt_spec s_motor_en = PIN(motor_en);

/* Las salidas que no pueden esperar a main: zumbador callado, LED apagados
 * y bobinas sin corriente. */
static int bsp_early(void)
{
	(void)gpio_pin_configure_dt(&s_buzzer, GPIO_OUTPUT_INACTIVE);
	(void)gpio_pin_configure_dt(&s_motor_en, GPIO_OUTPUT_INACTIVE);
	for (int i = 0; i < BSP_LED_COUNT; i++) {
		(void)gpio_pin_configure_dt(&s_led[i], GPIO_OUTPUT_INACTIVE);
	}
	return 0;
}
SYS_INIT(bsp_early, POST_KERNEL, 41);

void BSP_Init(void)
{
	for (int i = 0; i < BSP_BTN_COUNT; i++) {
		(void)gpio_pin_configure_dt(&s_btn[i], GPIO_INPUT);
	}
	rt_instr_init();
}

uint32_t BSP_GetTick(void)
{
	return k_uptime_get_32();
}

void BSP_Led_Set(BSP_Led_t led, bool on)
{
	if (led < BSP_LED_COUNT) {
		(void)gpio_pin_set_dt(&s_led[led], on);
	}
}

void BSP_Buzzer_Set(bool on)
{
	(void)gpio_pin_set_dt(&s_buzzer, on);
}

bool BSP_Button_IsPressed(BSP_Button_t btn)
{
	if (btn >= BSP_BTN_COUNT) {
		return false;
	}
	return gpio_pin_get_dt(&s_btn[btn]) > 0;
}

/* El superloop tenia un solo pin de instrumentacion. Aqui cada hilo tiene el
 * suyo (rt_instr_set); estas dos se conservan para no romper la interfaz. */
void BSP_Instr_High(void)
{
	rt_instr_set(RT_INSTR_UI, 1);
}

void BSP_Instr_Low(void)
{
	rt_instr_set(RT_INSTR_UI, 0);
}

const struct gpio_dt_spec *BSP_Button_Spec(BSP_Button_t btn)
{
	return (btn < BSP_BTN_COUNT) ? &s_btn[btn] : NULL;
}
