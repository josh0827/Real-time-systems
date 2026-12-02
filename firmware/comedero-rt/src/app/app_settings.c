/**
 * @file    app_settings.c
 * @brief   Ajustes en RAM con escritura diferida a la flash.
 * @ingroup APP_SETTINGS
 *
 *   CLEAN --Set*()--> DIRTY --CFG_SETTINGS_SAVE_DELAY_MS sin cambios--> SAVING --fin--> CLEAN
 *                       ^  |                                              |
 *                       +--+ otro cambio reinicia la cuenta     fallo, o cambio durante
 *                                                                la escritura: DIRTY otra vez
 */
#include "app_settings.h"
#include "drv_store.h"
#include "drv_log.h"
#include <string.h>

#define SETTINGS_VERSION   1u      /* subir si cambia APP_Settings_t: los ajustes viejos se descartan */

/* Si falla la segunda: se toco APP_Settings_t. Sube SETTINGS_VERSION y actualiza aqui el tamano. */
_Static_assert(sizeof(APP_Settings_t) <= DRV_STORE_MAX_SIZE, "los ajustes no caben en un bloque de la flash");
_Static_assert(sizeof(APP_Settings_t) == 36u, "APP_Settings_t cambio de tamano: revisa SETTINGS_VERSION");

typedef enum
{
    SET_CLEAN = 0,
    SET_DIRTY,
    SET_SAVING
} SetState_t;

static APP_Settings_t s_settings;
static SetState_t     s_state;
static uint32_t       s_t_change;
static bool           s_from_flash;
static bool           s_resave;         /* hubo cambios mientras se escribia la flash */

static void APP_Settings_Touch(uint32_t now);

/* Carga los ajustes guardados; si no hay o no son validos, usa los de fabrica. */
void APP_Settings_Init(void)
{
    APP_Settings_t loaded;

    s_from_flash = DRV_Store_Load(&loaded, sizeof loaded) && APP_Settings_IsValid(&loaded);
    if (s_from_flash)
    {
        s_settings = loaded;
    }
    else
    {
        APP_Settings_Defaults(&s_settings);
    }
    s_state  = SET_CLEAN;
    s_resave = false;
}

/* Escribe la flash cuando los cambios llevan un rato quietos. */
void APP_Settings_Update(uint32_t now)
{
    switch (s_state)
    {
        case SET_DIRTY:
            if ((uint32_t)(now - s_t_change) >= CFG_SETTINGS_SAVE_DELAY_MS)
            {
                if (DRV_Store_Save(&s_settings, sizeof s_settings))
                {
                    s_state = SET_SAVING;
                }
            }
            break;

        case SET_SAVING:
            if (DRV_Store_Result() == DRV_STORE_OK)
            {
                DRV_Log_Printf("ajustes guardados en flash\r\n");
                s_state  = s_resave ? SET_DIRTY : SET_CLEAN;    /* la copia escrita ya era vieja */
                s_resave = false;
            }
            else if (DRV_Store_Result() == DRV_STORE_FAILED)
            {
                DRV_Log_Printf("fallo al guardar en flash, se reintenta\r\n");
                s_t_change = now;
                s_state    = SET_DIRTY;
                s_resave   = false;     /* el reintento ya lleva lo ultimo */
            }
            break;

        case SET_CLEAN:
        default:
            break;
    }
}

const APP_Settings_t *APP_Settings_Get(void)
{
    return &s_settings;
}

/* Cambia una comida si es valida. */
bool APP_Settings_SetMeal(uint8_t idx, const APP_Meal_t *meal, uint32_t now)
{
    if ((idx >= CFG_MEAL_COUNT) || (meal == 0) || !APP_Settings_MealIsValid(meal))
    {
        return false;
    }
    s_settings.meals[idx] = *meal;
    APP_Settings_Touch(now);
    return true;
}

/* Guarda la calibracion de la tolva si la vacia esta claramente mas lejos que la llena. */
bool APP_Settings_SetLevelCal(uint16_t full_mm, uint16_t empty_mm, uint32_t now)
{
    if ((full_mm < CFG_LEVEL_MIN_VALID_MM) || (empty_mm > CFG_LEVEL_MAX_VALID_MM) ||
        (empty_mm < (uint16_t)(full_mm + CFG_LEVEL_CAL_MIN_SPAN_MM)))
    {
        return false;
    }
    s_settings.level_full_mm  = full_mm;
    s_settings.level_empty_mm = empty_mm;
    APP_Settings_Touch(now);
    return true;
}

void APP_Settings_SetSound(bool on, uint32_t now)
{
    s_settings.sound_on = on ? 1u : 0u;
    APP_Settings_Touch(now);
}

bool APP_Settings_LoadedFromFlash(void)
{
    return s_from_flash;
}

bool APP_Settings_SavePending(void)
{
    return s_state != SET_CLEAN;
}

/* Valores de fabrica: desayuno y cena activos, el resto preparado pero apagado. */
void APP_Settings_Defaults(APP_Settings_t *s)
{
    static const APP_Meal_t defaults[CFG_MEAL_COUNT] =
    {
        { 1u,  7u, 0u, 4u },
        { 0u, 12u, 0u, 2u },
        { 1u, 19u, 0u, 4u },
        { 0u, 22u, 0u, 2u },
        { 0u,  9u, 0u, 2u },
        { 0u, 16u, 0u, 2u },
    };

    memset(s, 0, sizeof *s);
    s->version = SETTINGS_VERSION;
    memcpy(s->meals, defaults, sizeof defaults);
    s->level_full_mm  = CFG_LEVEL_FULL_MM;
    s->level_empty_mm = CFG_LEVEL_EMPTY_MM;
    s->sound_on       = CFG_SOUND_DEFAULT;
}

/* Rechaza ajustes de otra version o con valores fuera de rango. */
bool APP_Settings_IsValid(const APP_Settings_t *s)
{
    uint8_t i;

    if ((s == 0) || (s->version != SETTINGS_VERSION))
    {
        return false;
    }
    for (i = 0; i < CFG_MEAL_COUNT; i++)
    {
        if (!APP_Settings_MealIsValid(&s->meals[i]))
        {
            return false;
        }
    }
    return (s->level_full_mm >= CFG_LEVEL_MIN_VALID_MM) &&
           (s->level_empty_mm <= CFG_LEVEL_MAX_VALID_MM) &&
           (s->level_empty_mm >= (uint16_t)(s->level_full_mm + CFG_LEVEL_CAL_MIN_SPAN_MM)) &&
           (s->sound_on <= 1u);
}

bool APP_Settings_MealIsValid(const APP_Meal_t *m)
{
    return (m->enabled <= 1u) && (m->hour <= 23u) && (m->minute <= 59u) &&
           (m->portions >= CFG_PORTIONS_MIN) && (m->portions <= CFG_PORTIONS_MAX);
}

/** @brief Marca un cambio y reinicia la cuenta atras del guardado. */
static void APP_Settings_Touch(uint32_t now)
{
    s_t_change = now;
    if (s_state == SET_SAVING)
    {
        s_resave = true;          /* DRV_Store ya copio la version anterior */
    }
    else
    {
        s_state = SET_DIRTY;
    }
}
