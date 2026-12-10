# Protocolo de medida: comedero RT

Dos fuentes de evidencia, y las dos van al RET:

1. **El propio firmware** (comando `tareas`): C, R, latencia, bloqueo y CPU de
   cada tarea, medidos con el contador de ciclos (80 MHz). Ya hay una primera
   tanda medida en la placa (abajo).
2. **El analizador lógico**: es la prueba ("show me the trace"). Cada hilo sube
   su pin al empezar el trabajo y lo baja al terminar.

## Canales del analizador

GND del analizador a CN10-20. PulseView a 4 MHz o más.

| Canal | Señal | Pin | Morfo | Qué se lee |
|---|---|---|---|---|
| D0 | S1 (cae al pulsar) | PA1 | CN7-30 | inicio del paro |
| D1 | EN del A4988 (sube = sin corriente) | PC8 | CN10-2 | fin del paro: D1 menos D0 = R del paro |
| D2 | STEP | PB10 | CN10-25 | periodo y jitter de los pasos |
| D3 | instr_disp | PB2 | CN10-22 | C y periodo del display |
| D4 | instr_dosif | PB15 | CN10-26 | C del dosificador |
| D5 | instr_ui | PB14 | CN10-28 | C de la interfaz |
| D6 | instr_cerrojo | PB13 | CN10-30 | sección crítica (B) |
| D7 | instr_carga | PC4 | CN10-34 | la carga sintética |

Otros pines disponibles: instr_paro (PB12, CN10-16), instr_pasos (PB11, CN10-18),
instr_botones (PB1, CN10-24) y el latch del display (PB5, CN10-29).

**Avisos del 2026-12-02, al montar el analizador:**

- **Un corto al cablear reinicia la placa en bucle** (107 arranques en 5 min,
  el RTC a 00:00 "sin ajustar": se cae VDD, no es el watchdog ni el NRST).
  Se ve en la consola como decenas de `*** Booting Zephyr` cortados. Revisar
  que ninguna pinza toque dos pines y que GND no esté en +3V3 (CN7-16) ni
  AVDD (CN10-7). Capturas de ese rato: `capturas/x_invalida_*`.
- **Comprobar el cableado con una captura de 1 s antes de medir**
  (`capturas/c0_prueba_cableado.vcd.gz`): D2 había quedado en CN10-23 (PA8, el
  reloj del 74HC595 del display: 16 pulsos dentro de cada pulso de D3) en vez
  de CN10-25. Con las entradas al aire, PulseView lee todo en 1.
- **El reloj del MCU es HSI16 (RC)**: PLL de HSI × 20 / 4 = 80 MHz en el DTS
  de la placa. Contra el cristal del analizador va un 0,11 % rápido
  (−1097 ppm: el display sale a 1997,8 µs y STEP a 624,3 µs) y deriva unos
  ±150 ppm de un segundo a otro. Hay que comparar periodos con el periodo real
  medido, no con el nominal. Está dentro de la tolerancia del HSI16 (±1 %).
  Si hiciera falta exactitud, se puede usar el HSE con la MCO del ST-LINK.
- Análisis: `python medicion/analiza_vcd.py <vcd>` (ancho y periodo por canal;
  `--paro` para D0 → D1) y `python medicion/jitter_vcd.py <vcd>`.

## Medidas del firmware, 2026-11-25

Placa del comedero, sin 12 V (el motor no gira, pero STEP y EN se generan igual).
Consola a 115200 por COM9. Los números salen de copiar la salida de `tareas`.

**Sin carga** (28,5 s, 3 porciones, un paro por consola): 0 fallos en todas
las tareas; CPU libre 91,2 %; ISR de pasos ≤ 4,0 µs (1067 pasos); paro R = 45 µs.
Tabla completa en [../requisitos/tabla-tareas.md](../requisitos/tabla-tareas.md).

