/**
 * @file    drv_oled.c
 * @brief   SSD1306 128 x 64 por I2C1, sobre la API I2C de Zephyr.
 *
 * El dibujo (framebuffer, texto, rectangulos) es el del original, copiado
 * tal cual. Cambia el envio:
 *  - En el superloop era una FSM que lanzaba una transferencia por
 *    interrupcion y volvia. Aqui lo hace un hilo de baja prioridad con
 *    i2c_write(): el hilo se duerme mientras el driver de Zephyr transfiere
 *    por interrupcion, asi que la CPU queda libre para los demas. El codigo
 *    se lee de arriba abajo y la espera no frena a nadie.
 *  - El framebuffer lo escribe la interfaz con el cerrojo de la APP.
 *    DRV_OLED_Snapshot() (con el cerrojo, unos microsegundos) copia las
 *    paginas que cambiaron; DRV_OLED_Update() (sin el cerrojo, hasta ~27 ms
 *    para las 8 paginas) las envia. Asi el cerrojo nunca se retiene durante
 *    una transferencia I2C.
 *  - Si la pantalla no contesta, reintenta cada segundo alternando 0x3C y
 *    0x3D hasta que una conteste, como antes.
 */
#include "drv_oled.h"
#include "font5x7.h"
#include "drv_log.h"

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/i2c.h>

/* ---------------- Configuracion del modulo ---------------- */
#define OLED_COL_OFFSET     0u           /* 0 = SSD1306 (0,96"); 2 = SH1106 (1,3") */
#define OLED_ROTATE_180     0            /* 1 si la pantalla queda montada al reves */
#define OLED_POWER_UP_MS    100u         /* la SSD1306 pide tiempo tras alimentarse */
#define OLED_RETRY_MS       1000u
#define OLED_LOG_FAILS      8u           /* fallos seguidos que se avisan por el log */
#define OLED_PAGES          (DRV_OLED_HEIGHT / 8u)
#define OLED_CTRL_CMD       0x00u
#define OLED_CTRL_DATA      0x40u

static const uint8_t oled_init_cmds[] =
{
    0xAE,                       /* pantalla apagada mientras se configura */
    0xD5, 0x80,                 /* divisor del reloj interno */
    0xA8, 0x3F,                 /* 64 filas */
    0xD3, 0x00,                 /* sin desplazamiento vertical */
    0x40,                       /* primera fila = 0 */
    0x8D, 0x14,                 /* bomba de carga encendida (alimentacion de 3,3 V) */
    0x20, 0x02,                 /* direccionamiento por paginas */
#if OLED_ROTATE_180
    0xA0, 0xC0,
#else
    0xA1, 0xC8,                 /* orientacion habitual */
#endif
    0xDA, 0x12,                 /* conexion de filas para 128 x 64 */
    0x81, 0xCF,                 /* contraste */
    0xD9, 0xF1,                 /* precarga */
    0xDB, 0x40,                 /* nivel VCOMH */
    0xA4,                       /* muestra la RAM */
    0xA6,                       /* sin invertir colores */
    0x2E,                       /* sin desplazamiento automatico */
    0xAF                        /* pantalla encendida */
};

static const uint8_t oled_addrs[] = { 0x3Cu, 0x3Du };

static const struct device *const s_i2c = DEVICE_DT_GET(DT_NODELABEL(i2c1));

static uint8_t s_fb[OLED_PAGES][DRV_OLED_WIDTH];     /* donde dibuja la aplicacion */
static uint8_t s_tx[OLED_PAGES][DRV_OLED_WIDTH];     /* copia que se esta enviando */
static uint8_t s_sent[OLED_PAGES][DRV_OLED_WIDTH];   /* lo que ya tiene la pantalla */
static uint8_t s_dirty;                              /* paginas de s_tx por enviar */
static volatile bool s_present;                      /* la aplicacion pidio mostrar */
static bool     s_force_full;
static volatile bool s_online;
static bool     s_addr_found;
static uint8_t  s_try;
static uint8_t  s_fails;
static uint32_t s_t0;
static bool     s_first = true;

