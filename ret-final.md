# Final RET: comedero RT

Timing Evidence Report of the final project, Sistemas en Tiempo Real (4101137).

- **Team:** Joshua Marín Castrillón · Ismael Cortés Ramírez
- **Board:** NUCLEO-L476RG on the cat feeder rig, Zephyr 4.4
- **Repository:** [josh0827/Real-time-systems, tag `final`](https://github.com/josh0827/Real-time-systems/tree/final); firmware in [`firmware/comedero-rt`](firmware/comedero-rt/README.md)
- **House rule:** *"show me the trace"*. Every timing claim cites a measurement, and `____` means not measured.

The project takes the cat feeder we built for Estructuras Computacionales, with
the same board and wiring, and moves it from a superloop to a real-time kernel.
A stepper motor (A4988 driver) turns a rotor that drops food by portions, an
HC-SR04 reads the hopper level, and a 7-segment display, an OLED and three
buttons are the interface.

| Measured | Superloop | Kernel |
|---|---:|---:|
| S1 pressed to motor without current | 837 to 1251 ms | **36.5 to 44.0 µs** (deadline 5 ms) |
| Display refresh period, nominal 2 ms | 1103 to 3721 µs | **1920 to 2074 µs** |

**Measuring condition.** The motor's 12 V supply was off: STEP and EN are the
real signals, the rotor did not turn.

**ADR numbers** follow the course list, applied to the feeder. ADR-003 (second
core) and ADR-004 (Linux hub) have no counterpart: the L476 has one core and the
feeder has no hub. The weekly labs on the SoilSense node are in
[`ret.md`](ret.md).

## 1. Requirements and task set

### Requirements (EARS)

| ID | Requirement | Type | Result |
|---|---|---|---|
| REQ-COM-01 | While the motor is energised, when S1 is pressed, the system shall remove the motor current (EN of the A4988 high) within 5 ms. | Hard | **passes**: 36.5 to 44.0 µs, 19 stops, analyzer |
| REQ-COM-02 | When a stop occurs, the system shall cancel the batch in progress and shall not move the motor again until S1 has been released for 100 ms; that press shall not count as OK in the menu. | Hard | **passes**: 18 button stops, none acted as OK |
| REQ-COM-03 | While the motor moves, the system shall output each STEP pulse on its period (625 µs at 1600 steps/s), with the ramp computed before the next step. | Hard | **passes**: ≤ 1.0 µs peak to peak, also with 90 % load at priority 1 |
| REQ-COM-04 | If a watched thread does not finish a job within its window (500 ms to 2 s), the system shall stop feeding the watchdog and the board shall reset within 1.5 s, with the motor de-energised. | Hard | **it resets** (§5); time to reset `____` |
| REQ-COM-05 | The system shall refresh one digit of the display every 2 ms. | Firm | **passes**: 0 misses in 326,295 jobs |
| REQ-COM-06 | The system shall sample the buttons every 5 ms, with a 20 ms debounce. | Firm | **passes**: 0 in 130,517 |
| REQ-COM-07 | The system shall advance the feeder's state machine every 10 ms. | Hard | **passes**: 0 in 65,259 |
| REQ-COM-08 | When the HC-SR04 delivers a sample (every 60 ms), the system shall filter it before the next one. | Firm | **passes**: 0 in 10,877 |
| REQ-COM-09 | The system shall serve the interface (menu, LEDs, buzzer) every 20 ms. | Soft | **passes**: 0 in 32,629 |
| REQ-COM-10 | When the screen changes, the system shall send the changed pages to the OLED within 100 ms. | Soft | **passes**: R ≤ 26.4 ms |
| REQ-COM-11 | When the minute of a scheduled meal arrives, the system shall request it exactly once (RTC read every 200 ms). | Soft | **passes**: R ≤ 3.54 ms; "once" by host tests T03, T14 and T16 |
| REQ-COM-12 | When a setting changes, the system shall save it to flash within 1 s after 2 s without changes, without delaying any hard task. | Soft | **passes**: R ≤ 23.8 ms, 0 misses elsewhere |

### Measured task set

Priorities by deadline (lower number, higher priority). Only the stop leaves
that order, on top because of its criticality.

| Task | Req. | Type | Prio | T | D | **C_i** firmware | **C_i** analyzer | R worst measured | Lock |
|---|---|---|---:|---:|---:|---:|---:|---:|---|
| Step ISR (TIM2) | COM-03 | Hard | IRQ 0 | 625 µs | 625 µs | 4.52 µs | `____` | `____` | no |
| HC-SR04 ISR (TIM3) | COM-08 | Firm | IRQ 1 | 60 ms | n/a | 112.1 µs ¹ | `____` | `____` | no |
| `paro` (stop) | COM-01, 02 | Hard | 1 | sporadic, ≥ 30 ms | 5 ms | 30 µs | not captured | 44.0 µs analyzer, 92 µs firmware ² | no |
| `display` | COM-05 | Firm | 2 | 2 ms | 2 ms | 62 µs | 41.0 µs | 210 µs | no |
| `botones` (buttons) | COM-06 | Firm | 3 | 5 ms | 5 ms | 27 µs | not captured | 275 µs | no |
| `dosificador` (feeder) | COM-07, 02 | Hard | 4 | 10 ms | 10 ms | 69 µs | 61.5 µs | 343 µs | yes |
| `interfaz` (menu) | COM-09 | Soft | 5 | 20 ms | 20 ms | 2711 µs | 1662 µs ³ | 3147 µs | yes |
| `nivel` (level) | COM-08 | Firm | 6 | 60 ms | 60 ms | 119 µs | not captured | 2559 µs | yes |
| `supervisor` | COM-04 | Hard | 7 | 100 ms | 100 ms | 38 µs | not captured | 3245 µs | no |
| `oled` | COM-10 | Soft | 8 | 50 ms | 100 ms | 744 µs, plus about 23.8 ms asleep on I2C | not captured | 26,423 µs | yes |
| `reloj` (clock, meals) | COM-11 | Soft | 9 | 200 ms | 200 ms | 98 µs | not captured | 3540 µs | yes |
| `ajustes` (settings) | COM-12 | Soft | 10 | 100 ms | 1 s | 21,389 µs writing flash, 60 µs otherwise | not captured | 23,763 µs | yes |

**How it was measured.** The firmware columns are the worst value seen in every
run without synthetic load: four console logs of 2026-12-02, 653 s in total,
reduced by [`peores_consola.py`](firmware/comedero-rt/medicion/peores_consola.py),
plus the few higher values listed in
[`taskset-ret.csv`](firmware/comedero-rt/analysis/taskset-ret.csv), the file the
RTA reads. `C_i` is the CPU time of the thread in its worst job (kernel runtime
counters; cycle counter for the ISRs). The analyzer column is the width of the
task's pin in `c1_tareas.vcd.gz`, at 12 MHz.

¹ Worst seen, including the priority-0 interrupts that cut it; about 16 µs
without them. ² The firmware's R ends after its bookkeeping, about 9 µs after EN
rises. Of the 59 stops it logged, two were slow (69 and 92 µs) and the analyzer
saw neither: not explained yet. ³ That capture did not contain the longest menu
redraw.

## 2. ADRs

### ADR-001: From the superloop to a preemptive kernel

**Status:** accepted (2026-12-02), both firmwares measured on the same board.
Detail: [ADR-C1](firmware/comedero-rt/adr/ADR-C1-superloop-a-kernel.md).

**Context.** The original firmware is a superloop that never blocks on purpose:
each turn calls every update function. But every task shares the longest turn.
Redrawing the OLED makes one turn in every 100 ms last up to 2.72 ms (22.4 µs
typical), and the display and the buttons wait behind it. The only stop is a
long press of S1 (800 ms) that also lets the current portion finish.

**Decision.** Zephyr, one thread per activity, fixed priorities by deadline,
periods kept by sleeping until absolute instants. The application layer moves
without changing a line
([`verificar_app.sh`](firmware/comedero-rt/tools/verificar_app.sh) compares it);
only the drivers and the new `src/rt/` change.

**Justification (with numbers).** Analyzer, 2026-12-02:

| | Superloop | Kernel |
|---|---:|---:|
| Display latch period (nominal 2 ms) | 1103 to 3721 µs | **1920 to 2074 µs** |
| S1 to motor without current | 837 to 1251 ms, 14 long presses; a short press does not stop it | **36.5 to 44.0 µs**, 19 stops |
| Idle CPU | none, it spins | 90 to 91 % |

The menu costs the same CPU in both. In the kernel it runs below the display, so
it no longer delays it.

**Cost, acknowledged.** Shared state now needs a lock (ADR-002). Waking a thread
takes time: the display starts up to 152 µs after its release by the firmware's
count, and that latency enters every R.

**Alternatives.** Handling S1 in an interrupt inside the superloop would fix the
stop alone; the display would still wait behind every redraw.

### ADR-002: One priority-inheritance mutex for the application layer

**Status:** accepted (2026-12-02), measured with the firmware and the analyzer.
Detail: [ADR-C3](firmware/comedero-rt/adr/ADR-C3-cerrojo-de-la-app.md).

**Context.** The menu requests food while the feeder serves it, and both touch
the portion queue. With threads that needs a lock, shared by seven of them from
priority 4 to 11, and a plain semaphore allows an unbounded priority inversion.

**Decision.** A single `k_mutex`, which inherits priority. What does not need the
lock does not take it: the stop, the display, the buttons, the I2C transfer and
the flash erase run outside.

**Justification (with numbers).** The clock (priority 9) holds the lock for 6 ms
of CPU while a 70 % load runs at priority 7, between it and the feeder
(priority 4, D = 10 ms). Same board, the lock switched live every 5 s:

| Lock | Feeder's worst R, analyzer / firmware | Feeder jobs over 10 ms |
|---|---:|---:|
| `k_sem` | 28.81 / 29.05 ms | 45 of 847 |
| `k_mutex` | **6.36 / 6.61 ms** | **0** of 776 |

![Feeder, load and lock on the analyzer, with a semaphore and with a mutex](firmware/comedero-rt/medicion/figuras/fig-inversion.svg)

Drawn from `c4_inversion.vcd.gz`. The `k_sem` panel shows the longest job with
the lock pin already high. In 5 of the 45 the holder was preempted between taking
the semaphore and raising its pin, the 28.81 ms one among them.

**Cost, acknowledged.** The longest section of anyone below is added to the
feeder's worst case. In normal use that is the menu redraw, 2.82 ms. Drawing
outside the lock, in a buffer of its own, is the first improvement to make.

**Alternatives.** `k_sem`: measured above.

### ADR-005: The stop and the steps, solved at the source

**Status:** accepted (2026-12-02), measured with the analyzer. Detail:
[ADR-C2](firmware/comedero-rt/adr/ADR-C2-pasos-por-timer.md) and
[ADR-C4](firmware/comedero-rt/adr/ADR-C4-estado-seguro-y-watchdog.md).

**Context.** Two hard requirements should not depend on the rest of the system.
If the stop went through the feeder's state machine it would wait up to 10 ms for
its next run, plus the lock. If a thread generated the steps, the wake-up latency
(up to 152 µs) would be a quarter of a 625 µs step.

**Decision.**

1. The S1 interrupt wakes the highest-priority thread, and that thread raises EN
   itself. No lock and no hand-off to the feeder, which cancels its batch later.
2. TIM2 outputs the STEP pulses in hardware. Its ISR only counts the step and
   loads the next period.

**Justification (with numbers).** Stop: 36.5 to 44.0 µs, mean 38.1 µs, in 19
presses with the motor energised (17 while stepping, 2 in the pause between
portions).

![S1, EN and STEP on the analyzer in the slowest of the 19 stops](firmware/comedero-rt/medicion/figuras/fig-paro.svg)

Steps: the period in cruise varies 0.58 µs peak to peak with a 90 % load at
priority 12 and 0.67 µs with that load at priority 1. In the second case the
display loses thousands of deadlines and STEP does not notice
(`c3_carga.vcd.gz`).

**Cost, acknowledged.** The step ISR takes up to 4.52 µs of every 625 µs from
everyone, the stop included. Bounces when S1 is released sometimes count as
another press; the motor is already stopped, so they do nothing.

**Alternatives.** Both are in the context: the state machine for the stop and a
thread for the steps.

### ADR-006: Safe state and a supervised watchdog

**Status:** accepted (2026-12-02). The watchdog has been seen to reset the board;
its time to reset is not measured yet (§5). Detail:
[ADR-C4](firmware/comedero-rt/adr/ADR-C4-estado-seguro-y-watchdog.md).

**Context.** The feeder moves a motor unattended. If the software dies with the
motor energised, nobody is there to stop it.

**Decision.**

1. **Safe state: motor without current** (EN of the A4988 high). The rotor does
   not turn and no food falls. The driver leaves it there at boot, after each
   batch and after a stop.
2. **The stop latches.** Until S1 has been released for 100 ms, any request to
   move is refused.
3. **Only a healthy system feeds the watchdog.** The IWDG (1000 ms, with its own
   oscillator) is fed by `supervisor` every 100 ms, and only if each watched
   thread finished a job within its window: 500 ms for display, buttons, feeder,
   menu and level, 1 s for the clock, 2 s for the OLED and the settings.

**Justification (with numbers).** Hanging the menu thread resets the board, and
the next boot reports the watchdog as the cause (§5). It does not fire when it
should not: 12 cycles of 2.5 s with a 90 % load at priority 1 lost thousands of
deadlines and caused no reset, because every thread kept finishing jobs. The
watchdog checks that threads are alive; missed deadlines light LED D2.

**Cost, acknowledged.** After a hang there is no menu until the reset, about 1 s
by design. While the board resets, PC8 floats for a few milliseconds and nothing
pulls EN up, so the A4988 may energise the coils without stepping. A 10 kΩ
resistor from EN to 3.3 V would close that gap; it is not fitted.

**Alternatives.** Feeding the watchdog from a timer: it would keep running with a
thread hung. Resetting on a missed deadline: a late menu redraw is no reason to
restart the feeder.

## 3. Evidence

Method, channels and every reading:
[`protocolo.md`](firmware/comedero-rt/medicion/protocolo.md). Files:
[`medicion/capturas/`](firmware/comedero-rt/medicion/capturas/LEEME.md). Figures:
[`figuras_ret.py`](firmware/comedero-rt/medicion/figuras_ret.py).

| Evidence | What it shows | Verifies |
|---|---|---|
| `c1_tareas.vcd.gz`, `c1_consola.log` | C_i of display, feeder and menu; 301 s without a miss | COM-05 to 09 |
| `c2_paro*.vcd.gz` and their logs | 19 stops, S1 to EN: 36.5 to 44.0 µs | COM-01, 02 |
| `c3_carga.vcd.gz`, `c3_consola.log` | STEP at 624.2 to 624.3 µs with and without load | COM-03, ADR-005 |
| `c4_inversion.vcd.gz`, `c4_consola.log` | `k_sem` against `k_mutex` | COM-07, ADR-002 |
| `c5_*.vcd.gz` | the superloop baseline, and the kernel's latch with the same menu use | ADR-001 |
| `c6_watchdog_consola.log` | the watchdog resets the board (console) | COM-04 in part, ADR-006 |

STEP reads 624.3 µs and not 625 because the board runs on its internal RC
oscillator, 0.11 % fast against the analyzer's crystal.

## 4. Schedulability analysis

`python3 analysis/rta.py --csv analysis/taskset-ret.csv`, from
`firmware/comedero-rt`. Output:
[`rta-ret-salida.txt`](firmware/comedero-rt/analysis/rta-ret-salida.txt).

**Utilisation.** U = **0.421**, ISRs included. Half of it is one pessimistic row:
`ajustes` is charged a 21.4 ms flash write every 100 ms, when it only writes after
2 s without changes in the menu. Without the write, U = 0.207.

**Tests applied.** With C / min(T, D) per task, the sum is 0.426. Liu & Layland
for n = 12 asks ≤ 0.714: **pass**. Hyperbolic, 1.486 ≤ 2: **pass**. Both assume
rate-monotonic priorities, D = T and no blocking, which this set does not meet
exactly, so they are a first filter and the RTA decides.

**RTA with blocking**, against the worst R measured (times in µs):

`R_i = J_i + w_i`, `w_i = C_i + S_i + B_i + Σ ⌈(w_i + J_h) / T_h⌉ C_h`

| Task | C_i | B_i | **R_i, RTA** | R_i, measured | D_i | |
|---|---:|---:|---:|---:|---:|---|
| paro | 30 | 0 | **195** | 92 | 5000 | R ≤ D |
| display | 62 | 0 | **361** | 210 | 2000 | R ≤ D |
| botones | 27 | 0 | **388** | 275 | 5000 | R ≤ D |
| dosificador | 69 | 2822 | **3363** | 343 | 10,000 | R ≤ D |
| interfaz | 2711 | 270 | **3522** | 3147 | 20,000 | R ≤ D |
| nivel | 119 | 229 | **3600** | 2559 | 60,000 | R ≤ D |
| supervisor | 38 | 229 | **3638** | 3245 | 100,000 | R ≤ D |
| oled | 744 | 83 | **32,284** | 26,423 | 100,000 | R ≤ D |
| reloj | 98 | 70 | **4388** | 3540 | 200,000 | R ≤ D |
| ajustes | 21,389 | 0 | **29,620** | 23,763 | 1,000,000 | R ≤ D |

- **J** is the kernel's wake-up latency: 152 µs, the worst of the display, and
  48 µs for the stop.
- **S** is the 23.8 ms the OLED thread sleeps on I2C, computed from the bus speed.
- **B** is the longest section of a lower task that uses the lock. The supervisor
  does not use it and still carries a B: whoever holds the lock can inherit
  priority 4 and run ahead of it (push-through blocking).

Every measurement is under its bound. The feeder is the farthest, 343 against
3363, because its bound assumes it asks for the lock just as the menu starts its
longest section. In practice both are released in the same tick, the feeder goes
first, and the menu is done well before the feeder's next release: the worst wait
seen without load was 78 µs.

**The forced case.** With the 6 ms hold and the 70 % load of ADR-002
(`--retener 6 --carga 70 7`):

| Feeder, D = 10 ms | RTA | Firmware | Analyzer |
|---|---:|---:|---:|
| `k_mutex` | 6798 µs | 6605 µs | 6361 µs |
| `k_sem` | no bound | 29,048 µs | 28,809 µs |

**Where the model fell short.** Twice a measurement was above the prediction.
With the C_i of 2026-11-25 the forced case gave 6533 µs and the board reached
6605. And the supervisor was predicted 3223 µs and measured 3245, because the
script left out its push-through blocking; fixed on 2026-12-10. The cost of waking
several threads in one tick is still not a term of its own: it enters only through
J and the worst C_i, so the 3 % margin of the forced case is not precision.

## 5. Functional safety

**Safe state: motor without current** (EN of the A4988 high). Every failure must
end there.

| Failure | Who reacts | Measured |
|---|---|---|
| A person needs it to stop | S1 → `paro`, priority 1, no lock | 36.5 to 44.0 µs to EN high, 19 stops (limit 5 ms) |
| A thread hangs | nobody feeds the IWDG and it resets the board | resets, cause confirmed at boot; time to reset `____` (limit 1.5 s) |
| Overload, every thread alive | nobody resets; LED D2 reports the misses | 12 cycles of 2.5 s at 90 % load, priority 1: 0 resets |

**The watchdog firing.** The console order `colgar` ("hang") leaves the menu
thread spinning forever at priority 5. The supervisor (priority 7) gets no CPU and
the IWDG runs out. From
[`c6_watchdog_consola.log`](firmware/comedero-rt/medicion/capturas/c6_watchdog_consola.log),
2026-11-25:

```text
colgar
la interfaz se cuelga; el*** Booting Zephyr OS build v4.4.0-13771-gb9df9f46ae46 ***

Comedero RT (Zephyr 4.4.99, nucleo_l476rg). Ajustes leidos de la flash.
Reloj del sistema 80000000 Hz, tick 10000 Hz
*** Reinicio por el watchdog: un hilo dejo de reportar ***
watchdog: IWDG a 1000 ms, lo alimenta el supervisor
[...]
paro armado | motor sin corriente | cerrojo mutex (con herencia)
```

The first message is cut in half because the thread that prints it is starved too.
After the reset the firmware reads the reset cause ("Reinicio por el watchdog",
reset by the watchdog) and reports the motor without current ("motor sin
corriente").

## 6. What fell short

- **Time to reset.** The watchdog log has no timestamps. Protocol §6 has the two
  ways to measure it, over USB and with the analyzer.
- **The supervisor's other branch.** If a thread *below* it hangs, the supervisor
  keeps running and must decide not to feed. It is written and has not been
  exercised.
- **The motor turning.** No measurement here had 12 V on the motor.
- **Two slow stops** (69 and 92 µs) without an explanation. They are 54 times under
  the deadline, but they are the worst cases.
- **The ISRs** were timed by the firmware only; their pins were not wired.
- **Display start.** It is up to 86 µs late when it wakes in the same tick as the
  10 ms group, against 25 µs otherwise (analyzer). Offsetting those tasks by a few
  ticks should remove it; not tried.