**Inversión de prioridad** (`retener 6` + `carga 70 7`, ~8 s cada uno):

| Cerrojo | Trabajos del dosificador | Fallos | R máx | B máx (espera) | Sección del reloj |
|---|---:|---:|---:|---:|---:|
| `sem` (sin herencia) | 930 | 43 | 19 134 µs | 18 934 µs | 21 276 µs |
| `mutex` (con herencia) | 839 | 0 | 4 347 µs | 4 150 µs | 6 419 µs |

RTA del mismo caso (`python3 analysis/rta.py --retener 6 --carga 70 7`): con
mutex predice R = 6 533 µs (medido 4 347, por debajo); con sem el bloqueo no
tiene cota (medido: 43 fallos).

**Sobrecarga a la vista** (`carga 50 2`, la carga en la prioridad del display,
3,3 s): display 666 fallos de 1332, R máx 5 191 µs; botones 333 de 666. En la
maqueta el display parpadea y el LED D2 queda encendido.

**Watchdog** (`colgar`): la placa se reinició sola y el arranque dijo
"Reinicio por el watchdog". El RTC siguió en hora. Registro:
`capturas/c6_watchdog_consola.log` (sin marcas de tiempo; el tiempo hasta el
reinicio se mide en §6).

## Capturas pendientes con el analizador

Antes de cada captura: `borrar`, Run en PulseView **antes** de mandar el
comando, disparo en el flanco indicado.

### 1. C de cada tarea (lab 2 y 4)

Sin carga, 10 s, disparo libre. Ancho máximo de cada pin = C (si no hubo
expropiación en ese pulso).

| Tarea | C máx firmware | C máx analizador |
|---|---:|---:|
| display (D3) | 46 µs (51 el 2026-12-02) | 41,0 µs (medio 30,1) |
| dosificador (D4) | 68 µs (66) | 61,5 µs (medio 21,6) |
| interfaz (D5) | 1590 µs (1678) | 1662 µs (medio 353) |
| ISR pasos (instr_pasos), con `servir 1` | 4,0 µs | ____ (instr_pasos no cableado) |

**Analizador, 2026-12-02** (`capturas/c1_tareas.vcd.gz`, 12 MHz, 16,7 s, sin
carga, `servir 1` cada 4 s, sin 12 V; consola en `capturas/c1_consola.log`:
0 fallos y 0 reinicios en 301 s): el analizador da siempre un poco menos que
el firmware, que suma su propio coste de medir (`job_start`/`job_end`). El
cerrojo (D6) llega a 1651 µs: es la sección de la interfaz. El pulso de STEP
dura 4,0 µs (es su ancho, no la ISR: para la ISR hace falta instr_pasos en
CN10-18).

**Jitter de liberación del display** (`jitter_vcd.py`): el inicio de cada
trabajo se retrasa sobre su rejilla **solo cuando coincide con el grupo de
10 ms** (dosificador, botones, carga y, cada 20 ms, la interfaz):

| Inicio del display | Trabajos | Retraso medio | Retraso máx |
|---|---:|---:|---:|
| solo | 6674 | 3,9 µs | 24,9 µs |
| en el mismo tick que el grupo de 10 ms | 1668 | 39,0 µs | 85,7 µs |

Responde al pendiente de la latencia de 124 µs: **no es un tick de 100 µs**.
Los retrasos salen en escalones de ~33 y ~70 µs que crecen con el número de
hilos despertados en el mismo tick. Hipótesis: la ISR del tick despierta a
todos antes de ceder la CPU al display. El remedio clásico (lab 6) es desfasar
unos ticks a las tareas de menor prioridad.

### 2. Paro con el botón de verdad (REQ-COM-01)

`servir 5` y, mientras el motor se mueve, pulsar S1. Disparo: flanco de bajada
de D0. R = D1 sube menos D0 baja. 20 veces.

