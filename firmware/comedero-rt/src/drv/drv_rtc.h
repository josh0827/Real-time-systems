/**
 * @file    drv_rtc.h
 * @brief   Reloj de tiempo real interno con el cristal de 32,768 kHz (LSE).
 *
 * El LSE tarda hasta 2 s en arrancar. En lugar de esperarlo, DRV_RTC_Update()
 * mira en cada vuelta si ya esta listo; si en 3 s no arranca, usa el LSI
 * interno (menos preciso) y lo avisa con DRV_RTC_IsPrecise().
 *
 * Tras un reset con la placa alimentada el RTC sigue en hora. Tras un corte
 * de alimentacion se pierde (en la Nucleo VBAT va unido a VDD), y
 * DRV_RTC_IsTimeValid() devuelve false hasta que se ajuste la hora.
 */
#ifndef DRV_RTC_H
#define DRV_RTC_H

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
    uint8_t  hour;      /**< 0..23 */
    uint8_t  minute;    /**< 0..59 */
    uint8_t  second;    /**< 0..59 */
    uint16_t day_key;   /**< cambia una vez al dia; sirve para no repetir una comida */
} DRV_RTC_Time_t;

void DRV_RTC_Init(void);                              /* arranca el LSE o reutiliza el RTC en marcha */
void DRV_RTC_Update(uint32_t now);                    /* FSM de arranque del oscilador */
bool DRV_RTC_IsReady(void);                           /* el RTC esta contando */
bool DRV_RTC_IsTimeValid(void);                       /* la hora se ajusto desde el ultimo corte */
bool DRV_RTC_IsPrecise(void);                         /* true con LSE, false con LSI */
bool DRV_RTC_Get(DRV_RTC_Time_t *t);                  /* false si el RTC aun no esta listo */
bool DRV_RTC_SetTime(uint8_t hour, uint8_t minute);   /* pone la hora (segundos a 0) */

#endif /* DRV_RTC_H */
