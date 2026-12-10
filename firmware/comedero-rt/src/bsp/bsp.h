/**
 * @file    bsp.h
 * @brief   Capa BSP: reloj del sistema, base de tiempo y E/S simples del shield.
 *
 * Las capas de arriba nunca tocan un pin directamente: piden "LED 3" o
 * "boton 2" y esta capa sabe en que puerto esta y si es activo en bajo.
 */
#ifndef BSP_H
#define BSP_H

#include <stdbool.h>
#include <stdint.h>

/** LED del Multi Function Shield. */
typedef enum
{
    BSP_LED_1 = 0,   /**< D1, PA5 */
    BSP_LED_2,       /**< D2, PA6 (compartido con el pin de instrumentacion) */
    BSP_LED_3,       /**< D3, PA7 */
    BSP_LED_4,       /**< D4, PB6 */
    BSP_LED_COUNT
} BSP_Led_t;

/** Botones del Multi Function Shield. */
typedef enum
{
    BSP_BTN_S1 = 0,  /**< PA1 */
    BSP_BTN_S2,      /**< PA4 */
    BSP_BTN_S3,      /**< PB0 */
    BSP_BTN_COUNT
} BSP_Button_t;

void     BSP_Init(void);                         /* HAL, reloj a 80 MHz y E/S del shield */
uint32_t BSP_GetTick(void);                      /* milisegundos desde el arranque (SysTick) */
void     BSP_Led_Set(BSP_Led_t led, bool on);    /* enciende o apaga un LED */
void     BSP_Buzzer_Set(bool on);                /* suena o calla el zumbador */
bool     BSP_Button_IsPressed(BSP_Button_t btn); /* lectura cruda, sin antirrebote */
void     BSP_Instr_High(void);                   /* pin de instrumentacion en alto */
void     BSP_Instr_Low(void);                    /* pin de instrumentacion en bajo */

#endif /* BSP_H */
