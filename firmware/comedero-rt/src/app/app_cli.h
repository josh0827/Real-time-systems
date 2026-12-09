/**
 * @file    app_cli.h
 * @brief   Consola de ordenes por el puerto serie (USART2, COM virtual del ST-LINK).
 *
 * @details
 * | Orden            | Que hace                                                      |
 * |------------------|---------------------------------------------------------------|
 * | ayuda            | lista de ordenes                                              |
 * | estado           | version, hora, tolva y dosificador                            |
 * | servir <n>       | pide n porciones, como "Dar comida ahora" (1..CFG_PENDING_MAX) |
 * | mover <pasos>    | gira el rotor: 3200 = 1 vuelta, 533 = 1 bolsillo, negativo = atras |
 * | parar            | corta 'mover'; una tanda termina el bolsillo en curso         |
 *
 * La linea la arma drv_log (eco y retroceso); aqui solo se interpreta. La
 * consola no toca el motor: le pide los movimientos al dosificador, que es su
 * unico dueno. Por eso se prueba en el PC como el resto de la capa APP.
 *
 * @defgroup APP_CLI Consola de ordenes
 * @ingroup  APP
 * @{
 */
#ifndef APP_CLI_H
#define APP_CLI_H

/**
 * @brief  Interpreta y ejecuta una linea de la consola.
 * @param[in] line  Linea sin el fin de linea, terminada en '\0'. Una linea
 *                  vacia o solo con espacios no hace nada.
 * @note   Contexto: superloop. Responde por DRV_Log_Printf y nunca espera.
 */
void APP_Cli_Execute(const char *line);

/** @} */

#endif /* APP_CLI_H */
