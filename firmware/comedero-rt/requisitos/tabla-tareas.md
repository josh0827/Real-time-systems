# Requisitos y conjunto de tareas: comedero RT

Proyecto final de Sistemas en Tiempo Real sobre la maqueta del comedero de
Estructuras Computacionales (NUCLEO-L476RG + Multi Function Shield + A4988 +
HC-SR04 + OLED). Mismo hardware y mismas conexiones; cambia solo el firmware.

Los C y R de la tabla los midió el propio firmware en la placa el 2026-11-25
(comando `tareas`, ventana de 28,5 s, 3 porciones servidas y un paro, sin
carga). Hay que confirmarlos con el analizador: ver
[../medicion/protocolo.md](../medicion/protocolo.md). Lo que dice `____` no se
ha medido y no se rellena a ojo.

## Requisitos (EARS)

| ID | Requisito | Tipo |
|---|---|---|
| REQ-COM-01 | **Mientras** el motor tenga corriente, **cuando** se pulse S1, el sistema quitará la corriente del motor (EN del A4988 en alto) en menos de **5 ms**. | duro |
| REQ-COM-02 | **Cuando** haya un paro, el sistema cancelará la tanda en curso y no volverá a mover el motor hasta que S1 lleve 100 ms suelto; la pulsación del paro no contará como OK en el menú. | duro (seguridad) |
| REQ-COM-03 | **Mientras** el motor se mueva, el sistema sacará cada pulso de STEP en su periodo (625 µs a 1600 pasos/s), con la rampa calculada antes del siguiente paso. | duro |
| REQ-COM-04 | **Si** un hilo vigilado no termina un trabajo en su ventana (500 ms a 2 s), el sistema dejará de alimentar el IWDG y la placa se reiniciará en menos de **1,5 s**, con el motor sin corriente. | duro (seguridad) |
| REQ-COM-05 | El sistema refrescará un dígito del display cada **2 ms** (125 Hz por dígito, sin parpadeo visible). | firme |
| REQ-COM-06 | El sistema muestreará los botones cada **5 ms** con antirrebote de 20 ms. | firme |
| REQ-COM-07 | El sistema avanzará la FSM del dosificador cada **10 ms**. | duro |
| REQ-COM-08 | **Cuando** el HC-SR04 entregue una muestra (cada 60 ms), el sistema la filtrará antes de la siguiente. | firme |
| REQ-COM-09 | El sistema atenderá la interfaz (menú, LED, zumbador) cada **20 ms**. | blando |
| REQ-COM-10 | El sistema enviará a la OLED las páginas que cambiaron en menos de **100 ms**. | blando |
| REQ-COM-11 | **Cuando** llegue el minuto de una comida programada, el sistema la pedirá una sola vez (lectura del RTC cada 200 ms). | blando |
| REQ-COM-12 | **Cuando** se cambie un ajuste, el sistema lo guardará en flash en menos de **1 s** tras 2 s sin cambios, sin retrasar ninguna tarea dura. | blando |

## Conjunto de tareas

Prioridad por deadline (deadline monotonic); el paro va arriba de todo por
criticidad y porque su C es de microsegundos. En Zephyr, número menor = más
prioridad.

| Tarea | Prio | T | D | C máx medido | R máx medido | Cerrojo | Requisito | Dónde |
|---|---:|---:|---:|---:|---:|---|---|---|
| ISR pasos (TIM2) | IRQ 0 | 625 µs | 625 µs | 4,0 µs | ____ | no | REQ-COM-03 | `drv_stepper.c` |
| ISR HC-SR04 (TIM3) | IRQ 1 | 60 ms | - | 112 µs (peor observado, con las ISR que la cortan, 2026-12-02; 38,5 el 25-nov; sin cortes, unos 16) | ____ | no | REQ-COM-08 | `drv_ultrasonic.c` |
| paro | 1 | ≥ 30 ms (esporádica) | 5 ms | 8 µs | 45 µs (por consola) | no | REQ-COM-01, 02 | `rt_tasks.c` |
| display | 2 | 2 ms | 2 ms | 46 µs | 165 µs | no (spinlock) | REQ-COM-05 | `drv_display7.c` |
| botones | 3 | 5 ms | 5 ms | 23 µs | 230 µs | no (spinlock) | REQ-COM-06 | `drv_buttons.c` |
| dosificador | 4 | 10 ms | 10 ms | 68 µs | 318 µs | sí | REQ-COM-07, 02 | `app_feeder.c` |
| interfaz | 5 | 20 ms | 20 ms | 2711 µs (2026-12-02; 1590 el 25-nov) | 3126 µs | sí | REQ-COM-09 | `app_ui.c`, `app_status.c` |
| nivel | 6 | 60 ms (evento) | 60 ms | 51 µs | 172 µs | sí | REQ-COM-08 | `app_level.c` |
| supervisor | 7 | 100 ms | 100 ms | 14 µs | 448 µs | no | REQ-COM-04 | `rt_tasks.c` |
| oled | 8 | 50 ms | 100 ms | 461 µs (+ ~24 ms dormida en el I2C) | 11 929 µs | sí (solo la copia) | REQ-COM-10 | `drv_oled.c` |
| reloj | 9 | 200 ms | 200 ms | 35 µs | 565 µs | sí | REQ-COM-11 | `app_clock.c`, `app_schedule.c` |
| ajustes | 10 | 100 ms | 1 s | 21 389 µs (con escritura en flash, 2026-12-02); 60 µs sin escritura | 23 451 µs (con escritura); 633 µs (sin escritura) | sí (sin el borrado) | REQ-COM-12 | `app_settings.c`, `drv_store.c` |
| consola | 11 | por evento | - | - | - | al pedir comida | - | `rt_console.c` |
| registro | 14 | - | - | - | - | no | - | `drv_log.c` |

Utilización con los C medidos: **U = 0,132**. La CPU estuvo libre el 91,2 % del
tiempo en la medida (el resto incluye el kernel y las ISR).

Secciones críticas más largas con el cerrojo de la APP (término B):
interfaz 1573 µs, oled 177 µs, nivel 126 µs, dosificador 51 µs, reloj 20 µs.
Con mutex, el dosificador puede esperar como mucho la de la interfaz.

Latencia de liberación (el hilo despierta después de su instante): hasta
124 µs en el display, que solo tiene por encima al paro y a las ISR. Es del
orden de un tick (100 µs): está anotado como pendiente de confirmar con el
analizador.

## Análisis

`python3 analysis/rta.py` (ver [../analysis/rta.py](../analysis/rta.py)) con
estos C: todas cumplen. La predicción queda por encima de lo medido en todas
las tareas (del lado seguro), en parte porque el C medido ya incluye las ISR
que la interrumpieron y la ISR de pasos se cuenta dos veces.
