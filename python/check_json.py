#!/usr/bin/env python3
"""
Sprawdza instancje zapisane w JSON (dane testowe albo wyjscie bin/generator).

Kazda instancja ma albo "graph6", albo "n" i liste "krawedzie" (pary wierzcholkow
numerowanych od 0). Dla kazdej liczony jest dokladnie (verify_18_28.exact_check):
spojnosc, widmo z wielomianu charakterystycznego i krotnosci z rzedow.
Jesli instancja ma pola "oczekiwany_wynik" / "oczekiwane_widmo", wynik jest
z nimi porownywany; kod wyjscia 1 oznacza niezgodnosc.

Uzycie: python check_json.py data/instancje_testowe.json
"""

import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from verify_18_28 import decode_graph6, exact_check, spectrum_str  # noqa: E402


def to_adj(inst, n_default):
    if "graph6" in inst and "krawedzie" not in inst:
        return decode_graph6(inst["graph6"])
    n = inst.get("n", n_default)
    adj = [[0] * n for _ in range(n)]
    for u, v in inst["krawedzie"]:
        if u == v or adj[u][v]:
            raise ValueError(f"petla albo krawedz wielokrotna: {u}-{v}")
        adj[u][v] = adj[v][u] = 1
    return adj


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    sys.stdout.reconfigure(encoding="utf-8")
    data = json.load(open(sys.argv[1], encoding="utf-8"))
    bad = 0
    for i, inst in enumerate(data["instancje"], start=1):
        adj = to_adj(inst, data.get("n"))
        n = len(adj)
        k = sum(map(sum, adj)) // 2
        res, _ = exact_check(adj, n, k)
        ok = res["ok"]
        verdict = "spojny calkowity" if ok else ("niespojny" if not res["connected"] else "niecalkowity")
        line = f"[{i}] {inst.get('nazwa', inst.get('graph6', ''))}: n={n}, k={k}, {verdict}"
        if res["cert_charpoly"]:
            line += f", widmo [{spectrum_str(res['spectrum'])}]"
        zgodne = True
        if "oczekiwany_wynik" in inst and inst["oczekiwany_wynik"] != ok:
            zgodne = False
        if "oczekiwane_widmo" in inst and sorted(inst["oczekiwane_widmo"], reverse=True) != res["spectrum"]:
            zgodne = False
        if "oczekiwany_wynik" in inst or "oczekiwane_widmo" in inst:
            line += "  -> zgodne z oczekiwanym" if zgodne else "  -> NIEZGODNE"
        bad += not zgodne
        print(line)
    print(f"Instancji: {len(data['instancje'])}, niezgodnych: {bad}")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
