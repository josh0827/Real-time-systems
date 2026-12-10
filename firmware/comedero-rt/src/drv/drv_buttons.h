/**
 * @file    drv_buttons.h
 * @brief   Antirrebote y eventos de los botones del shield.
 *
 * Cada boton es una FSM que muestrea su pin cada 5 ms. Dos modos:
 *  - TAP_LONG: PRESS al soltar si fue corto, LONG una vez al mantenerlo.
 *    Sirve para "OK" (corto) y "atras" (largo) en el mismo boton.
 *  - REPEAT:   PRESS al pulsar y REPEAT cada cierto tiempo mientras se
 *    mantiene. Sirve para +/- al ajustar horas.
 * Los eventos van a una cola que la aplicacion vacia con DRV_Buttons_GetEvent().
 */
#ifndef DRV_BUTTONS_H
#define DRV_BUTTONS_H

#include <stdbool.h>
#include <stdint.h>
#include "bsp.h"

typedef enum
{
    DRV_BTN_MODE_TAP_LONG = 0,
    DRV_BTN_MODE_REPEAT
} DRV_BtnMode_t;

typedef enum
{
    DRV_BTN_EVT_PRESS = 0,
    DRV_BTN_EVT_LONG,
    DRV_BTN_EVT_REPEAT
} DRV_BtnEvtType_t;

typedef struct
{
    BSP_Button_t     button;
    DRV_BtnEvtType_t type;
} DRV_BtnEvent_t;

#define DRV_BTN_SAMPLE_MS       5u
#define DRV_BTN_DEBOUNCE_MS     20u     /* estable este tiempo para aceptar el cambio */
#define DRV_BTN_LONG_MS         800u
#define DRV_BTN_REPEAT_DELAY_MS 500u
#define DRV_BTN_REPEAT_MS       120u

void DRV_Buttons_Init(void);
void DRV_Buttons_SetMode(BSP_Button_t btn, DRV_BtnMode_t mode);
void DRV_Buttons_Update(uint32_t now);                 /* muestrea y genera eventos */
bool DRV_Buttons_GetEvent(DRV_BtnEvent_t *evt);        /* saca el evento mas antiguo */
void DRV_Buttons_Flush(void);                          /* descarta los pendientes */
void DRV_Buttons_Suppress(BSP_Button_t btn);           /* comedero-rt: la pulsacion en curso no genera eventos */

#endif /* DRV_BUTTONS_H */
