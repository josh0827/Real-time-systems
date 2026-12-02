/**
 * @file    drv_display7.h
 * @brief   Display de 4 digitos del shield (dos 74HC595), multiplexado sin bloquear.
 *
 * Cada DRV_DISP7_DIGIT_MS se enciende un digito distinto: 4 digitos x 2 ms
 * = 125 refrescos por segundo, sin parpadeo visible. La aplicacion solo
 * escribe los 4 patrones con DRV_Disp7_Set().
 *
 * Patron de segmentos en el orden del cable, dp g f e d c b a, activo en bajo.
 */
#ifndef DRV_DISPLAY7_H
#define DRV_DISPLAY7_H

#include <stdbool.h>
#include <stdint.h>

#define DRV_DISP7_DIGITS     4u
#define DRV_DISP7_DIGIT_MS   2u
#define DRV_DISP7_BLANK      0xFFu      /* todos los segmentos apagados */
#define DRV_DISP7_DASH       0xBFu      /* solo el segmento g */
#define DRV_DISP7_DP_MASK    0x80u      /* bit del punto: ponerlo a 0 lo enciende */

void    DRV_Disp7_Init(void);
void    DRV_Disp7_Set(const uint8_t seg[DRV_DISP7_DIGITS]);   /* copia los 4 patrones */
uint8_t DRV_Disp7_Digit(uint8_t value);                       /* 0..9 -> patron */
void    DRV_Disp7_Update(uint32_t now);                       /* refresca un digito */

#endif /* DRV_DISPLAY7_H */