| | Firmware | Analizador |
|---|---:|---:|
| R peor de 20 | 49 µs (de 18) | **44,0 µs (de 19)** |
| R medio | 45,2 µs | **38,1 µs** |

**Resultado con el analizador, 2026-12-02**: 19 paros con S1 físico y el motor
con corriente (17 dando pasos y 2 en la pausa entre porciones), R de **36,5 a 44,0 µs, media 38,1 µs**, contra D = 5 ms (113 veces
de margen). Capturas válidas `c2_paro.vcd.gz` (2 paros), `c2_paro_b.vcd.gz` (6) y
`c2_paro_c.vcd.gz` (11, 2 MHz). El firmware da lo mismo más ~9 µs (46 a 47 µs
típicos), porque su R termina después de `job_end` y el pin EN sube antes.
En total hoy el firmware registró 59 paros: típicos 46-47 µs y dos lentos,
**69 y 92 µs**. El de 69 µs cayó justo cuando D1 había perdido contacto, así
que el analizador no lo vio; el de 92 µs fue en un intento cortado sin
captura. Hipótesis, a confirmar: coinciden con el tick en que despiertan las
tareas de 10 ms (el mismo efecto que retrasa al display hasta 86 µs, §1).

Lecciones de método: pedir `servir 20` (unos 16 s de motor) y pulsar S1 2-3 s
después de que se encienda D3; sujetar la placa al pulsar (dos veces se cortó
el USB de la Nucleo al apretar el botón); revisar que PulseView diga 2 MHz
antes de cada Run (una captura salió a 20 kHz: `x_invalida_20khz_*`); el
cable de D1 en CN10-2 se suelta con facilidad.

**Firmware, 2026-12-02** (S1 físico, sin 12 V, 20 rondas de `servir 5` por
script; en 2 la tanda terminó sin pulsar, quedan 18 paros): R de 34 a 49 µs,
media 45,2 µs, contra D = 5 ms. La R del log va del flanco de S1 a después de
`job_end`, así que acota por arriba a la de `tareas` (Rmax 42 µs, Cmax 12 µs).
0 fallos en todas las tareas en 128 s. Al soltar S1 el menú **no** hizo OK
en ninguno de los 18 (visto en la maqueta): `DRV_Buttons_Suppress` funciona.

Hallazgo a confirmar con el analizador: `tareas` contó 18 paros con motor y
**22 "S1 sin motor"**. La interrupción es solo `EDGE_TO_ACTIVE` y el hilo
ignora S1 30 ms tras actuar, así que si S1 se mantiene más de 30 ms, los
rebotes al **soltar** entran como pulsaciones nuevas con el motor ya parado.
Son inofensivos (con el motor parado el paro no hace nada), pero en D0 debería
verse el tren de rebotes al soltar.

**Analizador, 1.ª captura, 2026-12-02** (`capturas/c2_paro.vcd.gz`, 2 MHz,
100 s): solo 2 paros válidos, **R = 37,0 y 37,5 µs** de D0 a D1 (el firmware
dijo 47 µs en los dos, porque su R incluye `job_end`). Dos fallos de método:
(1) en 11 de 13 pulsaciones S1 cayó 285 a 390 ms **antes** del primer paso: el
LED D3 se enciende al recibir la orden y el motor arranca unos 0,35 s después.
Una tanda de 5 porciones son 5 ráfagas de 533 pasos (0,49 s) con pausas de
0,32 s, unos 3,7 s en total, así que hay que pulsar ~1 s después de que se
encienda D3. (2) El cable de D1 perdió contacto entre los segundos 17 y 64
(hubo pasos con "EN" en 1, que es lo que lee una entrada al aire).

Rebotes de S1 (confirma la hipótesis de arriba): al **pulsar** hay rebotes de
<0,1 ms que el hilo ya filtra (duerme 30 ms). Al **soltar**, en 3 de 13
pulsaciones (190 a 250 ms después de pulsar), un rebote da un flanco de bajada
nuevo que entra como otra pulsación ("S1 sin motor"). Es inofensivo, pero
evitable: tras tomar el semáforo, si S1 ya no está pulsado, ignorar el evento.

