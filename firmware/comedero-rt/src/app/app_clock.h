/**
 * @file    app_clock.h
 * @brief   Hora del dia para la aplicacion, leida del RTC cada CFG_CLOCK_READ_MS.
 *
 * @details
 * El resto de modulos consulta la copia en RAM (APP_Clock_Now) en lugar de
 * leer el RTC cada vez.
 *
 * @defgroup APP_CLOCK Hora del dia
 * @ingroup  APP
 * @{
 */
#ifndef APP_CLOCK_H
#define APP_CLOCK_H

#include <stdbool.h>
#include <stdint.h>

/** @brief Copia de la hora que usan los demas modulos. */
typedef struct
{
    uint8_t  hour;       /**< 0..23 */
    uint8_t  minute;     /**< 0..59 */
    uint8_t  second;     /**< 0..59 */
    uint16_t day_key;    /**< cambia a medianoche */
    bool     ready;      /**< el RTC esta contando */
    bool     valid;      /**< la hora fue ajustada desde el ultimo corte de luz */
} APP_Time_t;

/** @brief Marca la copia como no lista; la primera lectura es inmediata. */
void              APP_Clock_Init(void);

/**
 * @brief  Refresca la copia de la hora cada CFG_CLOCK_READ_MS.
 * @param[in] now  Tick actual en ms.
 * @note   Contexto: superloop.
 */
void              APP_Clock_Update(uint32_t now);

/**
 * @brief  Ultima hora leida.
 * @return Puntero a la copia interna (solo lectura, siempre valido).
 */
const APP_Time_t *APP_Clock_Now(void);

/**
 * @brief  Minuto del dia de la ultima lectura.
 * @return 0..1439 (hour * 60 + minute).
 */
uint16_t          APP_Clock_MinuteOfDay(void);

/**
 * @brief  Ajusta la hora del RTC y fuerza una relectura en la siguiente vuelta.
 * @param[in] hour    0..23.
 * @param[in] minute  0..59.
 * @return true si el RTC acepto la hora.
 */
bool              APP_Clock_Set(uint8_t hour, uint8_t minute);

/**
 * @brief  Fuente del reloj.
 * @return true con el cristal LSE; false con el LSI interno.
 */
bool              APP_Clock_IsPrecise(void);

/** @} */

#endif /* APP_CLOCK_H */
