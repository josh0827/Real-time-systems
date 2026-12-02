/**
 * @file    drv_buzzer.c
 * @brief   Recorre un patron sonido/silencio con el tick global.
 */
#include "drv_buzzer.h"
#include "bsp.h"

static const uint16_t *s_pattern;   /* patron en curso, NULL si no suena nada */
static uint8_t  s_step;             /* posicion en el patron: par = sonido, impar = silencio */
static uint32_t s_t0;

void DRV_Buzzer_Init(void)
{
    s_pattern = 0;
    BSP_Buzzer_Set(false);
}

/* Arranca un patron desde el principio. */
void DRV_Buzzer_Play(const uint16_t *pattern, uint32_t now)
{
    if ((pattern == 0) || (pattern[0] == 0u))
    {
        DRV_Buzzer_Stop();
        return;
    }
    s_pattern = pattern;
    s_step    = 0u;
    s_t0      = now;
    BSP_Buzzer_Set(true);
}

void DRV_Buzzer_Stop(void)
{
    s_pattern = 0;
    BSP_Buzzer_Set(false);
}

/* Pasa al siguiente tramo cuando vence el actual. */
void DRV_Buzzer_Update(uint32_t now)
{
    if (s_pattern == 0)
    {
        return;
    }
    if ((uint32_t)(now - s_t0) < s_pattern[s_step])
    {
        return;
    }
    s_t0 = now;
    s_step++;
    if (s_pattern[s_step] == 0u)
    {
        DRV_Buzzer_Stop();                        /* fin del patron */
        return;
    }
    BSP_Buzzer_Set((s_step & 1u) == 0u);          /* pares suenan, impares callan */
}

bool DRV_Buzzer_IsPlaying(void)
{
    return s_pattern != 0;
}