### 3. Jitter de los pasos (REQ-COM-03)

`servir 1`. Medir en D2 el periodo de STEP en crucero (debe ser 625 µs) y su
variación, primero sin carga y luego con `carga 90 12` y con `carga 90 1`. Como
los pasos los genera TIM2, no debería cambiar: es el argumento del ADR-C2.

| Caso | Periodo en crucero | Variación máxima |
|---|---:|---:|
| sin carga | 624,26 µs (= 625 µs con el HSI a −1097 ppm) | 623,75 a 624,75 µs (1,0 µs p-p, 1171 pasos) |
| carga 90 % prio 12 | 624,32 µs | 0,58 µs p-p (2 ráfagas, 468 pasos) |
| carga 90 % prio 1 | 624,22 µs | 0,67 µs p-p (2 ráfagas, 468 pasos) |

**Analizador, 2026-12-02** (`capturas/c3_carga.vcd.gz`, 12 MHz, 16,7 s; la fila
"sin carga" es de `c1_tareas.vcd.gz`, 1171 pasos y 1,0 µs p-p en conjunto; en esta captura, por ráfaga y sin carga,
0,58 µs p-p). Un ciclo de 8 s repetido por consola
(`carga 90 12` + `servir 1`, `carga 90 1` + `servir 1`, `carga 0` + `servir 1`;
log en `capturas/c3_consola.log`). **El periodo de STEP en crucero no cambia
con la carga**: variación de 0,50 a 0,67 µs pico a pico en los tres casos,
del orden de la resolución del analizador (83 ns) más el HSI. Con la carga en
prio 1 el display sí se hunde (98 trabajos en 0,49 s en vez de 245, periodos de
hasta 9,99 ms, display, botones e interfaz pierden deadlines), pero los pasos
siguen en 624 µs: los genera TIM2 en su ISR, que ningún hilo puede expropiar.
Es la prueba del ADR-C2. 0 reinicios: el watchdog aguantó los 2,5 s de
sobrecarga en cada ciclo. Firmware en los 99 s (12 ciclos, ~30 s con la carga
en prio 1): display 12 089 fallos de 40 459, botones 3 030, dosificador 464,
interfaz 301, el resto 0; **ISR de pasos ≤ 4,00 µs en 19 200 pasos**, igual
que sin carga.

### 4. Inversión de prioridad (lab 6, ADR-C3)

`retener 6`, `carga 70 7`, y una captura con `cerrojo sem` y otra con
`cerrojo mutex`. Disparo: flanco de subida de D6 (cerrojo). En la de sem se ve
D7 (carga) cortando el pulso de D6 mientras D4 espera; en la de mutex no.

| | sem | mutex |
|---|---:|---:|
| R máx del dosificador (D4) | 28 809 µs (firmware 29 048) | 6 361 µs (firmware 6 605) |
| ancho máximo de D6 | 28 923 µs | 6 524 µs |
| trabajos del dosificador > 10 ms | 45 de 847 (firmware: 169 fallos en 4 ventanas) | 0 de 776 (firmware: 0) |
| periodo máx de D4 | 28 836 µs (se saltan liberaciones) | 10 042 µs |

**Analizador, 2026-12-02** (`capturas/c4_inversion.vcd.gz`, 12 MHz, 16,7 s, dos
ciclos completos). Por consola, `retener 6` y `carga 70 7` fijos y un ciclo de
10 s: 5 s con `cerrojo sem` y 5 s con `cerrojo mutex`, con `borrar` al cambiar
y `tareas` antes del siguiente cambio (log en `capturas/c4_consola.log`). Las
fases se separan solas en la captura por el ancho de D6 (más de 8 ms solo con
sem). El ancho de D4 va del inicio del trabajo al final: es R menos la
latencia de liberación (~250 µs), por eso queda algo por debajo del firmware.

