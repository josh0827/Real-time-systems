#!/usr/bin/env python3
"""Peor C, R, latencia, espera y seccion critica de cada tarea en los registros
de consola (salida del comando `tareas`), sin carga sintetica.

    python3 medicion/peores_consola.py            los cuatro registros sin carga
    python3 medicion/peores_consola.py a.log ...  otros registros

De aqui salen los numeros de analysis/taskset-ret.csv. No usa c3 ni c4: llevan
carga o retencion a proposito.
"""
import os
import re
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
SIN_CARGA = ["c1_consola.log", "c2_paro_consola.log", "c2_paro_b_consola.log", "c2_paro_c_consola.log"]
TAREAS = ["paro", "display", "botones", "dosificador", "interfaz", "nivel",
          "supervisor", "oled", "reloj", "ajustes"]
CAMPOS = {"C": 6, "R": 8, "lat": 10, "B": 11, "sec": 12}   # columnas de `tareas`
VENTANA = re.compile(r"ventana: (\d+) ms;(.*?)(?=ventana:|\Z)", re.S)

rutas = sys.argv[1:] or [os.path.join(AQUI, "capturas", f) for f in SIN_CARGA]
peor = {t: dict.fromkeys(CAMPOS, 0) for t in TAREAS}
trabajos = dict.fromkeys(TAREAS, 0)
fallos = dict.fromkeys(TAREAS, 0)
total_ms = 0
isr = {}
paros = []
for ruta in rutas:
    with open(ruta, encoding="utf-8-sig", errors="replace") as f:
        texto = f.read()
    paros += [int(x) for x in re.findall(r"PARO: motor sin corriente \(R=(\d+) us\)", texto)]
    for m in VENTANA.finditer(texto):
        total_ms += int(m[1])
        for linea in m[2].splitlines():
            p = linea.split()
            if len(p) == 14 and p[0] in peor:
                trabajos[p[0]] += int(p[4])
                fallos[p[0]] += int(p[5])
                for campo, col in CAMPOS.items():
                    peor[p[0]][campo] = max(peor[p[0]][campo], int(p[col]))
        for nombre, us in re.findall(r"ISR ([\w-]+) .*? = ([\d.]+) us", m[2]):
            isr[nombre] = max(isr.get(nombre, 0.0), float(us))

print(f"{len(rutas)} registros, {total_ms / 1000:.0f} s medidos en total. Tiempos en us, peor caso observado.\n")
print(f"{'tarea':12} {'trabajos':>9} {'fallos':>6} " + " ".join(f"{c:>6}" for c in CAMPOS))
for t in TAREAS:
    print(f"{t:12} {trabajos[t]:9d} {fallos[t]:6d} " + " ".join(f"{peor[t][c]:6d}" for c in CAMPOS))
print()
for nombre, us in isr.items():
    print(f"ISR {nombre}: peor {us:.2f} us")
if paros:
    print(f"paros registrados: {len(paros)}, R de {min(paros)} a {max(paros)} us")
