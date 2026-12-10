/**
 * @file    drv_oled.h
 * @brief   Driver de la OLED SSD1306 de 128 x 64 por I2C, sin bloquear.
 *
 * La aplicacion dibuja en un framebuffer en RAM (1 KB) y llama a
 * DRV_OLED_Present(). DRV_OLED_Update(), en cada vuelta del superloop,
 * compara cada pagina (franja de 8 filas) con la ultima enviada y manda solo
 * las que cambiaron, una transferencia I2C por interrupcion cada vez.
 * Si la pantalla no responde, reintenta cada segundo sin frenar el resto.
 */
#ifndef DRV_OLED_H
#define DRV_OLED_H

#include <stdbool.h>
#include <stdint.h>

#define DRV_OLED_WIDTH    128u
#define DRV_OLED_HEIGHT   64u

void    DRV_OLED_Init(void);                               /* prueba de lineas, I2C1 y arranque de la FSM */
void    DRV_OLED_Update(uint32_t now);                     /* avanza la FSM: inicio y envio de paginas */
bool    DRV_OLED_IsOnline(void);                           /* la pantalla respondio a la inicializacion */

void    DRV_OLED_Clear(void);                              /* framebuffer a negro */
void    DRV_OLED_Pixel(int16_t x, int16_t y, bool on);
void    DRV_OLED_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, bool on);
void    DRV_OLED_Rect(int16_t x, int16_t y, int16_t w, int16_t h);      /* contorno */
void    DRV_OLED_InvertRect(int16_t x, int16_t y, int16_t w, int16_t h); /* resaltado */
int16_t DRV_OLED_Text(int16_t x, int16_t y, const char *s, uint8_t scale); /* devuelve el ancho */
int16_t DRV_OLED_TextWidth(const char *s, uint8_t scale);
void    DRV_OLED_Present(void);                            /* el framebuffer esta listo para enviarse */

/* comedero-rt: copia con el cerrojo de la APP las paginas que cambiaron;
   DRV_OLED_Update() las envia despues, ya sin el cerrojo. */
void    DRV_OLED_Snapshot(void);

#endif /* DRV_OLED_H */
