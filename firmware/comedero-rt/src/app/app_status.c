/**
 * @file    app_status.c
 * @brief   LED, sonidos y display de 7 segmentos a partir del estado de los demas modulos.
 * @ingroup APP_STATUS
 */
#include "app_status.h"
#include "app_config.h"
#include "app_clock.h"
#include "app_feeder.h"
#include "app_level.h"
#include "app_settings.h"
#include "bsp.h"
#include "drv_buzzer.h"
#include "drv_display7.h"

#define STATUS_BLINK_MS     250u     /* parpadeo de avisos */
#define SOUND_NONE          0xFFu

/* Patrones del zumbador: ms sonando, ms callado, ..., 0 */
static const uint16_t snd_key[]   = { 15, 0 };
static const uint16_t snd_ok[]    = { 60, 60, 60, 0 };
static const uint16_t snd_error[] = { 400, 0 };
static const uint16_t snd_call[]  = { 120, 100, 120, 100, 250, 0 };
static const uint16_t snd_alarm[] = { 200, 150, 200, 150, 200, 0 };
static const uint16_t *const sounds[APP_SOUND_COUNT] = { snd_key, snd_ok, snd_error, snd_call, snd_alarm };

static uint32_t s_last_beat;
static bool     s_beat;
static bool     s_was_low;
static uint8_t  s_sound_request = SOUND_NONE;

static void APP_Status_Display(uint32_t now);

void APP_Status_Init(void)
{
    s_sound_request = SOUND_NONE;
    s_was_low       = false;
}

void APP_Status_Update(uint32_t now)
{
    bool low = APP_Level_IsLow();

    /* Latido */
    if ((uint32_t)(now - s_last_beat) >= CFG_HEARTBEAT_MS)
    {
        s_last_beat = now;
        s_beat      = !s_beat;
        BSP_Led_Set(BSP_LED_1, s_beat);
    }

    BSP_Led_Set(BSP_LED_3, APP_Feeder_IsBusy());

    if (APP_Level_IsValid())
    {
        BSP_Led_Set(BSP_LED_4, low);
    }
    else
    {
        BSP_Led_Set(BSP_LED_4, ((now / STATUS_BLINK_MS) & 1u) != 0u);   /* sensor sin lectura */
    }

    /* Aviso una sola vez al entrar en "tolva baja" */
    if (low && !s_was_low)
    {
        APP_Status_Sound(APP_SOUND_ALARM);
    }
    s_was_low = low;

    /* Sonido pedido por otro modulo; uno nuevo sustituye al anterior */
    if (s_sound_request != SOUND_NONE)
    {
        if (APP_Settings_Get()->sound_on != 0u)
        {
            DRV_Buzzer_Play(sounds[s_sound_request], now);
        }
        s_sound_request = SOUND_NONE;
    }

    APP_Status_Display(now);
}

void APP_Status_Sound(APP_Sound_t sound)
{
    if (sound < APP_SOUND_COUNT)
    {
        s_sound_request = (uint8_t)sound;
    }
}

/** @brief HH.MM con el punto del segundo digito al ritmo de los segundos. */
static void APP_Status_Display(uint32_t now)
{
    const APP_Time_t *t = APP_Clock_Now();
    uint8_t seg[DRV_DISP7_DIGITS];

    if (t->valid)
    {
        seg[0] = DRV_Disp7_Digit(t->hour / 10u);
        seg[1] = DRV_Disp7_Digit(t->hour % 10u);
        seg[2] = DRV_Disp7_Digit(t->minute / 10u);
        seg[3] = DRV_Disp7_Digit(t->minute % 10u);
        if ((t->second & 1u) == 0u)
        {
            seg[1] &= (uint8_t)~DRV_DISP7_DP_MASK;                    /* punto encendido */
        }
    }
    else
    {
        bool on = ((now / (2u * STATUS_BLINK_MS)) & 1u) != 0u;
        uint8_t v = on ? DRV_DISP7_DASH : DRV_DISP7_BLANK;

        seg[0] = v;
        seg[1] = on ? (uint8_t)(DRV_DISP7_DASH & ~DRV_DISP7_DP_MASK) : DRV_DISP7_BLANK;
        seg[2] = v;
        seg[3] = v;
    }
    DRV_Disp7_Set(seg);
}
