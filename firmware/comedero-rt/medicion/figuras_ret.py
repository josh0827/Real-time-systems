#!/usr/bin/env python3
"""Figuras del RET final (ret-final.md), dibujadas desde las capturas reales.

    python3 medicion/figuras_ret.py     escribe medicion/figuras/*.svg

fig-paro.svg       el paro mas lento de las tres capturas c2_paro*
fig-inversion.svg  el trabajo mas largo del dosificador con sem y con mutex (c4)
"""
import os
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)
from analiza_vcd import leer_vcd  # noqa: E402

CAP = os.path.join(AQUI, "capturas")
SAL = os.path.join(AQUI, "figuras")
TINTA, GRIS, ROJO = "#1a1a1a", "#666", "#c62828"
W, IZQ, DER, FILA = 1000, 190, 30, 46


def captura(nombre):
    for ext in (".vcd.gz", ".vcd"):
        ruta = os.path.join(CAP, nombre + ext)
        if os.path.exists(ruta):
            return leer_vcd(ruta)
    raise SystemExit(f"falta la captura {nombre}")


def altos(ini, ev, c, fin):
    """Intervalos [sube, baja] del canal c."""
    out, t0 = [], (0.0 if ini[c] else None)
    for t, v in ev[c]:
        if v and t0 is None:
            t0 = t
        elif not v and t0 is not None:
            out.append((t0, t))
            t0 = None
    if t0 is not None:
        out.append((t0, fin))
    return out


def texto(x, y, s, tam=13, color=TINTA, ancla="start", peso="400"):
    return (f'<text x="{x:.1f}" y="{y:.1f}" font-size="{tam}" fill="{color}" '
            f'text-anchor="{ancla}" font-weight="{peso}">{s}</text>')


def panel(y, titulo, cap, canales, t0, t1, marca, etiqueta, paso, unidad):
    """Un panel: titulo, senales, la marca [a, b] en rojo y el eje de tiempo."""
    _, ini, ev, _, fin = cap
    esc = {"us": 1e6, "ms": 1e3}[unidad]
    ancho = W - IZQ - DER
    px = lambda t: IZQ + (t - t0) / (t1 - t0) * ancho
    o = [texto(14, y + 18, titulo, 15, peso="700")]
    y += 34
    base = y + FILA * len(canales)
    a, b = marca
    o.append(f'<rect x="{px(a):.1f}" y="{y}" width="{max(px(b) - px(a), 1.5):.1f}" '
             f'height="{base - y}" fill="{ROJO}" opacity="0.10"/>')
    for k, (c, nombre, nota, color) in enumerate(canales):
        bajo, alto = y + FILA * k + 36, y + FILA * k + 12
        o.append(texto(14, bajo - 10, nombre, 13, peso="700"))
        o.append(texto(14, bajo + 4, nota, 11, GRIS))
        nivel = ini[c]
        for t, v in ev[c]:
            if t > t0:
                break
            nivel = v
        d = [f"M{px(t0):.2f} {alto if nivel else bajo}"]
        for t, v in ev[c]:
            if t0 < t < t1:
                d.append(f"H{px(t):.2f}V{alto if v else bajo}")
        d.append(f"H{px(t1):.2f}")
        o.append(f'<path d="{"".join(d)}" fill="none" stroke="{color}" stroke-width="1.8"/>')
    for t in (a, b):
        o.append(f'<line x1="{px(t):.1f}" y1="{y}" x2="{px(t):.1f}" y2="{base + 4}" '
                 f'stroke="{ROJO}" stroke-dasharray="4 3"/>')
    o.append(f'<line x1="{IZQ}" y1="{base + 4}" x2="{W - DER}" y2="{base + 4}" stroke="#999"/>')
    n = int((t0 - a) * esc // paso)
    while a + n * paso / esc <= t1:
        t = a + n * paso / esc
        if t >= t0:
            o.append(f'<line x1="{px(t):.1f}" y1="{base + 4}" x2="{px(t):.1f}" y2="{base + 9}" stroke="#999"/>')
            o.append(texto(px(t), base + 23, f"{n * paso:g}", 11, GRIS, "middle"))
        n += 1
    o.append(texto(14, base + 23, f"time ({unidad.replace('us', 'µs')})", 11, GRIS))
    o.append(texto(min(max((px(a) + px(b)) / 2, IZQ + 170), W - DER - 170), base + 44, etiqueta, 14, ROJO, "middle", "700"))
    return o, base + 58


def guardar(nombre, partes, alto):
    os.makedirs(SAL, exist_ok=True)
    svg = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {alto:.0f}" width="{W}" '
           f'font-family="Segoe UI, Helvetica, Arial, sans-serif">'
           f'<rect width="{W}" height="{alto:.0f}" fill="#ffffff"/>' + "\n".join(partes) + "</svg>\n")
    with open(os.path.join(SAL, nombre), "w", encoding="utf-8", newline="\n") as f:
        f.write(svg)


