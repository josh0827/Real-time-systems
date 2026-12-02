/**
 * @file    drv_ultrasonic.h
 * @brief   Driver del HC-SR04 con TIM3: disparo y medida por hardware.
 *
 * TIM3 cuenta a 1 MHz con un periodo de 60 ms (lo minimo entre disparos que
 * pide el datasheet). El canal 2 saca el pulso de TRIG de 10 us al inicio de
 * cada periodo y el canal 1 captura los dos flancos de ECHO. Al final de cada
 * periodo la interrupcion publica la muestra. Nunca se espera al eco.
 */
#ifndef DRV_ULTRASONIC_H
#define DRV_ULTRASONIC_H

#include <stdbool.h>
#include <stdint.h>

typedef enum
{
    DRV_ULTRA_NONE = 0,   /**< no hay muestra nueva desde la ultima lectura */
    DRV_ULTRA_OK,         /**< muestra valida en *mm */
    DRV_ULTRA_NO_ECHO     /**< el periodo termino sin eco completo */
} DRV_Ultra_Status_t;

#define DRV_ULTRA_PERIOD_MS   60u

void               DRV_Ultra_Init(void);                 /* TIM3 y pines; empieza a medir solo */
DRV_Ultra_Status_t DRV_Ultra_GetSample(uint16_t *mm);    /* ultima muestra, si es nueva */
uint16_t           DRV_Ultra_UsToMm(uint32_t echo_us);   /* ancho de eco -> distancia (pura) */

/* ---- Nuevas en comedero-rt (la capa APP no las usa) ---- */
void               DRV_Ultra_SetNotify(void (*fn)(void)); /* se llama desde la ISR al publicar */
uint32_t           DRV_Ultra_LastEchoUs(void);
void               DRV_Ultra_IsrStats(uint32_t *count, uint32_t *max_cyc, bool clear);

#endif /* DRV_ULTRASONIC_H */
