"""Jitter de liberacion y pasos en crucero a partir de un VCD de PulseView.

  python medicion/jitter_vcd.py medicion/capturas/c1_tareas.vcd.gz

1. Periodo real de D3/D4/D5 (recta por minimos cuadrados). El MCU corre con
   HSI16 (RC interno), asi que sale ~0,11 % mas corto que el nominal.
2. Retraso de inicio de cada trabajo del display (D3) sobre su rejilla local
   (+-12 trabajos), separado segun coincida o no con el dosificador (D4, 10 ms).
3. STEP (D2): rafagas, rampa y periodo en crucero.
"""
import bisect
import collections
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analiza_vcd import leer_vcd  # noqa: E402


def subidas(ev, c):
    return [t for t, v in ev[c] if v == 1]


def main():
    chans, ini, ev, t0, t1 = leer_vcd(sys.argv[1])
    print(f"{sys.argv[1]}: {t1 - t0:.3f} s")

    for c, nom in ((3, 2000e-6), (4, 10000e-6), (5, 20000e-6)):
        up = subidas(ev, c)
        n = len(up)
        mk, mt = (n - 1) / 2, sum(up) / n
        P = sum((k - mk) * (t - mt) for k, t in enumerate(up)) / sum((k - mk) ** 2 for k in range(n))
        print(f"D{c}: periodo real {P*1e6:.3f} us (nominal {nom*1e6:.0f} us, {(P/nom-1)*1e6:+.0f} ppm)")
        if c == 3:
            P3, up3 = P, up

    r = [t - k * P3 for k, t in enumerate(up3)]
    dos = subidas(ev, 4)
    g = collections.defaultdict(list)
    for k, t in enumerate(up3):
        a, b = max(0, k - 12), min(len(up3), k + 13)
        d = (r[k] - min(r[a:b])) * 1e6
        i = bisect.bisect(dos, t)
        co = any(0 <= j < len(dos) and abs(t - dos[j]) < 300e-6 for j in (i - 1, i))
        g["con el grupo de 10 ms" if co else "solo"].append(d)
    print("\nretraso de inicio del display sobre su rejilla:")
    for key, v in g.items():
        print(f"  {key:22s} n={len(v):5d}  medio {sum(v)/len(v):6.1f} us  max {max(v):6.1f} us")

    up = subidas(ev, 2)
    if len(up) > 2:
        raf = [[up[0]]]
        for a, b in zip(up, up[1:]):
            (raf.append([b]) if b - a > 0.005 else raf[-1].append(b))
        cru = []
        for bu in raf:
            p = [(b - a) * 1e6 for a, b in zip(bu, bu[1:])]
            if p:
                m = min(p)
                cru += [x for x in p if x < m * 1.002]
        cru.sort()
        print(f"\nSTEP: {len(raf)} rafagas, {len(up)} pasos; crucero n={len(cru)}: "
              f"min {cru[0]:.2f}  med {sum(cru)/len(cru):.2f}  max {cru[-1]:.2f} us "
              f"(p-p {cru[-1]-cru[0]:.2f} us)")


if __name__ == "__main__":
    main()