static int DRV_OLED_Write(uint8_t control, const uint8_t *data, size_t len)
{
    uint8_t buf[1u + DRV_OLED_WIDTH];

    if (len > DRV_OLED_WIDTH) {
        return -EINVAL;
    }
    buf[0] = control;
    memcpy(&buf[1], data, len);
    return i2c_write(s_i2c, buf, len + 1u, oled_addrs[s_try]);
}

void DRV_OLED_Init(void)
{
    s_online = false;
    s_first  = true;
    s_t0     = k_uptime_get_32();
    if (!device_is_ready(s_i2c)) {
        DRV_Log_Printf("OLED: el bus i2c1 no esta listo\r\n");
    }
}

/* Con el cerrojo de la APP: copia lo que cambio desde el ultimo envio. */
void DRV_OLED_Snapshot(void)
{
    if (!s_online || (!s_present && !s_force_full)) {
        return;
    }
    s_present = false;
    for (uint8_t p = 0; p < OLED_PAGES; p++) {
        if (s_force_full || (memcmp(s_fb[p], s_sent[p], DRV_OLED_WIDTH) != 0)) {
            memcpy(s_tx[p], s_fb[p], DRV_OLED_WIDTH);
            s_dirty |= (uint8_t)(1u << p);
        }
    }
    s_force_full = false;
}

/* Sin el cerrojo: arranque, reintentos y envio de las paginas copiadas. */
void DRV_OLED_Update(uint32_t now)
{
    if (!s_online) {
        uint32_t wait = s_first ? OLED_POWER_UP_MS : OLED_RETRY_MS;
        int err;

        if ((uint32_t)(now - s_t0) < wait) {
            return;
        }
        s_first = false;
        s_t0    = now;
        err = DRV_OLED_Write(OLED_CTRL_CMD, oled_init_cmds, sizeof oled_init_cmds);
        if (err == 0) {
            DRV_Log_Printf("OLED: contesta en 0x%02X\r\n", oled_addrs[s_try]);
            s_addr_found = true;
            s_fails      = 0u;
            s_force_full = true;                 /* la siguiente copia manda todo */
            s_dirty      = 0u;
            s_online     = true;
        } else {
            if (s_fails < OLED_LOG_FAILS) {
                DRV_Log_Printf("OLED: sin respuesta en 0x%02X (%d)\r\n", oled_addrs[s_try], err);
            }
            if (s_fails < 255u) {
                s_fails++;
            }
            if (!s_addr_found) {
                s_try = (uint8_t)((s_try + 1u) % sizeof oled_addrs);
            }
        }
        return;
    }

    for (uint8_t p = 0; (p < OLED_PAGES) && (s_dirty != 0u); p++) {
        uint8_t cmd[3];

        if ((s_dirty & (1u << p)) == 0u) {
            continue;
        }
        cmd[0] = (uint8_t)(0xB0u | p);
        cmd[1] = (uint8_t)(0x00u | (OLED_COL_OFFSET & 0x0Fu));
        cmd[2] = (uint8_t)(0x10u | (OLED_COL_OFFSET >> 4));
        if ((DRV_OLED_Write(OLED_CTRL_CMD, cmd, sizeof cmd) != 0) ||
            (DRV_OLED_Write(OLED_CTRL_DATA, s_tx[p], DRV_OLED_WIDTH) != 0)) {
            DRV_Log_Printf("OLED: fallo al enviar la pagina %u; reintento en 1 s\r\n", p);
            s_online = false;
            s_t0     = now;
            return;
        }
        memcpy(s_sent[p], s_tx[p], DRV_OLED_WIDTH);
        s_dirty &= (uint8_t)~(1u << p);
    }
}

bool DRV_OLED_IsOnline(void)
{
    return s_online;
}


/* ---------------- Dibujo en el framebuffer ---------------- */

