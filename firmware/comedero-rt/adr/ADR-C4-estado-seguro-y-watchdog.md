# ADR-C4: estado seguro, paro y watchdog

**Estado:** aceptado (paro con el botón medido con el analizador el 2026-12-02).
**Escenario:** "si falla, el sistema va solo al estado seguro".

## Estado seguro

**Motor sin corriente** (EN del A4988 en alto): el rotor no gira y no cae
comida. Es lo que deja el driver al arrancar, al terminar una tanda, tras un
paro y tras un reinicio.

## Paro (REQ-COM-01, 02)

- S1 dispara una interrupción; el hilo de más prioridad (`paro`) pone EN en
  alto, para TIM2 y **enclava** el driver: mientras está enclavado, mover o dar
  corriente se rechaza. No toma el cerrojo de la APP.
- Solo cuenta como paro si el motor tenía corriente. Con el motor parado, S1
  sigue siendo el OK del menú.
- El dosificador cancela la tanda (con el cerrojo, hasta 10 ms después) y
  desenclava cuando S1 lleva 100 ms suelto. La pulsación del paro se suprime
  en el driver de botones para que al soltarla no sea un OK que vuelva a pedir
  comida.
- Medido: R = 39 a 45 µs disparado por consola. Con el botón y el motor con
  corriente (17 dando pasos, 2 en la pausa entre porciones), de la caída de S1 a EN en alto: **36,5 a 44,0 µs, media 38,1 µs**
  (19 paros, analizador, protocolo §2), contra D = 5 ms. El firmware da lo
  mismo más ~9 µs (46-47 µs), con dos casos lentos sin explicar (69 y 92 µs).
  Al soltar S1 el menú no hizo OK en ningún paro.
- Los rebotes al **soltar** S1 entran a veces como otra pulsación (con el
  motor ya parado, así que no hacen nada). Mejora posible: ignorar el evento
  si S1 ya no está pulsado cuando corre el hilo.

## Watchdog (REQ-COM-04)

- IWDG a 1000 ms. Lo alimenta el supervisor (cada 100 ms) solo si cada hilo
  vigilado terminó un trabajo dentro de su ventana (500 ms a 2 s). Vigila que
  estén **vivos**; los deadlines los vigila otra cosa (LED D2 y `tareas`).
- Medido: `colgar` deja la interfaz girando, el supervisor se queda sin CPU, la
  placa se reinicia y el arranque lo dice. El RTC sigue en hora
  (`medicion/capturas/c6_watchdog_consola.log`). El tiempo hasta el reinicio está
  sin medir (protocolo §6).
- Sin probar: la otra vía, en la que se cuelga un hilo de menos prioridad y es el
  supervisor quien deja de alimentar el IWDG. `colgar` solo cuelga la interfaz,
  que deja al supervisor sin CPU.
- Y al revés: 12 ciclos de 2,5 s con una carga del 90 % en prio 1 (protocolo
  §3) hicieron perder miles de deadlines y el watchdog **no** mordió, porque
  todos los hilos siguieron terminando trabajos. Es lo buscado: vigila que
  estén vivos, no que lleguen a tiempo.

## Riesgo que queda

Durante el reinicio, PC8 queda flotando unos milisegundos, y con EN sin nada
que lo suba, los módulos A4988 habituales quedan habilitados (falta comprobarlo
en el nuestro midiendo EN durante un reset): las bobinas pueden recibir
corriente sin pasos (el motor se queda quieto, sujeto). Si se quiere el estado seguro también en ese
intervalo: una resistencia de 10 kΩ de EN a 3,3 V. Es el único cambio de
hardware que propone el proyecto, y es opcional.
