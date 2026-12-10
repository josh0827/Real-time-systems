/**
 * @file    app_settings.h
 * @brief   Ajustes del usuario (comidas y calibracion) con guardado en flash.
 *
 * @details
 * El resto de la aplicacion lee con APP_Settings_Get() y cambia con las
 * funciones Set. Cada cambio arranca una cuenta atras; al vencer se escribe
 * la flash una sola vez, aunque se hayan tocado varias comidas seguidas.
 *
 * @defgroup APP_SETTINGS Ajustes persistentes
 * @ingroup  APP
 * @{
 */
#ifndef APP_SETTINGS_H
#define APP_SETTINGS_H

#include <stdbool.h>
#include <stdint.h>
#include "app_config.h"

/** @brief Una comida programada. */
typedef struct
{
    uint8_t enabled;     /**< 0 = no se sirve, 1 = activa */
    uint8_t hour;        /**< 0..23 */
    uint8_t minute;      /**< 0..59 */
    uint8_t portions;    /**< CFG_PORTIONS_MIN..CFG_PORTIONS_MAX */
} APP_Meal_t;

/**
 * @brief Todo lo que se guarda en la flash (36 bytes).
 * @warning Si cambia esta estructura hay que subir SETTINGS_VERSION en
 *          app_settings.c: los ajustes viejos se descartan en vez de leerse mal.
 */
typedef struct
{
    uint32_t   version;                   /**< cambia si se modifica esta estructura */
    APP_Meal_t meals[CFG_MEAL_COUNT];     /**< las comidas programables */
    uint16_t   level_full_mm;             /**< lectura con la tolva llena */
    uint16_t   level_empty_mm;            /**< lectura con la tolva vacia */
    uint8_t    sound_on;                  /**< 1 = sonidos activos */
    uint8_t    reserved[3];               /**< relleno hasta multiplo de 4 bytes */
} APP_Settings_t;

/** @brief Carga los ajustes de la flash; si no hay o no son validos, los de fabrica. */
void                  APP_Settings_Init(void);

/**
 * @brief  Escribe la flash cuando los cambios llevan CFG_SETTINGS_SAVE_DELAY_MS quietos.
 * @param[in] now  Tick actual en ms.
 * @note   Si la escritura falla se reintenta. Contexto: superloop.
 */
void                  APP_Settings_Update(uint32_t now);

/**
 * @brief  Ajustes en uso.
 * @return Puntero a la copia en RAM (solo lectura, siempre valido).
 */
const APP_Settings_t *APP_Settings_Get(void);

/**
 * @brief  Cambia una comida si es valida.
 * @param[in] idx   Comida 0..CFG_MEAL_COUNT-1.
 * @param[in] meal  Valores nuevos.
 * @param[in] now   Tick actual (arranca la cuenta atras del guardado).
 * @return true si se acepto; false si el indice o los valores no son validos.
 */
bool                  APP_Settings_SetMeal(uint8_t idx, const APP_Meal_t *meal, uint32_t now);

/**
 * @brief  Guarda la calibracion de la tolva.
 * @param[in] full_mm   Lectura con la tolva llena.
 * @param[in] empty_mm  Lectura con la tolva vacia.
 * @param[in] now       Tick actual.
 * @return false si la vacia no esta al menos CFG_LEVEL_CAL_MIN_SPAN_MM mas
 *         lejos que la llena o si alguna queda fuera de rango.
 */
bool                  APP_Settings_SetLevelCal(uint16_t full_mm, uint16_t empty_mm, uint32_t now);

/**
 * @brief  Activa o desactiva los sonidos.
 * @param[in] on   true = sonido activo.
 * @param[in] now  Tick actual.
 */
void                  APP_Settings_SetSound(bool on, uint32_t now);

/** @brief Origen de los ajustes. @return true si se cargaron de la flash al arrancar */
bool                  APP_Settings_LoadedFromFlash(void);

/** @brief Cambios sin escribir. @return true si hay un guardado pendiente o en curso */
bool                  APP_Settings_SavePending(void);

/**
 * @brief  Valores de fabrica: desayuno (07:00) y cena (19:00) de 4 porciones;
 *         el resto preparadas pero apagadas.
 * @param[out] s  Destino.
 */
void APP_Settings_Defaults(APP_Settings_t *s);

/**
 * @brief  Valida un bloque de ajustes completo.
 * @param[in] s  Ajustes a comprobar (puede ser NULL).
 * @return false si es de otra version o tiene algun valor fuera de rango.
 */
bool APP_Settings_IsValid(const APP_Settings_t *s);

/**
 * @brief  Valida una comida.
 * @param[in] m  Comida a comprobar.
 * @return true si todos sus campos estan en rango.
 */
bool APP_Settings_MealIsValid(const APP_Meal_t *m);

/** @} */

#endif /* APP_SETTINGS_H */
