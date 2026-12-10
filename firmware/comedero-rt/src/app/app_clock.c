/**
 * @file    app_clock.c
 * @brief   Copia periodica de la hora del RTC.
 * @ingroup APP_CLOCK
 */
#include "app_clock.h"
#include "app_config.h"
#include "drv_rtc.h"

static APP_Time_t s_now;
static uint32_t   s_last_read;
static bool       s_first = true;

void APP_Clock_Init(void)
{
    s_now.ready = false;
    s_now.valid = false;
    s_first     = true;
}

/* Lee el RTC cada CFG_CLOCK_READ_MS (la primera vez, enseguida). */
void APP_Clock_Update(uint32_t now)
{
    DRV_RTC_Time_t t;

    if (!s_first && ((uint32_t)(now - s_last_read) < CFG_CLOCK_READ_MS))
    {
        return;
    }
    s_first     = false;
    s_last_read = now;

    s_now.ready = DRV_RTC_Get(&t);
    if (s_now.ready)
    {
        s_now.hour    = t.hour;
        s_now.minute  = t.minute;
        s_now.second  = t.second;
        s_now.day_key = t.day_key;
    }
    s_now.valid = s_now.ready && DRV_RTC_IsTimeValid();
}

const APP_Time_t *APP_Clock_Now(void)
{
    return &s_now;
}

uint16_t APP_Clock_MinuteOfDay(void)
{
    return (uint16_t)(s_now.hour * 60u + s_now.minute);
}

/* Ajusta la hora y refresca la copia en la siguiente vuelta. */
bool APP_Clock_Set(uint8_t hour, uint8_t minute)
{
    if (!DRV_RTC_SetTime(hour, minute))
    {
        return false;
    }
    s_first = true;                       /* relee ya, sin esperar el periodo */
    return true;
}

bool APP_Clock_IsPrecise(void)
{
    return DRV_RTC_IsPrecise();
}
