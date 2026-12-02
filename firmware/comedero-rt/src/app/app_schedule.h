/**
 * @file    app_schedule.h
 * @brief   Dispara las comidas programadas una sola vez en su minuto.
 *
 * @details
 * Cada comida recuerda el ultimo "sello" (dia y minuto) en que se sirvio.
 * Si el superloop pasa 300 veces por las 07:00, solo la primera sirve.
 * Sin hora valida (tras un corte de luz) no se sirve nada programado.
 *
 * @defgroup APP_SCHEDULE Horarios
 * @ingroup  APP
 * @{
 */
#ifndef APP_SCHEDULE_H
#define APP_SCHEDULE_H

#include <stdbool.h>
#include <stdint.h>
#include "app_settings.h"

/** @brief Memoria de disparos: evita repetir una comida en el mismo minuto. */
typedef struct
{
    uint32_t fired[CFG_MEAL_COUNT];   /**< sello del ultimo disparo; 0 = nunca */
} APP_ScheduleMem_t;

/** @brief Olvida los disparos y espera al RTC. */
void APP_Schedule_Init(void);

/**
 * @brief  Comprueba los horarios contra la hora y pide las porciones al dosificador.
 * @param[in] now  Tick actual en ms (no se usa: el tiempo lo da el RTC).
 * @note   Si las porciones no caben en la cola, se recortan en vez de perderse.
 *         Contexto: superloop.
 */
void APP_Schedule_Update(uint32_t now);

/**
 * @brief  Comidas que tocan ahora y aun no se sirvieron en este minuto.
 * @param[in,out] mem            Memoria de disparos; se marcan las que tocan.
 * @param[in]     meals          Las CFG_MEAL_COUNT comidas programadas.
 * @param[in]     day_key        Clave del dia (APP_Time_t::day_key).
 * @param[in]     minute_of_day  Minuto del dia, 0..1439.
 * @param[out]    portions       Suma de porciones de las disparadas (max. 255).
 *                               Puede ser NULL.
 * @return Mascara de bits de las comidas disparadas (bit i = comida i).
 * @note   Funcion pura: se prueba en el PC.
 */
uint8_t APP_Schedule_Due(APP_ScheduleMem_t *mem, const APP_Meal_t meals[CFG_MEAL_COUNT],
                         uint16_t day_key, uint16_t minute_of_day, uint8_t *portions);

/**
 * @brief  Marca como servidas las que tocan ahora, sin servirlas.
 * @param[in,out] mem            Memoria de disparos.
 * @param[in]     meals          Comidas programadas.
 * @param[in]     day_key        Clave del dia.
 * @param[in]     minute_of_day  Minuto del dia.
 * @note   Se usa tras un reset en caliente para no repetir la comida del minuto en curso.
 */
void APP_Schedule_Prime(APP_ScheduleMem_t *mem, const APP_Meal_t meals[CFG_MEAL_COUNT],
                        uint16_t day_key, uint16_t minute_of_day);

/**
 * @brief  Proxima comida activa estrictamente despues de @p minute_of_day.
 * @param[in]  meals          Comidas programadas.
 * @param[in]  minute_of_day  Minuto actual (da la vuelta a medianoche).
 * @param[out] idx            Indice de la comida encontrada. Puede ser NULL.
 * @retval true   Hay al menos una comida activa.
 * @retval false  Ninguna comida activa.
 * @note   Funcion pura: se prueba en el PC.
 */
bool APP_Schedule_Next(const APP_Meal_t meals[CFG_MEAL_COUNT], uint16_t minute_of_day, uint8_t *idx);

/** @} */

#endif /* APP_SCHEDULE_H */
