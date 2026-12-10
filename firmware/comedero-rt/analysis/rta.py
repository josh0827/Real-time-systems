#!/usr/bin/env python3
"""Analisis de tiempo de respuesta (RTA) del comedero RT, prioridad fija.

    R_i = J_i + w_i
    w_i = C_i + S_i + B_i + sum_{j de mas prioridad} ceil((w_i + J_j) / T_j) * C_j

  B_i  bloqueo por el cerrojo de la APP. Con mutex (herencia de prioridad) es
       la seccion critica mas larga de una tarea de menos prioridad que tambien
       lo use. Con sem (sin herencia) no hay cota: una tarea de prioridad media
       puede alargar la seccion del dueno todo lo que quiera.
       Con mutex tambien espera quien no usa el cerrojo pero queda entre el
       dueno y el techo (aqui, el supervisor): el dueno corre con la prioridad
       heredada y le pasa por delante (push-through blocking).
  S_i  tiempo que la propia tarea pasa dormida (la OLED esperando al I2C).
  J_i  latencia de liberacion del kernel (el hilo despierta un poco tarde).

Uso:
  python3 rta.py                            el conjunto medido, con mutex
  python3 rta.py --cerrojo sem              lo mismo sin herencia
  python3 rta.py --retener 6 --carga 70 7   el experimento de inversion de la consola
  python3 rta.py --set interfaz=3000        que pasaria si la interfaz tardara 3 ms
  python3 rta.py --csv analysis/taskset-ret.csv   los peores casos del RET final
"""
import argparse
import csv
import math
import os
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))


def leer(ruta):
    with open(ruta, newline="", encoding="utf-8") as f:
        filas = [l for l in f if not l.startswith("#")]
    tareas = []
    for r in csv.DictReader(filas):
        def num(k):
            v = r[k].strip()
            return None if v in ("", "____") else float(v)
        tareas.append({
            "nombre": r["nombre"], "tipo": r["tipo"], "prio": int(r["prio"]),
            "T": num("T_us"), "D": num("D_us"), "C": num("C_us"), "J": num("J_us") or 0.0,
            "S": num("S_us") or 0.0, "cerrojo": r["cerrojo"].strip() == "si",
            "sec": num("sec_us") or 0.0, "Rmed": num("R_medido_us"),
        })
    return sorted(tareas, key=lambda t: t["prio"])


def bloqueo(t, tareas, modo):
    techo = min((u["prio"] for u in tareas if u["cerrojo"]), default=math.inf)
    if not t["cerrojo"] and (modo == "sem" or t["prio"] < techo):
        return 0.0
    menores = [u["sec"] for u in tareas if u["prio"] > t["prio"] and u["cerrojo"]]
    if not menores:
        return 0.0
    return math.inf if modo == "sem" else max(menores)


def rta(t, tareas, modo):
    if t["C"] is None:
        return None, None
    B = bloqueo(t, tareas, modo)
    if math.isinf(B):
        return B, math.inf
    altas = [u for u in tareas if u["prio"] < t["prio"]]
    if any(u["C"] is None for u in altas):
        return B, None
    w = t["C"] + t["S"] + B
    while True:
        nueva = t["C"] + t["S"] + B + sum(math.ceil((w + u["J"]) / u["T"]) * u["C"] for u in altas)
        if nueva == w:
            return B, w + t["J"]
        if nueva + t["J"] > 100 * t["D"]:
            return B, math.inf
        w = nueva


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--csv", default=os.path.join(AQUI, "taskset.csv"))
    ap.add_argument("--cerrojo", choices=["mutex", "sem"], default="mutex")
    ap.add_argument("--retener", type=float, default=0.0, metavar="MS",
                    help="el reloj retiene el cerrojo MS ms (como el comando de la consola)")
    ap.add_argument("--carga", nargs=2, type=float, metavar=("PCT", "PRIO"),
                    help="carga sintetica: PCT %% de cada 10 ms en la prioridad PRIO")
    ap.add_argument("--set", action="append", default=[], metavar="TAREA=C_US")
    a = ap.parse_args()

    tareas = leer(a.csv)
    por_nombre = {t["nombre"]: t for t in tareas}
    if a.retener:
        r = por_nombre["reloj"]
        r["C"] = (r["C"] or 0.0) + a.retener * 1000.0
        r["sec"] = r["sec"] + a.retener * 1000.0
    if a.carga:
        pct, prio = a.carga
        # A igual prioridad, Zephyr no expropia: la carga cuenta como de mas prioridad.
        tareas.append({"nombre": "carga", "tipo": "blanda", "prio": int(prio) - 0.5,
                       "T": 10000.0, "D": 10000.0, "C": pct * 100.0, "J": 0.0, "S": 0.0,
                       "cerrojo": False, "sec": 0.0, "Rmed": None})
        tareas.sort(key=lambda t: t["prio"])
    for s in a.set:
        n, v = s.split("=")
        por_nombre[n]["C"] = float(v)

    U = sum(t["C"] / t["T"] for t in tareas if t["C"] is not None)
    print(f"cerrojo: {a.cerrojo}   retener: {a.retener:g} ms   carga: {a.carga or 'no'}")
    print(f"U (con los C medidos) = {U:.3f}")
    # Pruebas por utilizacion: suficientes, para RM con D = T y sin bloqueo. Aqui
    # solo orientan (D < T cuenta como densidad C/D); decide la RTA.
    dens = [t["C"] / min(t["T"], t["D"]) for t in tareas if t["C"] is not None]
    n = len(dens)
    ll = n * (2 ** (1 / n) - 1)
    hip = math.prod(d + 1 for d in dens)
    print(f"Liu y Layland, n = {n}: {sum(dens):.3f} <= {ll:.3f}  {'pasa' if sum(dens) <= ll else 'no concluye'}")
    print(f"Hiperbolica: {hip:.3f} <= 2  {'pasa' if hip <= 2 else 'no concluye'}\n")
    print(f"{'tarea':12} {'pr':>4} {'C(us)':>8} {'T(us)':>8} {'D(us)':>8} {'B(us)':>8} "
          f"{'R pred(us)':>11} {'R med(us)':>10}  veredicto")
    faltan = []
    for t in tareas:
        if t["tipo"] == "isr":
            print(f"{t['nombre']:12} {'ISR':>4} {t['C']:8.0f} {t['T']:8.0f}")
            continue
        B, R = rta(t, tareas, a.cerrojo)
        rmed = "____" if t["Rmed"] is None else f"{t['Rmed']:.0f}"
        if R is None:
            faltan.append(t["nombre"])
            print(f"{t['nombre']:12} {t['prio']:>4} {'____':>8} {t['T']:8.0f} {t['D']:8.0f} "
                  f"{'':>8} {'falta C':>11} {rmed:>10}")
            continue
        Bs = "sin cota" if math.isinf(B) else f"{B:.0f}"
        Rs = "sin cota" if math.isinf(R) else f"{R:.0f}"
        ok = (not math.isinf(R)) and R <= t["D"]
        print(f"{t['nombre']:12} {t['prio']:>4} {t['C']:8.0f} {t['T']:8.0f} {t['D']:8.0f} {Bs:>8} "
              f"{Rs:>11} {rmed:>10}  {'cumple' if ok else 'NO CUMPLE'}")
    if faltan:
        print(f"\nsin C medido (no se inventa): {', '.join(faltan)}")
    print("\nOjo: el C medido por el firmware ya incluye las ISR que interrumpieron a la tarea,")
    print("asi que la ISR de pasos se cuenta dos veces: la prediccion queda del lado pesimista.")


if __name__ == "__main__":
    sys.exit(main())
