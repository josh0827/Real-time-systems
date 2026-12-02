# ADR-C2: los pasos del motor los genera TIM2, no un hilo

**Estado:** aceptado (jitter de STEP medido con el analizador el 2026-12-02).
**Labs:** 2 (jitter) y 6 (interferencia de una ISR).

## Contexto

A 1600 pasos/s cada paso dura 625 µs. Si los diera un hilo, su jitter sería el
de la liberación del kernel: hasta 124 µs medidos en el display, el 20 % del
periodo de un paso. Un motor paso a paso con ese jitter suena áspero y, en la
rampa, puede perder pasos.

## Decisión

Mantener el diseño de Estructuras: TIM2 en PWM modo 2 saca el pulso por
hardware y su ISR (prioridad de IRQ más alta) solo cuenta el paso y carga el
periodo del siguiente en los registros con precarga. El jitter de STEP queda
en manos del temporizador, no del planificador.

## Evidencia

- ISR medida: peor 4,0 µs en 1067 pasos (contador DWT). Interferencia sobre
  cada hilo: 4,0 / 625 = 0,64 % de la CPU con el motor en crucero.
- El análisis la trata como la tarea de más prioridad (C = 4 µs, T = 625 µs).
- Analizador, 2026-12-02 (protocolo §3, `capturas/c1_tareas.vcd.gz` y
  `c3_carga.vcd.gz`): periodo de STEP en crucero 624,2 a 624,4 µs (los 625 µs
  nominales con el HSI16 del micro a −1097 ppm) y variación de **0,50 a
  0,67 µs pico a pico** en los tres casos: sin carga, `carga 90 12` y
  `carga 90 1`. Con la carga en prio 1 el display se hunde (periodos de hasta
  9,99 ms, miles de deadlines perdidos) y STEP no se entera. Se cumplió la
  predicción.
- ISR con carga: peor 4,00 µs en 19 200 pasos, igual que sin ella. (En la
  primera prueba tras resincronizar la APP salió 4,52 µs una vez: a vigilar.)

## Consecuencias

La ISR roba hasta 4 µs cada 625 µs a todos, también al paro. Una sección con
interrupciones bloqueadas más larga que un paso (por ejemplo un `irq_lock`
largo) retrasaría la carga del periodo siguiente: por eso las secciones con
`irq_lock` del driver son de pocas instrucciones.
