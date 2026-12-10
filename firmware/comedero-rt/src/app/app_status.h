/**
 * @file    app_status.h
 * @brief   Indicadores: LED del shield, sonidos y hora en el display de 7 segmentos.
 *
 * @details
 * | Indicador | Significado                                                        |
 * |-----------|--------------------------------------------------------------------|
 * | LED D1    | latido cada 500 ms (el superloop esta vivo)                         |
 * | LED D2    | pin de instrumentacion (brilla tenue: sube y baja en cada vuelta)   |
 * | LED D3    | dosificador trabajando                                              |
 * | LED D4    | tolva baja (fijo) o sensor sin lectura (parpadea)                   |
 * | 7 seg     | HH.MM con el punto central al ritmo de los segundos; "--.--" sin hora |
 *
 * @defgroup APP_STATUS Indicadores y sonidos
 * @ingroup  APP
 * @{
 */
#ifndef APP_STATUS_H
#define APP_STATUS_H

#include <stdint.h>

/** @brief Sonidos de la aplicacion. */
typedef enum
{
    APP_SOUND_KEY = 0,    /**< clic de tecla */
    APP_SOUND_OK,         /**< confirmacion */
    APP_SOUND_ERROR,      /**< algo no se pudo hacer */
    APP_SOUND_CALL,       /**< aviso antes de servir */
    APP_SOUND_ALARM,      /**< la tolva se esta vaciando */
    APP_SOUND_COUNT       /**< numero de sonidos; no es un sonido */
} APP_Sound_t;

/** @brief Sin sonido pedido y alarma de tolva sin disparar. */
void APP_Status_Init(void);

/**
 * @brief  Actualiza LED, display y zumbador segun el estado de los demas modulos.
 * @param[in] now  Tick actual en ms.
 * @note   Contexto: superloop.
 */
void APP_Status_Update(uint32_t now);

/**
 * @brief  Pide un sonido; se toca en la siguiente vuelta si el sonido esta activo.
 * @param[in] sound  Sonido; uno nuevo sustituye al pedido anterior.
 */
void APP_Status_Sound(APP_Sound_t sound);

/** @} */

#endif /* APP_STATUS_H */
