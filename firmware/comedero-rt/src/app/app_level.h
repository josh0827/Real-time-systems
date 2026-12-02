/**
 * @file    app_level.h
 * @brief   Nivel de comida en la tolva a partir del HC-SR04.
 *
 * @details
 * Las croquetas devuelven ecos irregulares, asi que se usa la mediana de las
 * ultimas CFG_LEVEL_MEDIAN_N lecturas validas: un eco suelto no mueve el
 * valor. La distancia se pasa a porcentaje con la calibracion guardada
 * (lectura con la tolva llena y vacia) y la alarma de "tolva baja" tiene
 * histeresis para no encenderse y apagarse en el limite.
 *
 * @defgroup APP_LEVEL Nivel de la tolva
 * @ingroup  APP
 * @{
 */
#ifndef APP_LEVEL_H
#define APP_LEVEL_H

#include <stdbool.h>
#include <stdint.h>
#include "drv_ultrasonic.h"

/** @brief Ventana vacia y alarma apagada. */
void     APP_Level_Init(void);

/**
 * @brief  Recoge la muestra nueva del driver, si la hay.
 * @param[in] now  Tick actual en ms.
 * @note   Contexto: superloop.
 */
void     APP_Level_Update(uint32_t now);

/**
 * @brief  Mete una lectura y recalcula mediana, porcentaje y alarma.
 * @param[in] now     Tick de la lectura en ms.
 * @param[in] status  Resultado del driver; solo DRV_ULTRA_OK cuenta.
 * @param[in] mm      Distancia medida.
 * @note   Las lecturas fuera de [CFG_LEVEL_MIN_VALID_MM, CFG_LEVEL_MAX_VALID_MM]
 *         se ignoran. Es la entrada que usan las pruebas en el PC.
 */
void     APP_Level_Push(uint32_t now, DRV_Ultra_Status_t status, uint16_t mm);

/**
 * @brief  Indica si hay una lectura valida reciente.
 * @return true si la ultima buena tiene menos de CFG_LEVEL_STALE_MS.
 */
bool     APP_Level_IsValid(void);

/** @brief Distancia filtrada (mediana). @return mm desde el sensor hasta la comida */
uint16_t APP_Level_Mm(void);

/** @brief Nivel de la tolva. @return 0..100 % segun la calibracion */
uint8_t  APP_Level_Percent(void);

/**
 * @brief  Alarma de tolva baja, con histeresis.
 * @return true si la lectura es valida y el nivel bajo de CFG_LEVEL_LOW_PCT
 *         (y aun no ha subido de LOW + HYST).
 */
bool     APP_Level_IsLow(void);

/**
 * @brief  Mediana de @p n valores (insercion sobre una copia).
 * @param[in] values  Valores; no se modifican.
 * @param[in] n       Cuantos; se recorta a CFG_LEVEL_MEDIAN_N.
 * @return Mediana (el central; con n par, el superior de los dos); 0 si n = 0.
 * @note   Funcion pura: se prueba en el PC.
 */
uint16_t APP_Level_Median(const uint16_t *values, uint8_t n);

/**
 * @brief  Pasa una distancia a porcentaje con una calibracion.
 * @param[in] mm        Distancia medida.
 * @param[in] full_mm   Lectura con la tolva llena (100 %).
 * @param[in] empty_mm  Lectura con la tolva vacia (0 %).
 * @return 0..100, lineal y redondeado; 0 si la calibracion es imposible.
 * @note   Funcion pura: se prueba en el PC.
 */
uint8_t  APP_Level_ToPercent(uint16_t mm, uint16_t full_mm, uint16_t empty_mm);

/** @} */

#endif /* APP_LEVEL_H */