- **sem**: la carga (prio 7) expropia al reloj (prio 9) mientras tiene el
  cerrojo, y el dosificador (prio 4) espera hasta 29 ms: pierde liberaciones
  enteras. Hoy salió peor que el 25-nov (19,1 ms): sin herencia, el bloqueo no
  tiene cota y depende de la fase de la carga.
- **mutex**: el reloj hereda la prioridad 4, la carga no lo corta y la sección
  dura lo mismo que la retención más lo que le quitan display y botones
  (6,5 ms). 0 fallos.
- **RTA**: con los C de hoy en `analysis/taskset.csv` (interfaz 2711 µs, ISR
  del HC-SR04 112 µs), `rta.py --retener 6 --carga 70 7` predice para el
  dosificador con mutex **R = 6 606 µs**; el firmware midió 6 605 µs. Con los C
  del 25-nov predecía 6 533 µs y quedaba **por debajo** de lo medido. Acota,
  pero sin margen.
- **Corrección (2026-12-09)**: la ISR del HC-SR04 no creció de 39 a 112 µs;
  subió su **peor caso observado** al medir ventanas más largas (4,5 s: 16 a
  70 µs; 20 a 50 s: unos 39; 99 a 301 s: 104 a 112). El DWT incluye las
  interrupciones de prioridad 0 que la cortan; sin cortes dura unos 16 µs. Y no
  explica el fallo de la RTA: las 10 ventanas con mutex dieron de 6 548 a
  6 605 µs, 8 de ellas con la ISR en 18 µs o menos. Lo más probable es que
  falte el coste de despertar varios hilos en el mismo tick (§1), sin medir por
  separado.
- Con la carga al 70 % el hilo de registro (prio 14) no alcanza: 13 líneas de
  log perdidas, sin efecto sobre las medidas.

### 5. Línea base: el superloop original (lab 2, ADR-C1)

Grabar `comedero-firmware` (`pio run -t upload`). Su PA6 (LED D2, CN10-13)
sube en cada vuelta del superloop. Medir el ancho y el periodo de la vuelta
y, en el latch del display (PB5, CN10-29), cada cuánto cambia de dígito,
navegando por el menú para forzar redibujados.

| | Superloop (Estructuras) | Kernel (este firmware) |
|---|---:|---:|
| vuelta / C de la interfaz, peor | 2 724 µs (típica 22,4 µs) | 1 662 µs analizador, 2 711 µs firmware (§1) |
| periodo del latch, peor | 1 103 a 3 721 µs (nominal 2 000) | **1 920 a 2 074 µs** |
| reacción a S1 con el motor en marcha | **837 a 1 251 ms** (media 1 024, 14 pulsaciones largas); una corta no para | **36,5 a 44,0 µs** (19 paros, §2) |

**Superloop medido, 2026-12-02** (firmware de Estructuras grabado con
`python -m platformio run -t upload`, porque el Control de aplicaciones de
Windows bloquea `pio.exe`; D3 a PA6 en CN10-13 y D4 a PB5 en CN10-29).

- `capturas/c5_superloop.vcd.gz` (16 MHz, 12,5 s, navegando por el menú): 558 453
  vueltas, **típica 22,4 µs**; cada ~100 ms (`CFG_UI_REFRESH_MS`, el redibujo
  de la OLED) una vuelta dura **1,75 a 2,72 ms** (134 vueltas de más de 1 ms,
  peor 2 724 µs). Durante esa vuelta nada más avanza: el latch del display
  (nominal 2 ms) va de **1 103 a 3 721 µs** (102 periodos de más de 2,5 ms y
  104 de menos de 1,5 ms, el que llega tarde y el que recupera). En el kernel
  el mismo trabajo de la OLED y del menú existe (interfaz hasta 2,7 ms), pero
  el display tiene más prioridad y su periodo se queda en 1 917 a 2 077 µs
  (§1): esa es la evidencia del ADR-C1.
