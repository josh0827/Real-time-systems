/**
 * @file    drv_stepper_ramp.c
 * @brief   Calculo de la rampa del motor, separado del hardware para probarlo en el PC.
 */
#include "drv_stepper.h"

/* Rampa trapezoidal: sube 'accel' pasos/s por cada paso desde el inicio y baja
   igual al acercarse al final, sin pasar de 'max'. */
uint32_t DRV_Stepper_RateFor(uint32_t done, uint32_t total,
                             uint32_t start_sps, uint32_t max_sps, uint32_t accel_sps)
{
    uint32_t left = (done < total) ? (total - done) : 0u;
    uint32_t k    = (done < left) ? done : left;      /* distancia al extremo mas cercano */
    uint32_t sps  = start_sps + accel_sps * k;

    return (sps > max_sps) ? max_sps : sps;
}
