/**
 * @file    main.c
 * @brief   Comedero automatico de gatos en tiempo real (Zephyr, NUCLEO-L476RG).
 *
 * Mismo orden de arranque que comedero-firmware: placa, drivers y aplicacion,
 * de abajo hacia arriba. La diferencia esta al final: en lugar de entrar en
 * el superloop, main arranca los hilos (rt_start) y termina. main corre con
 * prioridad 0, asi que ningun hilo empieza antes de que todo este listo.
 */
#include <zephyr/kernel.h>
#include <zephyr/version.h>

#include "bsp.h"
#include "drv_buttons.h"
#include "drv_buzzer.h"
#include "drv_display7.h"
#include "drv_log.h"
#include "drv_oled.h"
#include "drv_rtc.h"
#include "drv_stepper.h"
#include "drv_store.h"
#include "drv_ultrasonic.h"
#include "app_config.h"
#include "app_clock.h"
#include "app_feeder.h"
#include "app_level.h"
#include "app_schedule.h"
#include "app_settings.h"
#include "app_status.h"
#include "app_ui.h"
#include "rt.h"

int main(void)
{
	rt_dwt_init();

	/* Placa */
	BSP_Init();

	/* Drivers */
	DRV_Log_Init(CFG_LOG_BAUD);
	DRV_Buzzer_Init();
	DRV_Disp7_Init();
	DRV_Buttons_Init();
	DRV_Stepper_Init();
	DRV_Ultra_Init();
	DRV_RTC_Init();
	DRV_OLED_Init();
	DRV_Store_Init();

	/* Aplicacion: la misma de comedero-firmware */
	APP_Settings_Init();
	APP_Clock_Init();
	APP_Level_Init();
	APP_Feeder_Init();
	APP_Schedule_Init();
	APP_Status_Init();
	APP_UI_Init();

	DRV_Log_Printf("\r\nComedero RT (Zephyr %s, %s). Ajustes %s.\r\n", KERNEL_VERSION_STRING,
		       CONFIG_BOARD, APP_Settings_LoadedFromFlash() ? "leidos de la flash" : "de fabrica");
	DRV_Log_Printf("Reloj del sistema %u Hz, tick %u Hz\r\n", sys_clock_hw_cycles_per_sec(),
		       CONFIG_SYS_CLOCK_TICKS_PER_SEC);

	rt_start();
	return 0;
}
