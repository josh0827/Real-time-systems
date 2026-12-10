# ADR-C3: un cerrojo con herencia de prioridad para la capa APP

**Estado:** aceptado (medido con el firmware y con el analizador).
**Lab:** 6 (inversión de prioridad, PIP).

## Contexto

La APP no se protege sola: la interfaz pide comida (`APP_Feeder_Request`)
mientras el dosificador la sirve (`APP_Feeder_Update`), y las dos tocan la cola
de porciones. Con hilos hace falta un cerrojo alrededor de cada `Update`.

## Decisión

Un solo cerrojo (`app_lock`) con `k_mutex`, que hereda prioridad. Lo que no
necesita el cerrojo no lo toma: el paro actúa sobre el hardware sin él, el
display y los botones usan spinlocks de unos bytes, la OLED solo lo toma para
copiar el framebuffer (y envía por I2C sin él) y la flash se borra sin él.

## Evidencia

Experimento en vivo: el reloj (prioridad 9) retiene el cerrojo con 6 ms de
CPU y una carga del 70 % corre en la prioridad 7, entre él y el dosificador (4).

| Cerrojo | Fallos del dosificador | R máx | B máx |
|---|---:|---:|---:|
| `sem` (sin herencia) | 43 de 930 | 19 134 µs | 18 934 µs |
| `mutex` (con herencia) | 0 de 839 | 4 347 µs | 4 150 µs |

El RTA predice R = 6 533 µs con mutex y "sin cota" con sem.

Repetido el 2026-12-02 con el analizador (protocolo §4,
`capturas/c4_inversion.vcd.gz`), alternando sem y mutex cada 5 s:

| Cerrojo | Trabajos de más de 10 ms (analizador) | R máx analizador | R máx firmware | Sección más larga (D6) |
|---|---:|---:|---:|---:|
| `sem` | 45 de 847 (firmware: 169 fallos) | 28 809 µs | 29 048 µs | 28 923 µs |
| `mutex` | 0 de 776 (firmware: 0) | 6 361 µs | 6 605 µs | 6 524 µs |

Con sem salió peor que el 25-nov (29 ms frente a 19 ms): sin herencia el
bloqueo no tiene cota y depende de la fase de la carga. Con mutex, el firmware
midió hasta 6 605 µs, **por encima** de los 6 533 predichos. Con los peores
casos observados ese día en `analysis/taskset.csv` el RTA da 6 606 µs: acota,
pero sin margen.

**Corrección (2026-12-09).** Aquí se atribuía la diferencia a que la ISR del
HC-SR04 "había crecido de 39 a 112 µs". No es así:

- La ISR no se hizo más lenta: `drv_ultrasonic.c` es el mismo en las dos
  medidas. Subió el **peor caso observado**. El DWT mide de la entrada a la
  salida, e incluye las interrupciones de prioridad 0 (SysTick, TIM2, I2C1,
  USART2, EXTI) que cortan a TIM3, que va en prioridad 1. Sin cortes dura unos
  16 µs; el peor fue de unos 39 µs en ventanas de 20 a 50 s y de 104 a 112 µs
  en ventanas de 99 a 301 s.
- Tampoco explica que el RTA se quedara corto: las 10 ventanas con mutex de
  `capturas/c4_consola.log` dieron entre 6 548 y 6 605 µs, todas por encima de
  6 533, y en 8 de ellas la ISR no pasó de 18 µs. Lo más probable es que falte
  modelar el coste del tick del kernel al despertar varios hilos (sin medir por
  separado). Que 6 606 y 6 605 casi coincidan es en parte casualidad.

Un detalle del experimento: la primera versión retenía el cerrojo con
`k_busy_wait`, que mide tiempo de pared. Así la sección no se alarga cuando la
expropian, y mutex y sem dieron lo mismo (7,1 ms de espera en los dos). La
sección tiene que gastar CPU de verdad (`cpu_burn_us`) para que se vea la
inversión.

## Consecuencias

- En uso normal, el B del dosificador es la sección de la interfaz: 1 573 µs
  el 25-nov y hasta 2 822 µs el 2026-12-02 (el redibujado). Cumple de sobra (R
  predicho 3,3 ms con D = 10 ms), pero es lo primero que mejorar: dibujar
  fuera del cerrojo en un búfer propio.
- El paro no depende del cerrojo: su R no tiene término B.
