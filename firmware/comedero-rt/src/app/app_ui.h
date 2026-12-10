/**
 * @file    app_ui.h
 * @brief   Interfaz en la OLED: pantalla de inicio y menu para programar las comidas.
 *
 * @details
 * Teclas (los 3 botones del shield, ver CFG_KEY_* en app_config.h):
 *  - S1 corto = OK / siguiente; S1 largo = atras (y cancelar si esta sirviendo).
 *  - S2 = bajar / restar; S3 = subir / sumar (manteniendo, repiten).
 *
 * Pantallas (cada una es un estado de la FSM de la interfaz):
 * @verbatim
   HOME --OK--> MENU --> HORARIOS --> EDITAR COMIDA (hora, minuto, porciones, activa)
                     --> DAR COMIDA AHORA
                     --> AJUSTAR HORA
                     --> CALIBRAR TOLVA (vacia y llena)
                     --> Sonido si/no
   @endverbatim
 * Tras CFG_UI_IDLE_TIMEOUT_MS sin tocar nada vuelve a HOME sin guardar.
 *
 * @defgroup APP_UI Interfaz de usuario
 * @ingroup  APP
 * @{
 */
#ifndef APP_UI_H
#define APP_UI_H

#include <stdint.h>

/** @brief Estados de la interfaz (pantallas), expuestos para las pruebas. */
typedef enum
{
    UI_HOME = 0,      /**< inicio: nivel, hora, proxima comida y avisos */
    UI_MENU,          /**< menu principal */
    UI_MEALS,         /**< lista de las comidas */
    UI_MEAL_EDIT,     /**< edicion de una comida */
    UI_CLOCK_EDIT,    /**< ajuste de la hora */
    UI_FEED_NOW,      /**< dar comida ahora */
    UI_CAL_EMPTY,     /**< calibracion: lectura con la tolva vacia */
    UI_CAL_FULL,      /**< calibracion: lectura con la tolva llena */
    UI_MESSAGE        /**< aviso temporal ("Guardado", errores) */
} APP_UiScreen_t;

/** @brief Configura los modos de los botones y muestra la pantalla de inicio. */
void           APP_UI_Init(void);

/**
 * @brief  Atiende teclas, tiempos y redibujo de la pantalla.
 * @param[in] now  Tick actual en ms.
 * @note   Dibujar no espera a la OLED: DRV_OLED envia despues solo lo que
 *         cambio. Contexto: superloop.
 */
void           APP_UI_Update(uint32_t now);

/** @brief Pantalla actual. @return Estado de la FSM de la interfaz */
APP_UiScreen_t APP_UI_Screen(void);

/** @} */

#endif /* APP_UI_H */
