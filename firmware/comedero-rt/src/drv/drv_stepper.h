/**
 * @file    drv_stepper.h
 * @brief   Driver del A4988: pasos por hardware con TIM2 y rampa trapezoidal.
 *
 * DRV_Stepper_Move() solo arranca el movimiento y vuelve enseguida. TIM2 saca
 * un pulso de STEP por periodo y su interrupcion cuenta los pasos, ajusta la
 * velocidad de la rampa y para el temporizador al llegar. La aplicacion
 * pregunta DRV_Stepper_IsBusy() en cada vuelta del superloop.
 */
#ifndef DRV_STEPPER_H
#define DRV_STEPPER_H

#include <stdbool.h>
#include <stdint.h>

void     DRV_Stepper_Init(void);                         /* TIM2, STEP, DIR y EN; driver apagado */
void     DRV_Stepper_SetProfile(uint32_t start_sps,      /* velocidad inicial y final, pasos/s */
                                uint32_t max_sps,        /* velocidad de crucero, pasos/s */
                                uint32_t accel_sps);     /* cuanto sube la velocidad por paso */
void     DRV_Stepper_Enable(bool on);                    /* EN del A4988: corriente en las bobinas */
bool     DRV_Stepper_Move(int32_t steps);                /* + adelante, - atras; false si ya se mueve */
bool     DRV_Stepper_IsBusy(void);                       /* true mientras quedan pasos */
void     DRV_Stepper_Stop(void);                         /* para en seco */
uint32_t DRV_Stepper_StepsDone(void);                    /* pasos dados en el ultimo movimiento */

/* ---- Nuevas en comedero-rt (la capa APP no las usa) ---- */
bool     DRV_Stepper_EStop(void);                        /* para, quita corriente y enclava; true si el motor estaba activo */
void     DRV_Stepper_ClearEStop(void);                   /* desenclava (lo decide el hilo del dosificador) */
bool     DRV_Stepper_EStopLatched(void);
bool     DRV_Stepper_IsEnabled(void);
void     DRV_Stepper_IsrStats(uint32_t *count, uint32_t *max_cyc, bool clear);

/* Velocidad que toca en el paso 'done' de un movimiento de 'total' pasos.
   Expuesta para poder probar la rampa en el PC. */
uint32_t DRV_Stepper_RateFor(uint32_t done, uint32_t total,
                             uint32_t start_sps, uint32_t max_sps, uint32_t accel_sps);

#endif /* DRV_STEPPER_H */
