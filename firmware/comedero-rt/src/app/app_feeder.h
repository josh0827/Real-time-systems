/**
 * @file    app_feeder.h
 * @brief   Dosificador: convierte porciones en bolsillos del rotor.
 *
 * @details
 * Una porcion es un bolsillo (60 grados, ~5 g). Los pedidos se acumulan en
 * una cola de porciones; la FSM los sirve de uno en uno, con una pausa entre
 * bolsillos para que caiga la comida, y apaga el driver al terminar.
 *
 * FSM: IDLE -> CALL (aviso sonoro) -> WAKE (EN bajo) -> MOVE -> WAIT_MOVE ->
 * PAUSE -> MOVE ... -> DONE (EN alto) -> IDLE. Detalle en app_feeder.c.
 *
 * Ademas mueve el rotor a mano para la consola ('mover'): IDLE -> JOG_WAKE ->
 * JOG_MOVE -> IDLE. El motor tiene un solo dueno, esta FSM, asi que un
 * movimiento manual y una tanda nunca se pisan.
 *
 * @defgroup APP_FEEDER Dosificador
 * @ingroup  APP
 * @{
 */
#ifndef APP_FEEDER_H
#define APP_FEEDER_H

#include <stdbool.h>
#include <stdint.h>

/** @brief Aplica el perfil del motor, apaga el driver y vacia la cola. */
void     APP_Feeder_Init(void);

/**
 * @brief  Avanza la FSM del dosificador.
 * @param[in] now  Tick actual en ms.
 * @note   Contexto: superloop. Nunca espera al motor: pregunta
 *         DRV_Stepper_IsBusy() en cada vuelta.
 */
void     APP_Feeder_Update(uint32_t now);

/**
 * @brief  Pide porciones; si ya esta sirviendo, se suman a la tanda en curso.
 * @param[in] portions  Porciones a anadir (mayor que 0).
 * @retval true   Aceptadas.
 * @retval false  @p portions es 0 o la cola pasaria de CFG_PENDING_MAX.
 */
bool     APP_Feeder_Request(uint8_t portions);

/**
 * @brief  Cancela la tanda (termina el bolsillo en curso y vacia la cola) y
 *         para en seco un movimiento manual.
 * @note   El bolsillo que se esta moviendo se completa para no desalinear el rotor.
 */
void     APP_Feeder_Cancel(void);

/**
 * @brief  Mueve el rotor a mano, fuera de la cola de porciones (orden 'mover').
 * @param[in] steps  Micropasos: positivo = adelante (el sentido de servir),
 *                   negativo = atras. 3200 = una vuelta.
 * @retval true   Aceptado: la FSM enciende el driver, mueve y lo apaga.
 * @retval false  0 pasos, mas de CFG_JOG_MAX_STEPS o el dosificador ocupado.
 * @note   No cuenta porciones ni cambia el bolsillo de referencia.
 */
bool     APP_Feeder_Jog(int32_t steps);

/** @brief Hay un movimiento manual pedido o en marcha. @return true durante 'mover' */
bool     APP_Feeder_IsJogging(void);

/**
 * @brief  Indica si el dosificador esta trabajando o tiene pedidos.
 * @return true fuera de IDLE, con porciones pendientes o con un movimiento manual.
 */
bool     APP_Feeder_IsBusy(void);

/** @brief Porciones que faltan por servir. @return 0..CFG_PENDING_MAX */
uint8_t  APP_Feeder_Pending(void);

/** @brief Porciones que aun caben en la cola. @return CFG_PENDING_MAX - pendientes */
uint8_t  APP_Feeder_Capacity(void);

/** @brief Porciones servidas desde el arranque. @return Contador acumulado */
uint32_t APP_Feeder_Served(void);

/**
 * @brief  Movimientos que no terminaron en CFG_MOVE_TIMEOUT_MS.
 * @return Contador de fallos desde el arranque.
 * @note   El motor es de lazo abierto: este contador detecta que el
 *         movimiento no termino (timer o driver), no un atasco mecanico.
 */
uint32_t APP_Feeder_Faults(void);

/**
 * @brief  Micropasos del bolsillo @p phase.
 *
 * 3200 / 6 = 533,3: se reparten 533, 533, 534, 533, 533, 534 para que cada
 * vuelta sume exactamente 3200 y el rotor no se desfase.
 *
 * @param[in] phase  Bolsillo 0..5 (se toma modulo CFG_ROTOR_POCKETS).
 * @return Micropasos de ese bolsillo.
 * @note   Funcion pura: se prueba en el PC.
 */
uint32_t APP_Feeder_StepsForPocket(uint8_t phase);

/** @} */

#endif /* APP_FEEDER_H */