/* Borra el framebuffer (no envia nada hasta Present). */
void DRV_OLED_Clear(void)
{
    memset(s_fb, 0, sizeof s_fb);
}

/* Enciende o apaga un pixel; fuera de la pantalla no hace nada. */
void DRV_OLED_Pixel(int16_t x, int16_t y, bool on)
{
    uint8_t bit;

    if ((x < 0) || (y < 0) || (x >= (int16_t)DRV_OLED_WIDTH) || (y >= (int16_t)DRV_OLED_HEIGHT))
    {
        return;
    }
    bit = (uint8_t)(1u << ((uint16_t)y & 7u));
    if (on)
    {
        s_fb[(uint16_t)y >> 3][x] |= bit;
    }
    else
    {
        s_fb[(uint16_t)y >> 3][x] &= (uint8_t)~bit;
    }
}

/* Rectangulo relleno. */
void DRV_OLED_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, bool on)
{
    int16_t i, j;

    for (j = y; j < (y + h); j++)
    {
        for (i = x; i < (x + w); i++)
        {
            DRV_OLED_Pixel(i, j, on);
        }
    }
}

/* Contorno de un rectangulo. */
void DRV_OLED_Rect(int16_t x, int16_t y, int16_t w, int16_t h)
{
    DRV_OLED_FillRect(x, y, w, 1, true);
    DRV_OLED_FillRect(x, (int16_t)(y + h - 1), w, 1, true);
    DRV_OLED_FillRect(x, y, 1, h, true);
    DRV_OLED_FillRect((int16_t)(x + w - 1), y, 1, h, true);
}

/* Invierte una zona: sirve para resaltar la opcion o el campo elegido. */
void DRV_OLED_InvertRect(int16_t x, int16_t y, int16_t w, int16_t h)
{
    int16_t i, j;

    for (j = y; j < (y + h); j++)
    {
        for (i = x; i < (x + w); i++)
        {
            if ((i >= 0) && (j >= 0) && (i < (int16_t)DRV_OLED_WIDTH) && (j < (int16_t)DRV_OLED_HEIGHT))
            {
                s_fb[(uint16_t)j >> 3][i] ^= (uint8_t)(1u << ((uint16_t)j & 7u));
            }
        }
    }
}

/* Escribe texto con la fuente 5 x 7 ampliada 'scale' veces. Devuelve el ancho en pixeles. */
int16_t DRV_OLED_Text(int16_t x, int16_t y, const char *s, uint8_t scale)
{
    int16_t start = x;
    uint8_t col, row;

    if (scale == 0u)
    {
        scale = 1u;
    }
    for (; *s != '\0'; s++)
    {
        uint8_t c = (uint8_t)*s;
        const uint8_t *glyph;

        if ((c < FONT_FIRST_CHAR) || (c > FONT_LAST_CHAR))
        {
            c = (uint8_t)'?';
        }
        glyph = &font5x7[(c - FONT_FIRST_CHAR) * FONT_WIDTH];
        for (col = 0; col < FONT_WIDTH; col++)
        {
            for (row = 0; row < FONT_HEIGHT; row++)
            {
                if ((glyph[col] & (1u << row)) != 0u)
                {
                    DRV_OLED_FillRect((int16_t)(x + col * scale), (int16_t)(y + row * scale), scale, scale, true);
                }
            }
        }
        x = (int16_t)(x + (FONT_WIDTH + FONT_SPACING) * scale);
    }
    return (x > start) ? (int16_t)(x - start - scale) : 0;
}

/* Ancho que ocuparia un texto, para centrarlo. */
int16_t DRV_OLED_TextWidth(const char *s, uint8_t scale)
{
    int16_t n = (int16_t)strlen(s);

    if (scale == 0u)
    {
        scale = 1u;
    }
    return (n > 0) ? (int16_t)(n * (int16_t)(FONT_WIDTH + FONT_SPACING) * scale - scale) : 0;
}

/* El framebuffer esta completo: el hilo de la OLED enviara lo que cambio. */
void DRV_OLED_Present(void)
{
    s_present = true;
}
