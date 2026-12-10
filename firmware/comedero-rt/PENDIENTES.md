# Pendientes

## Ya hecho (2026-11-25)

- [x] Firmware en Zephyr con la capa APP sin cambios, compila sin avisos
      (49 KB de flash, 33 KB de RAM).
- [x] Probado en la placa del comedero por la consola: arranque, horarios
      leídos de la flash, OLED, HC-SR04, dosificar, paro por consola,
      experimento de inversión (sem contra mutex), sobrecarga y mordida del
      watchdog. Al terminar se volvió a grabar el firmware de Estructuras.
- [x] Tabla de tareas con C y R medidos por el firmware, RTA, ADR-C1 a C4.

## Para ustedes, en la placa

- [x] **Paro con el botón de verdad** (2026-12-02): 18 paros con S1 físico,
      R peor 49 µs, media 45,2 µs (D = 5 ms); al soltar no hizo OK. Detalle en
      `medicion/protocolo.md` §2. Con el analizador (19 paros): R peor
      44,0 µs, media 38,1 µs.
- [x] Rebotes al soltar S1 confirmados con el analizador (protocolo §2).
- [ ] Opcional: en `paro_thread`, ignorar el evento si S1 ya no está pulsado
      (filtra el rebote de soltar, que entra como "S1 sin motor").
- [ ] Explicar los paros lentos del firmware (69 y 92 µs, contra 46-47
      típicos): ¿coinciden con el tick del grupo de 10 ms? Hace falta
      instr_paro (CN10-16) o D1 bien sujeto para verlo con el analizador.
- [x] **Actualizar la tabla de tareas y `taskset.csv`** (hecho el mismo día) con lo medido el 2026-12-02 en
      128 s: interfaz C 2711 µs y sección crítica 2807 µs (era 1590), que pasa
      a ser el B de quien comparte el cerrojo (nivel esperó 3082 µs); ISR del
      HC-SR04 peor 77 µs (era 15,9). Siguen 0 fallos.
- [ ] **Capturas del analizador** (`medicion/protocolo.md`, §1 a §5). Son las
      que valen en la rúbrica; las del firmware son el primer número.
      2026-12-02: hechas las 5 (§1 salvo la ISR de pasos con instr_pasos).
- [x] **C de ajustes con escritura en flash** (2026-12-02): C = 21 389 µs,
      R = 23 451 µs (D = 1 s; RTA predice 26 459). Las tareas de más prioridad
      no lo notan (display R 159 µs): el borrado espera a BSY sin bloquear
      interrupciones y el programa corre desde el banco 1.
- [x] **Falsa alarma tras guardar en flash** (arreglada 2026-12-02): la
      escritura retrasa a `carga` (prio 12, sin deadline) más de un periodo y
      `periodic()` contaba la liberación saltada como fallo aunque D = 0:
      encendía D2 y pitaba al guardar un horario. Ahora cuenta saltos solo si
      `deadline_us != 0`, como `job_end()`. Comprobado con `carga 95 12`:
      ~26 liberaciones saltadas (R 22,8 ms), 0 fallos en todas las tareas.
- [x] **Línea base del superloop** (2026-12-02, protocolo §5): paro con S1
      837-1 251 ms contra 44 µs del kernel; latch 1,1-3,7 ms contra 1,92-2,07 ms.
      Pasado al ADR-C1 (y las demás cifras del día a los ADR-C2, C3 y C4).
- [x] **Sentido de giro** (2026-12-02): la capa APP se volvió a copiar entera
      de `comedero-firmware` v1.1.0 (signo −1, comentarios Doxygen, dos
      `_Static_assert` y `app_version.h`; ningún cambio de temporización, así
      que las medidas del día valen). `tools/verificar_app.sh`: idéntica.
      `tests/test_app.c` y `fakes` también copiados (el signo entra en T10 y
      T13); `run_tests.sh` sigue siendo el de este proyecto: 28/28. Grabado y
      probado (`servir 1`, 0 fallos). Copia de la APP anterior en el scratchpad
      de esa sesión (no persiste; el cambio es reversible con
      `CFG_ROTOR_FORWARD_SIGN (+1)`).
- [x] **Sentido de giro, otra vez** (2026-12-03): con la tolva llena la comida
      trababa el rotor y en el sentido contrario no. `comedero-firmware` pasa a
      v1.1.1 con `CFG_ROTOR_FORWARD_SIGN (+1)`; aquí se copiaron `app_config.h`
      y `app_version.h` (`tools/verificar_app.sh`: idéntica). Solo cambia el
      sentido, así que las medidas siguen valiendo.
- [x] **APP v1.2.0** (2026-12-03): Estructuras ganó una consola por UART
      (`app_cli`) y un movimiento manual en el dosificador (`APP_Feeder_Jog`,
      estados JOG_WAKE y JOG_MOVE). Copiada entera con sus pruebas: 32/32 y
      `west build` sin avisos (49 856 → 50 296 B). Aquí `app_cli.c` se compila
      pero nadie lo llama: la consola de este proyecto sigue siendo
      `rt_console.c`. Los estados nuevos solo se alcanzan con `APP_Feeder_Jog`,
      así que la temporización del dosificador no cambia.
- [ ] Opcional: orden `mover <pasos>` en `rt_console.c` llamando a
      `APP_Feeder_Jog` con el cerrojo de la APP, como `servir`.
- [ ] Vigilar la ISR de pasos: 4,52 µs en la primera prueba con la APP v1.1.0
      (6 s, 533 pasos), contra 4,00 µs en todas las medidas anteriores.
- [ ] Con los **12 V** en el laboratorio: que el motor gire suave en crucero y
      que el paro lo frene de verdad.
- [x] Latencia de despertar (2026-12-02, analizador): **no es un tick**. El
      display solo se retrasa cuando se libera en el mismo tick que el grupo
      de 10 ms (medio 39 µs, máx 86 µs; solo: 3,9 / 25 µs). Ver protocolo §1.
- [ ] Opcional para el RET (lab 6): desfasar unos ticks a las tareas de 10 ms
      y más lentas y volver a medir el jitter del display con `jitter_vcd.py`.
- [ ] §1 con instr_pasos (CN10-18) en lugar de STEP para medir la ISR de pasos.
- [ ] **Tiempo del watchdog** (protocolo §6), para el RET final: por USB con
      `tools/medir_watchdog.ps1` y, si se puede, con el analizador. Hay registro
      de consola del 2026-11-25, sin tiempos.
- [x] RTA del supervisor (2026-12-10): le faltaba el bloqueo por herencia.
      Números del RET final en `analysis/taskset-ret.csv`.

## Decisiones

- [ ] ¿Confirmar con Samuel que basta con los labs 1 a 7 (el L476 no tiene AMP)?
- [ ] ¿Resistencia de 10 kΩ de EN a 3,3 V (ADR-C4)? Es opcional y es el único
      cambio de hardware.
- [x] Llevado al repo del equipo (2026-12-02): rama `proyecto-final-comedero-rt`
      de `josh0827/Real-time-systems`, en `firmware/comedero-rt/` (capturas en
      `.vcd.gz`). Falta que Joshua abra y fusione el PR.
- [ ] Ismael: que lo revise y se reparta las capturas.
