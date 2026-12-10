/**
 * @file    app_config.h
 * @brief   Todos los parametros de la aplicacion en un solo sitio.
 *
 * @details
 * Mecanica tomada del modelo 3D (comedero-gatos-rapido/README.md): rotor de
 * 6 bolsillos de ~5 g, NEMA 17 de 200 pasos con el A4988 a 1/16 de paso
 * (MS1, MS2 y MS3 a 3,3 V en la protoboard).
 *
 * Ningun otro archivo de la capa APP lleva numeros de ajuste: todo valor que
 * se pueda querer cambiar esta aqui, con su unidad en el nombre (_MS, _MM,
 * _SPS, _PCT).
 *
 * @defgroup APP_CONFIG Parametros de configuracion
 * @ingroup  APP
 * @{
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/** @name Mecanica del dosificador */
/** @{ */
#define CFG_MOTOR_FULL_STEPS      200u      /**< pasos por vuelta del NEMA 17 (1,8 grados) */
#define CFG_MICROSTEPS            16u       /**< micropasos por paso: MS1-MS3 a 3,3 V */
#define CFG_STEPS_PER_REV         (CFG_MOTOR_FULL_STEPS * CFG_MICROSTEPS)   /**< 3200 micropasos por vuelta */
#define CFG_ROTOR_POCKETS         6u        /**< bolsillos del rotor: 60 grados, 533,3 micropasos cada uno */
#define CFG_ROTOR_FORWARD_SIGN    (1)       /**< signo del giro "adelante": +1 desde la 1.1.1, en este sentido no se traba la comida con la tolva llena */
#define CFG_GRAMS_PER_PORTION     5u        /**< gramos por porcion (1 porcion = 1 bolsillo); calibrar con bascula */
/** @} */

/** @name Perfil de velocidad del motor (micropasos por segundo)
 *  1600 micropasos/s = media vuelta por segundo (30 rpm). */
/** @{ */
#define CFG_STEP_START_SPS        400u      /**< velocidad al arrancar y al llegar */
#define CFG_STEP_MAX_SPS          1600u     /**< velocidad de crucero */
#define CFG_STEP_ACCEL            8u        /**< +8 pasos/s por paso: 150 pasos de rampa */
/** @} */

/** @name Tiempos del dosificador */
/** @{ */
#define CFG_DRIVER_WAKE_MS        5u        /**< EN bajo -> primer paso */
#define CFG_POCKET_PAUSE_MS       300u      /**< pausa entre bolsillos para que caiga la comida */
#define CFG_FEED_CALL_MS          700u      /**< duracion del aviso sonoro antes de servir */
#define CFG_MOVE_TIMEOUT_MS       5000u     /**< un bolsillo tarda ~0,5 s; mas que esto es un fallo */
#define CFG_JOG_MAX_STEPS         (10u * CFG_STEPS_PER_REV)   /**< 'mover' de la consola: hasta 10 vueltas por orden */
/** @} */

/** @name Porciones y horarios */
/** @{ */
#define CFG_MEAL_COUNT            6u        /**< comidas programables al dia */
#define CFG_PORTIONS_MIN          1u        /**< porciones minimas por comida */
#define CFG_PORTIONS_MAX          20u       /**< porciones maximas por comida: 20 x 5 g = 100 g, menos que la tolva */
#define CFG_PENDING_MAX           40u       /**< porciones acumuladas como maximo en la cola del dosificador */
/** @} */

/** @name Nivel de la tolva (HC-SR04) */
/** @{ */
#define CFG_LEVEL_FULL_MM         20u       /**< lectura con la tolva llena (por defecto, hasta calibrar) */
#define CFG_LEVEL_EMPTY_MM        90u       /**< lectura con la tolva vacia (por defecto, hasta calibrar) */
#define CFG_LEVEL_MIN_VALID_MM    15u       /**< el HC-SR04 no mide por debajo de ~2 cm */
#define CFG_LEVEL_MAX_VALID_MM    400u      /**< mas lejos es un eco de otra cosa */
#define CFG_LEVEL_CAL_MIN_SPAN_MM 20u       /**< vacia - llena minimo para aceptar una calibracion */
#define CFG_LEVEL_MEDIAN_N        5u        /**< ventana de la mediana: 5 muestras (300 ms) */
#define CFG_LEVEL_LOW_PCT         20u       /**< por debajo: tolva baja */
#define CFG_LEVEL_HYST_PCT        10u       /**< sale de "baja" al llegar a 30 %; 7 mm con 20..90, mas que el salto de 4,3 mm del HC-SR04 */
#define CFG_LEVEL_STALE_MS        1500u     /**< sin muestra valida en este tiempo: sensor caido */
/** @} */

