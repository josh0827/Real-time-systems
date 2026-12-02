/**
 * @file    app_schedule.c
 * @brief   Comprobacion de horarios contra la hora del RTC.
 * @ingroup APP_SCHEDULE
 *
 *   WAIT_CLOCK --RTC listo y hora valida al arrancar--> Prime -> RUNNING
 *   WAIT_CLOCK --RTC listo, hora sin ajustar--------------------> RUNNING
 *   RUNNING: en cada vuelta, si la hora es valida, Due() y pedido al dosificador
 *
 * Prime solo se hace si la hora ya era valida al arrancar (reset en caliente):
 * evita servir dos veces la comida del minuto en que se pulso reset. Si la
 * hora la pone el usuario despues, la comida de ese minuto si se sirve.
 */
#include "app_schedule.h"
#include "app_clock.h"
#include "app_feeder.h"
#include "drv_log.h"

#define MINUTES_PER_DAY  1440u

typedef enum
{
    SCH_WAIT_CLOCK = 0,
    SCH_RUNNING
} SchState_t;

static APP_ScheduleMem_t s_mem;
static SchState_t        s_state;

static uint32_t APP_Schedule_Stamp(uint16_t day_key, uint16_t minute_of_day);

void APP_Schedule_Init(void)
{
    uint8_t i;

    for (i = 0; i < CFG_MEAL_COUNT; i++)
    {
        s_mem.fired[i] = 0u;
    }
    s_state = SCH_WAIT_CLOCK;
}

void APP_Schedule_Update(uint32_t now)
{
    const APP_Time_t     *t = APP_Clock_Now();
    const APP_Settings_t *s = APP_Settings_Get();
    uint8_t portions = 0u;
    uint8_t mask;

    (void)now;
    switch (s_state)
    {
        case SCH_WAIT_CLOCK:
            if (t->ready)
            {
                if (t->valid)
                {
                    APP_Schedule_Prime(&s_mem, s->meals, t->day_key, APP_Clock_MinuteOfDay());
                }
                s_state = SCH_RUNNING;
            }
            break;

        case SCH_RUNNING:
        default:
            if (!t->valid)
            {
                return;                                  /* sin hora no se sirve nada programado */
            }
            mask = APP_Schedule_Due(&s_mem, s->meals, t->day_key, APP_Clock_MinuteOfDay(), &portions);
            if (mask != 0u)
            {
                DRV_Log_Printf("%02u:%02u comida programada (mascara 0x%02X): %u porciones\r\n",
                               t->hour, t->minute, mask, portions);
                if (portions > APP_Feeder_Capacity())
                {
                    DRV_Log_Printf("solo caben %u en la cola: se recorta\r\n", APP_Feeder_Capacity());
                    portions = APP_Feeder_Capacity();          /* mejor servir algo que nada */
                }
                (void)APP_Feeder_Request(portions);
            }
            break;
    }
}

uint8_t APP_Schedule_Due(APP_ScheduleMem_t *mem, const APP_Meal_t meals[CFG_MEAL_COUNT],
                         uint16_t day_key, uint16_t minute_of_day, uint8_t *portions)
{
    uint32_t stamp = APP_Schedule_Stamp(day_key, minute_of_day);
    uint8_t  mask  = 0u;
    uint16_t total = 0u;
    uint8_t  i;

    for (i = 0; i < CFG_MEAL_COUNT; i++)
    {
        uint16_t meal_minute = (uint16_t)(meals[i].hour * 60u + meals[i].minute);

        if ((meals[i].enabled != 0u) && (meal_minute == minute_of_day) && (mem->fired[i] != stamp))
        {
            mem->fired[i] = stamp;
            mask  |= (uint8_t)(1u << i);
            total += meals[i].portions;
        }
    }
    if (portions != 0)
    {
        *portions = (total > 255u) ? 255u : (uint8_t)total;
    }
    return mask;
}

void APP_Schedule_Prime(APP_ScheduleMem_t *mem, const APP_Meal_t meals[CFG_MEAL_COUNT],
                        uint16_t day_key, uint16_t minute_of_day)
{
    (void)APP_Schedule_Due(mem, meals, day_key, minute_of_day, 0);
}

bool APP_Schedule_Next(const APP_Meal_t meals[CFG_MEAL_COUNT], uint16_t minute_of_day, uint8_t *idx)
{
    uint16_t best_dist = 0xFFFFu;
    bool     found     = false;
    uint8_t  i;

    for (i = 0; i < CFG_MEAL_COUNT; i++)
    {
        uint16_t meal_minute, dist;

        if (meals[i].enabled == 0u)
        {
            continue;
        }
        meal_minute = (uint16_t)(meals[i].hour * 60u + meals[i].minute);
        dist = (uint16_t)((meal_minute + MINUTES_PER_DAY - minute_of_day) % MINUTES_PER_DAY);
        if (dist == 0u)
        {
            dist = MINUTES_PER_DAY;                       /* la de este minuto ya es de manana */
        }
        if (dist < best_dist)
        {
            best_dist = dist;
            found     = true;
            if (idx != 0)
            {
                *idx = i;
            }
        }
    }
    return found;
}

/** @brief Sello unico por dia y minuto; el +1 deja el 0 para "nunca". */
static uint32_t APP_Schedule_Stamp(uint16_t day_key, uint16_t minute_of_day)
{
    return (uint32_t)day_key * MINUTES_PER_DAY + minute_of_day + 1u;
}
