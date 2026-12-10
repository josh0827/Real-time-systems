/**
 * @file    drv_log.h
 * @brief   Registro de eventos por USART2 (puerto COM virtual del ST-LINK).
 *
 * DRV_Log_Printf() formatea en una cola circular y vuelve; DRV_Log_Update()
 * manda lo pendiente por interrupcion. Si la cola se llena, se descarta el
 * mensaje nuevo y se cuenta: el registro nunca frena el comedero.
 * Se lee con YAT o con "pio device monitor" a 115200 8N1.
 */
#ifndef DRV_LOG_H
#define DRV_LOG_H

#include <stdint.h>

void     DRV_Log_Init(uint32_t baud);
void     DRV_Log_Printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void     DRV_Log_Update(void);
uint32_t DRV_Log_Dropped(void);     /* mensajes perdidos por cola llena */
void     DRV_Log_Drain(void);       /* comedero-rt: cuerpo del hilo del registro */

#endif /* DRV_LOG_H */
