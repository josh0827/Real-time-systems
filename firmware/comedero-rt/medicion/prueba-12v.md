# Prueba con 12 V: el comedero RT con el motor de verdad

Todo lo medido hasta el 2026-12-02 fue **sin 12 V**: el micro generaba STEP y
EN, pero el NEMA 17 no giraba. Esta prueba comprueba en la maqueta lo que el
analizador no puede ver: que el rotor gira en el sentido correcto, sin perder
pasos, suave con y sin carga, y que el paro y el watchdog lo dejan quieto de
verdad. Dura unos 40 minutos.

## Antes de conectar

- **Nunca conectar ni desconectar el motor con los 12 V puestos**: quema el
  A4988.
- **GND de la fuente de 12 V común con el GND de la Nucleo.**
- No tocar el potenciómetro del A4988: se queda la corriente ajustada en
  Estructuras.
- Recomendado: un condensador electrolítico de 47 a 100 µF entre VMOT y GND,
  junto al A4988 (absorbe los picos de la fuente). Si la maqueta ya lo lleva,
  comprobar que sigue bien soldado.
- **Orden de encendido**: primero el USB de la Nucleo (el firmware arranca con
  el motor sin corriente), después los 12 V. **Para apagar**: primero los 12 V.
- Si algo va mal: **S1 para el motor** y, si no responde, quitar los 12 V.

Firmware: el de `comedero-rt` (`powershell -ExecutionPolicy Bypass -File
tools\grabar.ps1`). Consola en el COM del ST-LINK a 115200 8N1 (YAT o
`pio device monitor`); `estado` debe decir `motor sin corriente`.

Opcional: el analizador con D0 = S1 (PA1, CN7-30), D1 = EN (PC8, CN10-2) y
D2 = STEP (PB10, CN10-25), GND en CN10-20, como en `protocolo.md`.

## Las pruebas

Antes de cada una, `borrar`. Al terminar, copiar la salida de `tareas` en el
registro de abajo.

### P1. Estado seguro al arrancar (ADR-C4)

Con los 12 V puestos y sin servir nada, girar el eje con la mano.

- **Esperado**: gira libre, sin par (EN en alto = bobinas sin corriente).
- Repetir tras `reiniciar`: mientras la placa reinicia, ¿el eje se queda un
  instante sujeto? Es el riesgo del ADR-C4 (PC8 flotando durante el reset).
  Con el analizador, capturar D1 alrededor del `reiniciar`: si EN baja durante
  el reset, se confirma y la resistencia de 10 kΩ de EN a 3,3 V lo arregla.

### P2. Sentido de giro

`servir 1`.

- **Esperado**: el rotor gira en el sentido que deja caer la comida, el mismo
  que con el firmware de Estructuras.
- Si gira al revés: `CFG_ROTOR_FORWARD_SIGN` en `src/app/app_config.h` (hoy
  `(+1)`, igual que en Estructuras desde la v1.1.1).

### P3. Pasos exactos: una vuelta = 6 porciones

Marcar el rotor y la carcasa con cinta en la misma posición. `servir 6`.

- **Esperado**: la marca vuelve exactamente al sitio (6 bolsillos × 533 =
  3 200 micropasos = 1 vuelta). Repetir 3 veces: si la marca se va
  desplazando, el motor pierde pasos (falta corriente o la rampa es corta).

### P4. Suavidad en crucero, con y sin carga (REQ-COM-03, ADR-C2)

1. `servir 5` y escuchar.
2. `carga 90 12` y `servir 5`.
3. `carga 90 1` y `servir 5`. Aquí el display parpadea y el LED D2 se enciende:
   es lo esperado.
4. `carga 0 12`.

- **Esperado**: el motor suena **igual** en los tres casos. El analizador ya
  mostró que STEP no cambia (0,5 µs de variación); esto lo confirma con el
  motor cargado. Si en el caso 3 el motor cambiara de sonido, anotarlo:
  contradiría el ADR-C2.

### P5. Paro con S1 con el motor de verdad (REQ-COM-01, 02)

`servir 20` y, con el rotor girando, pulsar S1. Cinco veces.

- **Esperado**: el rotor se detiene al instante y queda **libre** (se puede
  girar con la mano: EN en alto). La consola dice `PARO: motor sin corriente
  (R=... us)` y `paro: tanda cancelada`. Al soltar S1, el menú **no** hace OK.
- Tras soltar S1, `servir 1` debe funcionar otra vez (rearme automático a los
  100 ms).
- Anotar las R. Con el analizador: R = D1 sube menos D0 baja (sin 12 V salió
  36,5 a 44 µs).

### P6. Paro con comida en la tolva

Con comida, `servir 20` y parar con S1 a mitad de un bolsillo.

- **Esperado**: no se atasca; con `servir 1` el siguiente bolsillo sale
  normal. Anotar si quedó comida a medio caer.

### P7. Watchdog con el motor girando (REQ-COM-04)

`servir 20` y, con el rotor girando, `colgar`.

- **Esperado**: en ~1 s la placa se reinicia sola, el motor se para y queda
  **sin corriente**, y el arranque dice `*** Reinicio por el watchdog ***`.
  No debe seguir cayendo comida.

### P8. Inversión de prioridad con el motor girando (ADR-C3)

`retener 6`, `carga 70 7`, `cerrojo sem` y `servir 20`; luego lo mismo con
`cerrojo mutex`. Al final `carga 0 12`, `retener 0`, `cerrojo mutex`.

- **Esperado**: con `sem` el dosificador pierde deadlines (LED D2), pero los
  pasos los da TIM2, así que el giro dentro de cada bolsillo no cambia; como
  mucho se alargan las pausas entre bolsillos. Con `mutex`, 0 fallos. Anotar
  si se oye alguna diferencia.

### P9. Comida programada y nivel de la tolva

1. Poner la hora real en el menú (el reloj de la Nucleo se pierde al quitarle
   la corriente) y un horario dos minutos después.
- **Esperado**: a esa hora sirve solo las porciones del horario.
2. Llenar y vaciar la tolva mirando `estado`.
- **Esperado**: el porcentaje sigue al nivel y el LED D4 se apaga con la tolva
  llena.

### P10. Temperatura

Después de unas 10 tandas, tocar con cuidado el disipador del A4988 y el
motor.

- **Esperado**: tibios. Si queman, la corriente del A4988 está alta.

## Registro

| Prueba | Resultado (OK / FALLA) | Observaciones (y R, fallos de `tareas`) |
|---|---|---|
| P1 arranque seguro | | |
| P1 durante `reiniciar` | | |
| P2 sentido de giro | | |
| P3 una vuelta = 6 porciones (×3) | | |
| P4 suavidad sin carga / prio 12 / prio 1 | | |
| P5 paro con S1 (×5) | | |
| P6 paro con comida | | |
| P7 watchdog con el motor girando | | |
| P8 inversión con el motor | | |
| P9 horario y nivel | | |
| P10 temperatura | | |

Si algo falla, anotar qué se vio, la salida de `tareas` y, si hay analizador,
guardar la captura en `medicion/capturas/` con el número de la prueba.
