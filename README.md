# Real-Time Systems: team repository

Sistemas en Tiempo Real (4101137), Universidad Nacional de Colombia, 2026-2.
**Team:** Joshua Marín Castrillón · Ismael Cortés Ramírez

## Final project: comedero RT

A cat feeder moved from a superloop to Zephyr on a NUCLEO-L476RG, with measured
deadlines, a latched stop and a supervised watchdog.

- **[Final RET](ret-final.md)**: requirements, task set, ADRs, RTA against the
  measurement, and functional safety.
- [Firmware](firmware/comedero-rt/README.md), with how to build and flash it (in
  Spanish).
- [Measurement protocol](firmware/comedero-rt/medicion/protocolo.md) and
  [captures](firmware/comedero-rt/medicion/capturas/LEEME.md) (in Spanish).

## Weekly labs: SoilSense Control node

- [RET of weeks 1 to 6](ret.md), with its evidence in [`evidencia/`](evidencia).
- Firmware: [`firmware/kernel`](firmware/kernel/README.md) and
  [`firmware/fig413`](firmware/fig413/README.md).

## Logbook

[Engineering logbook](logbook/engineering-log.md): what we did in each session,
what broke and how it was fixed.
