# Capturas del analizador (2026-12-02)

PulseView con un clon de Saleae (fx2lafw), exportadas a VCD y comprimidas con
gzip para el repo (los VCD son texto: de 137 MB a 30 MB).

- Los scripts las leen comprimidas:
  `python medicion/analiza_vcd.py medicion/capturas/c1_tareas.vcd.gz` y
  `python medicion/jitter_vcd.py medicion/capturas/c1_tareas.vcd.gz`.
- Para abrirlas en PulseView, descomprimir antes: `gunzip -k archivo.vcd.gz`.
- Qué es cada una, con qué frecuencia de muestreo y qué salió: en
  [../protocolo.md](../protocolo.md). Los `*_consola.log` son la consola de la
  placa durante cada captura, con los comandos enviados.
- Las capturas que salieron mal ese día (un corto al cablear que reiniciaba la
  placa y una captura a 20 kHz) no se suben; los avisos que dejaron están en el
  protocolo.