# ---- el paro mas lento ------------------------------------------------------
peor = None
total = 0
for nombre in ("c2_paro", "c2_paro_b", "c2_paro_c"):
    cap = captura(nombre)
    _, ini, ev, _, fin = cap
    suben = [t for t, v in ev[1] if v]
    vistos = set()
    for t in (t for t, v in ev[0] if not v):
        # EN sube justo despues: el motor tenia corriente (los rebotes no cuentan)
        en = next((u for u in suben if t <= u < t + 0.005), None)
        if en is None or en in vistos:
            continue
        vistos.add(en)
        total += 1
        if peor is None or en - t > peor[1] - peor[0]:
            peor = (t, en, nombre, cap)
a, b, nombre, cap = peor
p, h = panel(8, f"Slowest of {total} stops with the real button ({nombre}.vcd.gz, t = {a:.3f} s)", cap,
             [(0, "S1", "falls when pressed", "#37474f"), (1, "EN", "high = no current", ROJO),
              (2, "STEP", "one pulse per step", "#1565c0")],
             a - 2.2e-3, a + 0.8e-3, (a, b), f"S1 to EN: {(b - a) * 1e6:.1f} µs (deadline 5000 µs)", 500, "us")
guardar("fig-paro.svg", p, h)
print(f"paro: {total} validos, peor {(b - a) * 1e6:.1f} us en {nombre}, t = {a:.4f} s")

# ---- inversion: sem contra mutex ---------------------------------------------
cap = captura("c4_inversion")
_, ini, ev, _, fin = cap
dosif = altos(ini, ev, 4, fin)
# Con mutex ninguna seccion (D6) pasa de 8 ms: las fases se separan por ahi.
largas = [(x, y) for x, y in altos(ini, ev, 6, fin) if y - x > 8e-3]
sem_t = [x for x, _ in largas]
en_sem = lambda t: any(abs(t - u) < 0.4 for u in sem_t)
# En 5 de los 45 trabajos largos expropiaron al dueno entre tomar el semaforo y
# subir D6: ahi el pin llega tarde. Para la figura, el mas largo con D6 ya arriba.
peor_sem = max(b - a for a, b in dosif if en_sem(a))
sem = max((d for d in dosif if any(x < d[0] < y for x, y in largas)), key=lambda d: d[1] - d[0])
mut = max((d for d in dosif if not en_sem(d[0])), key=lambda d: d[1] - d[0])
can = [(4, "feeder, prio 4", "high = job in progress", "#1565c0"),
       (7, "load, prio 7", "never uses the lock", "#8d6e63"),
       (6, "lock", "high = someone holds it", "#2e7d32")]
partes, y = [], 8
for (a, b), t in ((sem, "k_sem: the load runs while the feeder waits for the lock"),
                  (mut, "k_mutex: the holder inherits priority 4 and the load has to wait")):
    veredicto = "misses its 10 ms deadline" if b - a > 10e-3 else "meets its 10 ms deadline"
    p, y = panel(y, t, cap, can, a - 4e-3, a + 34e-3, (a, b),
                 f"feeder job: {(b - a) * 1e3:.2f} ms, {veredicto}", 5, "ms")
    partes += p
    y += 10
guardar("fig-inversion.svg", partes, y)
print(f"inversion: sem {(sem[1] - sem[0]) * 1e3:.3f} ms (peor de la captura {peor_sem * 1e3:.3f}), mutex {(mut[1] - mut[0]) * 1e3:.3f} ms")