- `capturas/c5_paro_superloop.vcd.gz` (1 MHz, 28 s): dos pulsaciones de S1 con
  el motor en marcha, de 203 y 419 ms. **No pararon el motor**: en el superloop
  S1 solo cancela con pulsación larga (800 ms, `DRV_BTN_LONG_MS`); con menos
  es un OK y la tanda terminó sola (+1 069 ms y +357 ms). En el kernel
  cualquier pulsación para el motor en 36,5 a 44 µs (§2).
- `capturas/c5_paro_superloop_b.vcd.gz` (1 MHz, 100 s, tandas de 10 porciones):
  14 pulsaciones largas (951 a 1 361 ms) con el motor en marcha. De S1 a EN en
  alto: **837 a 1 251 ms, media 1 024 ms**; al último paso, 538 a 1 251 ms. El
  superloop espera los 800 ms de la pulsación larga, cancela y deja terminar
  el bolsillo en curso (si cae en la pausa, además la pausa de 300 ms antes de
  quitar la corriente). Contra los 44 µs del kernel, unas **28 000 veces más
  lento**: es el argumento central del ADR-C1 y del REQ-COM-01 (D = 5 ms, que
  el superloop no puede cumplir por diseño).
- `capturas/c5_latch_kernel.vcd.gz` (kernel, 12 MHz, 16,7 s, navegando por el
  menú igual que en el superloop): latch **1 920 a 2 074 µs** (8 343 pulsos,
  ninguno de más de 2,5 ms) con la interfaz llegando a 2 126 µs en la misma
  captura. El LED D2 (PA6, fallo de deadline) no se encendió. El mismo trabajo
  de la interfaz que en el superloop estira el display a 3,7 ms, aquí no lo
  toca: la prioridad lo aísla.

### 6. El watchdog dispara (REQ-COM-04, ADR-C4) (pendiente)

**Solo con el USB** (un minuto, sin analizador): con comedero-rt grabado y la
consola cerrada, `powershell -ExecutionPolicy Bypass -File
tools\medir_watchdog.ps1`. Cuelga la interfaz 5 veces, cronometra desde el PC
hasta el primer mensaje del arranque y guarda el registro con tiempos en
`capturas/c6_watchdog_b_consola.log`. Es una cota por arriba: incluye atender la
orden, el arranque y el USB. Probado con un puerto simulado, aún no con la placa.

**Con el analizador.** Canales de la tabla de arriba; bastan D1 (EN), D2 (STEP), D3 (instr_disp) y D5
(instr_ui). PulseView a 2 MHz, 10 s. Run, `servir 20` y, con el motor dando
pasos (unos 3 s después), `colgar`. Repetir 5 veces.

Qué se ve: D5 sube y ya no baja (la interfaz se quedó girando) y D3 sigue
latiendo cada 2 ms, porque el display tiene más prioridad, hasta que la placa se
reinicia. **Tiempo hasta el reinicio = último pulso de D3 menos la última subida
de D5** (±2 ms). Lo calcula `python
medicion/analiza_vcd.py <vcd> --watchdog`. Debe quedar por debajo de 1,5 s. STEP también deja de salir en
ese instante.

Ojo con D1: durante el reinicio PC8 queda al aire, y una entrada al aire se lee
como 1 en el analizador. Un 1 ahí no prueba que el motor esté sin corriente: eso
se mira con 12 V (`prueba-12v.md`, P7) o con una resistencia de 10 kΩ a 3,3 V.

| | 1 | 2 | 3 | 4 | 5 | peor |
|---|---:|---:|---:|---:|---:|---:|
| de la interfaz colgada al reinicio (ms) | ____ | ____ | ____ | ____ | ____ | ____ |

Captura: `c6_watchdog.vcd`.
