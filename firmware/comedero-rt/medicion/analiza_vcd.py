"""Estadisticas por canal de un VCD de PulseView (tambien .vcd.gz) o de un
digital.csv de Logic 2 (una fila por cambio).

  python medicion/analiza_vcd.py medicion/capturas/c1_tareas.vcd.gz [--paro]
  (--paro: R del paro, D0 baja -> D1 sube, y grupos de rebotes de S1)
  (--watchdog: de la interfaz colgada, D5 sube y no baja, al ultimo pulso del
   display, D3, antes del reinicio; protocolo §6)
"""
import csv
import os
import sys

NOMBRES = {0: "S1 (PA1)", 1: "EN (PC8)", 2: "STEP (PB10)", 3: "display (PB2)",
           4: "dosif (PB15)", 5: "interfaz (PB14)", 6: "cerrojo (PB13)", 7: "carga (PC4)"}


def leer(path):
    with open(path, newline="") as f:
        r = csv.reader(f)
        head = next(r)
        cols = {}
        for i, h in enumerate(head[1:], 1):
            num = int("".join(ch for ch in h if ch.isdigit()))
            cols[num] = i
        filas = [(float(x[0]), [int(x[cols[c]]) for c in sorted(cols)]) for x in r if x]
    return sorted(cols), filas


def flancos(chans, filas):
    """{canal: [(t, nivel_nuevo)]} y nivel inicial."""
    ini = dict(zip(chans, filas[0][1]))
    ev = {c: [] for c in chans}
    prev = filas[0][1]
    for t, v in filas[1:]:
        for k, c in enumerate(chans):
            if v[k] != prev[k]:
                ev[c].append((t, v[k]))
        prev = v
    return ini, ev, filas[0][0], filas[-1][0]


def st(xs):
    if not xs:
        return "-"
    xs = sorted(xs)
    m = sum(xs) / len(xs)
    return f"n={len(xs):6d}  min {xs[0]*1e6:9.2f}  med {m*1e6:9.2f}  max {xs[-1]*1e6:9.2f} us"


UNIDAD = {"s": 1.0, "ms": 1e-3, "us": 1e-6, "ns": 1e-9, "ps": 1e-12}


def leer_vcd(path):
    """VCD de PulseView: devuelve ini, ev, t_ini, t_fin como flancos()."""
    ids, ts, toks = {}, 1e-9, []
    import gzip
    abrir = gzip.open if path.lower().endswith(".gz") else open
    with abrir(path, "rt", encoding="utf-8", errors="replace") as f:
        txt = f.read()
    head, _, body = txt.partition("$enddefinitions")
    import re
    m = re.search(r"\$timescale\s+(\d+)\s*(\w+)\s+\$end", head)
    if m:
        ts = int(m.group(1)) * UNIDAD[m.group(2)]
    for m in re.finditer(r"\$var\s+\w+\s+1\s+(\S+)\s+(\S+)", head):
        num = int("".join(ch for ch in m.group(2) if ch.isdigit()))
        ids[m.group(1)] = num
    chans = sorted(ids.values())
    ini, ev = {}, {c: [] for c in chans}
    t, t0 = 0.0, None
    body = body.split("$end", 1)[1] if body.startswith(" $end") or body.startswith("$end") else body
    for tok in body.split():
        if tok.startswith("#"):
            t = int(tok[1:]) * ts
            if t0 is None:
                t0 = t
        elif tok[0] in "01" and tok[1:] in ids:
            c, v = ids[tok[1:]], int(tok[0])
            if c not in ini:
                ini[c] = v
            elif v != (ev[c][-1][1] if ev[c] else ini[c]):
                ev[c].append((t, v))
    for c in chans:
        ini.setdefault(c, 0)
    return chans, ini, ev, (t0 or 0.0), t


def main():
    d = sys.argv[1]
    if d.lower().endswith((".vcd", ".vcd.gz")):
        chans, ini, ev, t_ini, t_fin = leer_vcd(d)
        filas = [None]
    else:
        chans, filas = leer(os.path.join(d, "digital.csv"))
        ini, ev, t_ini, t_fin = flancos(chans, filas)
    print(f"{d}: {t_fin - t_ini:.3f} s, flancos: " + ", ".join(f"D{c}={len(ev[c])}" for c in chans))
    for c in chans:
        sube = [t for t, v in ev[c] if v == 1]
        baja = [t for t, v in ev[c] if v == 0]
        anchos = []
        j = 0
        for t in sube:
            while j < len(baja) and baja[j] <= t:
                j += 1
            if j < len(baja):
                anchos.append(baja[j] - t)
        periodos = [b - a for a, b in zip(sube, sube[1:])]
        print(f"\nD{c} {NOMBRES.get(c, '')}: inicial {ini[c]}, {len(sube)} subidas, {len(baja)} bajadas")
        print("   alto   :", st(anchos))
        print("   periodo:", st(periodos))
    if "--paro" in sys.argv:
        caidas = [t for t, v in ev[0] if v == 0]
        en_up = [t for t, v in ev[1] if v == 1]
        rs, usadas = [], set()
        for t in caidas:
            sig = [u for u in en_up if u >= t and u - t < 0.005]
            if sig and sig[0] not in usadas:
                usadas.add(sig[0])
                rs.append(sig[0] - t)
        print("\nparo D0 baja -> D1 sube:", st(rs))
        # rebotes: flancos de D0 en grupos separados por > 50 ms
        grupos, g = [], []
        for t, v in ev[0]:
            if g and t - g[-1][0] > 0.05:
                grupos.append(g)
                g = []
            g.append((t, v))
        if g:
            grupos.append(g)
        print(f"S1: {len(grupos)} grupos de flancos; flancos por grupo:",
              [len(x) for x in grupos][:40])
    if "--watchdog" in sys.argv:
        sube5 = [t for t, v in ev[5] if v == 1]
        baja5 = [t for t, v in ev[5] if v == 0]
        sube3 = [t for t, v in ev[3] if v == 1]
        tiempos = []
        for t in sube5:
            fin5 = next((b for b in baja5 if b > t), t_fin)
            if fin5 - t < 0.3:      # un trabajo normal de la interfaz dura < 4 ms
                continue
            ultimo = t
            for u in sube3:
                if u <= t:
                    continue
                if u - ultimo > 0.010:   # el display se callo: la placa se reinicio
                    break
                ultimo = u
            if t_fin - ultimo < 0.010:
                print(f"cuelgue en t = {t:.4f} s: la captura acaba antes del reinicio")
                continue
            tiempos.append(ultimo - t)
            print(f"cuelgue en t = {t:.4f} s, reinicio a los {(ultimo - t) * 1e3:.1f} ms (+2 ms como mucho)")
        if tiempos:
            print(f"watchdog: {len(tiempos)} disparos, peor {max(tiempos) * 1e3:.1f} ms (limite 1500)")
        else:
            print("watchdog: ningun cuelgue seguido de reinicio en esta captura")


if __name__ == "__main__":
    main()
