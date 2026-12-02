/**
 * @file    drv_buzzer.h
 * @brief   Patrones de pitido sin bloquear para el zumbador activo del shield.
 *
 * Un patron es una lista de duraciones en ms: sonido, silencio, sonido...,
 * terminada en 0. DRV_Buzzer_Play() lo arranca y DRV_Buzzer_Update() lo
 * recorre comparando con el tick.
 */
#ifndef DRV_BUZZER_H
#define DRV_BUZZER_H

#include <stdbool.h>
#include <stdint.h>

void DRV_Buzzer_Init(void);
void DRV_Buzzer_Play(const uint16_t *pattern, uint32_t now);  /* sustituye al que suene */
void DRV_Buzzer_Stop(void);
void DRV_Buzzer_Update(uint32_t now);
bool DRV_Buzzer_IsPlaying(void);

#endif /* DRV_BUZZER_H */
