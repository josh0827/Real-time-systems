/**
 * @file    app_level.c
 * @brief   Mediana movil, porcentaje calibrado y alarma con histeresis.
 * @ingroup APP_LEVEL
 */
#include "app_level.h"
#include "app_config.h"
#include "app_settings.h"

static uint16_t s_window[CFG_LEVEL_MEDIAN_N];   /* ultimas lecturas validas */
static uint8_t  s_count;                        /* cuantas hay (hasta N) */
static uint8_t  s_next;                         /* donde va la siguiente */
static uint16_t s_mm;
static uint8_t  s_percent;
static bool     s_low;
static bool     s_have_sample;
static uint32_t s_last_valid;
static uint32_t s_now;

void APP_Level_Init(void)
{
    s_count       = 0u;
    s_next        = 0u;
    s_have_sample = false;
    s_low         = false;
}

/* Recoge la muestra nueva del driver, si la hay. */
void APP_Level_Update(uint32_t now)
{
    uint16_t mm = 0u;
    DRV_Ultra_Status_t st = DRV_Ultra_GetSample(&mm);

    s_now = now;
    if (st != DRV_ULTRA_NONE)
    {
        APP_Level_Push(now, st, mm);
    }
}

/* Mete una lectura, recalcula la mediana, el porcentaje y la alarma. */
void APP_Level_Push(uint32_t now, DRV_Ultra_Status_t status, uint16_t mm)
{
    const APP_Settings_t *cfg = APP_Settings_Get();

    s_now = now;
    if ((status != DRV_ULTRA_OK) || (mm < CFG_LEVEL_MIN_VALID_MM) || (mm > CFG_LEVEL_MAX_VALID_MM))
    {
        return;                                          /* sin eco o fuera de rango: se ignora */
    }

    s_window[s_next] = mm;
    s_next = (uint8_t)((s_next + 1u) % CFG_LEVEL_MEDIAN_N);
    if (s_count < CFG_LEVEL_MEDIAN_N)
    {
        s_count++;
    }
    s_last_valid  = now;
    s_have_sample = true;

    s_mm      = APP_Level_Median(s_window, s_count);
    s_percent = APP_Level_ToPercent(s_mm, cfg->level_full_mm, cfg->level_empty_mm);

    if (!s_low && (s_percent <= CFG_LEVEL_LOW_PCT))
    {
        s_low = true;
    }
    else if (s_low && (s_percent >= (CFG_LEVEL_LOW_PCT + CFG_LEVEL_HYST_PCT)))
    {
        s_low = false;
    }
}

/* Valido si hay una lectura buena en los ultimos CFG_LEVEL_STALE_MS. */
bool APP_Level_IsValid(void)
{
    return s_have_sample && ((uint32_t)(s_now - s_last_valid) < CFG_LEVEL_STALE_MS);
}

uint16_t APP_Level_Mm(void)      { return s_mm; }
uint8_t  APP_Level_Percent(void) { return s_percent; }
bool     APP_Level_IsLow(void)   { return APP_Level_IsValid() && s_low; }

/* Mediana por insercion sobre una copia (n <= CFG_LEVEL_MEDIAN_N). */
uint16_t APP_Level_Median(const uint16_t *values, uint8_t n)
{
    uint16_t v[CFG_LEVEL_MEDIAN_N];
    uint8_t i, j;

    if (n == 0u)
    {
        return 0u;
    }
    if (n > CFG_LEVEL_MEDIAN_N)
    {
        n = CFG_LEVEL_MEDIAN_N;
    }
    for (i = 0; i < n; i++)
    {
        uint16_t x = values[i];

        for (j = i; (j > 0u) && (v[j - 1u] > x); j--)
        {
            v[j] = v[j - 1u];
        }
        v[j] = x;
    }
    return v[n / 2u];
}

/* Llena (full_mm) = 100 %, vacia (empty_mm) = 0 %, lineal entre medias y recortado. */
uint8_t APP_Level_ToPercent(uint16_t mm, uint16_t full_mm, uint16_t empty_mm)
{
    if (empty_mm <= full_mm)
    {
        return 0u;                                       /* calibracion imposible */
    }
    if (mm <= full_mm)
    {
        return 100u;
    }
    if (mm >= empty_mm)
    {
        return 0u;
    }
    return (uint8_t)(((uint32_t)(empty_mm - mm) * 100u + (empty_mm - full_mm) / 2u) / (empty_mm - full_mm));
}