/** @name Interfaz */
/** @{ */
#define CFG_UI_REFRESH_MS         100u      /**< periodo de redibujo de la OLED */
#define CFG_UI_IDLE_TIMEOUT_MS    30000u    /**< sin teclas: vuelve al inicio sin guardar */
#define CFG_UI_MESSAGE_MS         1500u     /**< duracion de los avisos ("Guardado") */
#define CFG_SOUND_DEFAULT         1u        /**< sonido activo de fabrica: clic en cada tecla y aviso al servir */

/* Botones del shield: S1 = OK (largo = atras), S2 = bajar / -, S3 = subir / + */
#define CFG_KEY_OK_BUTTON         BSP_BTN_S1    /**< OK y, mantenido, atras */
#define CFG_KEY_DOWN_BUTTON       BSP_BTN_S2    /**< bajar / restar (repite) */
#define CFG_KEY_UP_BUTTON         BSP_BTN_S3    /**< subir / sumar (repite) */
/** @} */

/** @name Tareas periodicas */
/** @{ */
#define CFG_CLOCK_READ_MS         200u      /**< periodo de lectura del RTC */
#define CFG_SETTINGS_SAVE_DELAY_MS 2000u    /**< agrupa cambios antes de escribir la flash */
#define CFG_HEARTBEAT_MS          500u      /**< semiperiodo del latido en el LED D1 */
#define CFG_LOG_BAUD              115200u   /**< velocidad del registro por USART2 */
#define CFG_WATCHDOG_TIMEOUT_MS   1000u     /**< IWDG: una vuelta del superloop dura ~1 ms; 1 s sin vuelta es un cuelgue */
/** @} */

/** @} */

/* ---------------- Comprobaciones en compilacion ----------------
   Un parametro incoherente detiene la compilacion con un mensaje claro en
   vez de fallar en la placa. */
#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert((CFG_ROTOR_FORWARD_SIGN == 1) || (CFG_ROTOR_FORWARD_SIGN == -1), "CFG_ROTOR_FORWARD_SIGN debe ser 1 o -1");
_Static_assert(CFG_STEPS_PER_REV >= CFG_ROTOR_POCKETS, "cada bolsillo necesita al menos un micropaso");
_Static_assert(CFG_STEP_START_SPS <= CFG_STEP_MAX_SPS, "la velocidad inicial no puede superar la de crucero");
_Static_assert((CFG_JOG_MAX_STEPS >= 1u) && (CFG_JOG_MAX_STEPS <= 1000000u), "'mover' fuera de rango: el tiempo limite se calcula en uint32_t");
_Static_assert((CFG_PORTIONS_MIN >= 1u) && (CFG_PORTIONS_MIN <= CFG_PORTIONS_MAX), "rango de porciones vacio");
_Static_assert(CFG_PORTIONS_MAX <= CFG_PENDING_MAX, "una comida debe caber entera en la cola del dosificador");
_Static_assert(CFG_PENDING_MAX <= 255u, "la cola cuenta porciones en uint8_t");
_Static_assert((CFG_MEAL_COUNT >= 1u) && (CFG_MEAL_COUNT <= 8u), "la mascara de comidas disparadas es de 8 bits");
_Static_assert(CFG_LEVEL_FULL_MM >= CFG_LEVEL_MIN_VALID_MM, "la calibracion de fabrica (llena) queda fuera de rango");
_Static_assert(CFG_LEVEL_EMPTY_MM <= CFG_LEVEL_MAX_VALID_MM, "la calibracion de fabrica (vacia) queda fuera de rango");
_Static_assert(CFG_LEVEL_FULL_MM + CFG_LEVEL_CAL_MIN_SPAN_MM <= CFG_LEVEL_EMPTY_MM, "la calibracion de fabrica no seria valida");
_Static_assert((CFG_LEVEL_MEDIAN_N >= 1u) && (CFG_LEVEL_MEDIAN_N <= 15u), "ventana de mediana entre 1 y 15 muestras");
_Static_assert((CFG_LEVEL_LOW_PCT + CFG_LEVEL_HYST_PCT) < 100u, "la histeresis de tolva baja pasa del 100 %");
_Static_assert((CFG_WATCHDOG_TIMEOUT_MS >= 100u) && (CFG_WATCHDOG_TIMEOUT_MS <= 4096u), "IWDG: entre 100 ms y 4,096 s con prescaler 32");
#endif

#endif /* APP_CONFIG_H */
