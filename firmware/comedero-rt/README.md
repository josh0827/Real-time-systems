# Comedero RT: el comedero de Estructuras, en tiempo real

Proyecto final de **Sistemas en Tiempo Real** (4101137) con la maqueta del
comedero de **Estructuras Computacionales**: misma NUCLEO-L476RG, mismo Multi
Function Shield, mismo A4988 con el NEMA 17, mismo HC-SR04 y misma OLED, con
las mismas conexiones. Samuel permitió reutilizarlo si se aplica lo de los
laboratorios; aquí solo cambia el firmware.

- La **capa APP** (dosificador, horarios, nivel, menú) es la de
  `comedero-firmware` v1.2.0 (resincronizada el 2026-12-03), copiada sin cambiar una línea:
  `sh tools/verificar_app.sh` lo comprueba con `diff`, y sus 32 pruebas pasan
  (`tests/run_tests.sh`).
- El **BSP y los drivers** pasan de la HAL a Zephyr (devicetree, pinctrl, GPIO,
  I2C, RTC, flash). Los temporizadores del motor y del ultrasonido siguen
  siendo TIM2 y TIM3, ahora por registros.
- Lo nuevo es `src/rt/`: hilos con prioridad, cerrojo de la APP, paro,
  watchdog, estadísticas y consola.

## Las tareas

| Prio | Tarea | T | D | C máx | R máx |
|---:|---|---:|---:|---:|---:|
| IRQ | pasos (TIM2) | 625 µs | 625 µs | 4,0 µs | |
| 1 | paro (S1 con el motor activo) | esporádica | 5 ms | 8 µs | 45 µs |
| 2 | display de 7 segmentos | 2 ms | 2 ms | 46 µs | 165 µs |
| 3 | botones | 5 ms | 5 ms | 23 µs | 230 µs |
| 4 | dosificador | 10 ms | 10 ms | 68 µs | 318 µs |
| 5 | interfaz (menú, LED, zumbador) | 20 ms | 20 ms | 2711 µs¹ | 3126 µs¹ |
| 6 | nivel de la tolva | 60 ms | 60 ms | 51 µs | 172 µs |
| 7 | supervisor del watchdog | 100 ms | 100 ms | 14 µs | 448 µs |
| 8 | OLED | 50 ms | 100 ms | 461 µs | 11,9 ms |
| 9 | reloj y horarios | 200 ms | 200 ms | 35 µs | 565 µs |
| 10 | ajustes en flash | 100 ms | 1 s | 21 389 µs¹ | 23 451 µs¹ |

¹ Medido el 2026-12-02: ajustes con escritura en flash (borrar y programar la
página); interfaz, el peor de ventanas de hasta 301 s.

C y R medidos por el firmware en la placa el 2026-11-25, sin carga y sin 12 V
en el motor. Los peores casos de todo lo medido, con su RTA, están en el RET
final (`ret-final.md` del repo, secciones 1 y 4). Requisitos completos en
[requisitos/tabla-tareas.md](requisitos/tabla-tareas.md); análisis en
[analysis/rta.py](analysis/rta.py).

## Lo que se ve en la maqueta

| Qué | Significa |
|---|---|
| LED D1 parpadea cada 500 ms | la interfaz está viva (si se ahoga, se para) |
| LED D2 encendido fijo | alguna tarea perdió un deadline (`borrar` lo apaga) |
| LED D3 | el dosificador está trabajando |
| LED D4 | tolva baja (parpadea: sensor sin lectura) |
| Display estable | su tarea de 2 ms cumple; si se atrasa, parpadea |
| Zumbador al perder un deadline | aviso sonoro (si el sonido está activo) |
| Motor suave o áspero | los pasos llegan a tiempo o no |
| S1 con el motor en marcha | el motor se queda sin corriente al instante |

## Compilar y grabar

Desde Windows, con la placa conectada por USB:

```powershell
powershell -ExecutionPolicy Bypass -File tools\grabar.ps1
```

Compila en WSL (`Ubuntu-24.04`, `~/zephyrproject`) y graba con el
`STM32_Programmer_CLI` de la extensión STM32. A mano, en WSL:

```bash
west build -b nucleo_l476rg -d ~/zephyrproject/build-comedero-rt /mnt/c/Users/gatom/OneDrive/Desktop/comedero-rt
```

**Para volver al firmware de Estructuras** (para su defensa): en
`comedero-firmware`, `pio run -t upload`. Los horarios guardados se conservan:
los dos firmwares usan la misma página de flash con el mismo formato.

## Consola

COM virtual del ST-LINK a 115200 8N1 (YAT o `pio device monitor`). Escribe `ayuda`.

| Comando | Para qué |
|---|---|
| `estado` | hora, dosificador, tolva, paro, cerrojo |
| `tareas` | C, R, latencia, bloqueo, fallos y CPU de cada tarea |
| `borrar` | estadísticas a cero y LED D2 apagado |
| `pilas` | uso de pila de cada hilo |
| `servir <n>` | pide n porciones |
| `paro` | dispara el paro sin el botón |
| `carga <pct> [prio]` | carga sintética (pct % de CPU cada 10 ms) |
| `cerrojo mutex\|sem` | cerrojo de la APP con o sin herencia de prioridad |
| `retener <ms>` | el reloj retiene el cerrojo ms (máx 100) |
| `colgar` | cuelga la interfaz: el watchdog reinicia la placa |
| `reiniciar` | reinicio por software |

## Qué laboratorio se aplica dónde

| Lab | En el comedero RT | Evidencia |
|---|---|---|
| 1. Bring-up | Zephyr en la misma placa | arranque por la consola |
| 2. Superloop y medición | el firmware de Estructuras como línea base; cadena de medida con pines | `medicion/protocolo.md` §5, ADR-C1 |
| 3. Port | HAL a Zephyr con overlay: cero líneas de la APP | `tools/verificar_app.sh`, `boards/nucleo_l476rg.overlay` |
| 4. Kernel | hilos con prioridad y periodos absolutos | `src/rt/rt_tasks.c`, ADR-C1 |
| 5. Tracing | un pin por tarea para el analizador (el lab pasó a demo) | `medicion/protocolo.md` |
| 6. Planificabilidad | RM/DM, RTA con bloqueo, inversión mutex contra sem | `analysis/rta.py`, ADR-C3 |
| 7. RET | requisitos EARS, tabla de tareas, ADRs | `requisitos/`, `adr/` |
| Proyecto | estado seguro, paro, watchdog que muerde | ADR-C4 |

## Carpetas

```
boards/      overlay de la NUCLEO-L476RG (pines del comedero + instrumentación)
dts/         binding de los pines de TIM2 y TIM3
src/app/     capa APP de comedero-firmware, sin cambios
src/drv/     drivers sobre Zephyr (mismas cabeceras, algunas ampliadas)
src/bsp/     BSP sobre Zephyr
src/rt/      hilos, cerrojo, paro, watchdog, estadísticas, consola
tests/       las 32 pruebas originales de la APP (en el PC)
tools/       grabar.ps1, verificar_app.sh
requisitos/  requisitos EARS y tabla de tareas
medicion/    canales del analizador, medidas y capturas pendientes
adr/         ADR-C1 a C4
analysis/    taskset.csv y rta.py
```

Lo que falta está en [PENDIENTES.md](PENDIENTES.md).
