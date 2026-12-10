# ADR-C1: del superloop al kernel de Zephyr

**Estado:** aceptado (línea base del superloop medida con el analizador el 2026-12-02).
**Labs:** 2, 3 y 4.

## Contexto

El firmware de Estructuras es un superloop no bloqueante: cada vuelta llama a
todas las `Update` (drivers y APP) y ninguna espera. Funciona, pero todas las
tareas comparten un único "periodo": lo que dure la vuelta más larga. Si la
interfaz redibuja la pantalla, el display de 7 segmentos y los botones esperan
a que termine. Y el paro solo existe como "S1 largo" (800 ms) que además deja
terminar el bolsillo en curso.

## Decisión

Portar a Zephyr con la misma capa APP (sin cambiar una línea: lo comprueba
`tools/verificar_app.sh`) y repartir las `Update` en hilos con prioridad fija
por deadline (tabla en `requisitos/tabla-tareas.md`). El port tocó solo BSP y
drivers, más el núcleo `src/rt/`. Los periodos se cumplen con sueño hasta
instantes absolutos.

## Evidencia

Medido con el analizador el 2026-12-02 (`medicion/protocolo.md` §1, §2 y §5;
capturas en `medicion/capturas/`), los dos firmwares en la misma placa.

| | Superloop | Kernel |
|---|---|---|
| Vuelta más larga / peor espera del display | vueltas de 1,75 a 2,72 ms cada ~100 ms (redibujo de la OLED); típica 22,4 µs | el display no espera: R máx 165 a 199 µs |
| Periodo del display (latch PB5, nominal 2 ms) | 1 103 a 3 721 µs | 1 920 a 2 074 µs |
| Reacción a S1 con el motor en marcha | 837 a 1 251 ms (media 1 024, 14 pulsaciones largas); una pulsación corta no para | 36,5 a 44,0 µs (19 paros con el botón) |
| CPU libre | ninguna: da vueltas sin parar (44 700 por segundo) | 90 a 91 % |

El trabajo de la interfaz es el mismo en los dos (en el kernel llega a 2,7 ms
de CPU), pero en el superloop retrasa al display y en el kernel no: la
prioridad lo aísla. El paro pasa de "S1 largo y termina el bolsillo" a una
interrupción: unas 28 000 veces más rápido, y el superloop no puede cumplir el
REQ-COM-01 (D = 5 ms) por diseño.

## Consecuencias

- Hace falta un cerrojo para la APP (ADR-C3): en el superloop era secuencial.
- La OLED y la flash pasan a esperar dentro de su hilo; el kernel reparte la
  CPU mientras tanto.
- Nuevo riesgo: la latencia de despertar del kernel (hasta 124-135 µs según
  el firmware) entra en el R de todas las tareas periódicas. El analizador
  mostró que no es un tick: el display arranca a 3,9 µs de su rejilla (máx
  25) salvo cuando se libera en el mismo tick que el grupo de 10 ms (media 39,
  máx 86 µs). La RTA no modela ese coste; desfasar las tareas lentas unos
  ticks lo quitaría (protocolo §1).
