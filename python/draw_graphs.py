#!/usr/bin/env python3
"""
Rysunki grafow z pliku graph6 (PNG), np. do wstawienia na strone DokuWiki.

Uklad wierzcholkow: odleglosci grafowe (BFS) -> klasyczne MDS -> poprawki
metoda SMACOF (minimalizacja stresu), czyli "graf rozlozony wg odleglosci".
Grafy dwudzielne: wierzcholki pokolorowane wg klas podzialu.
Grafy z trojkatami: krawedzie lezace na trojkatach wyroznione kolorem.

Wymaga numpy i matplotlib.
Uzycie: python draw_graphs.py --g6 results/18_28/integral_18_28.g6 --out rysunki
"""

import argparse
import os
import sys

import numpy as np
import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from verify_18_28 import decode_graph6, exact_check, spectrum_str  # noqa: E402


def distances(adj):
    n = len(adj)
    D = np.zeros((n, n))
    for s in range(n):
        dist = [-1] * n
        dist[s] = 0
        q = [s]
        for u in q:
            for v in range(n):
                if adj[u][v] and dist[v] < 0:
                    dist[v] = dist[u] + 1
                    q.append(v)
        D[s] = dist
    return D


def layout(adj, iters=300):
    D = distances(adj)
    n = len(D)
    J = np.eye(n) - np.ones((n, n)) / n
    B = -0.5 * J @ (D ** 2) @ J
    w, V = np.linalg.eigh(B)
    X = V[:, -2:] * np.sqrt(np.maximum(w[-2:], 1e-9))
    W = np.zeros_like(D)                          # wagi jak w Kamada-Kawai
    W[D > 0] = D[D > 0] ** -2.0
    Vm = -W.copy()
    np.fill_diagonal(Vm, W.sum(axis=1))
    Vp = np.linalg.pinv(Vm)
    for _ in range(iters):                        # SMACOF
        dX = np.linalg.norm(X[:, None, :] - X[None, :, :], axis=2)
        with np.errstate(divide="ignore", invalid="ignore"):
            Bm = np.where(dX > 1e-12, -W * D / dX, 0.0)
        np.fill_diagonal(Bm, -Bm.sum(axis=1))
        X = Vp @ Bm @ X
    # wierzcholki o tych samych odleglosciach (np. liscie przy jednym wierzcholku)
    # laduja w jednym punkcie, wiec na koniec rozsuwamy je silowo (Fruchterman-Reingold)
    rng = np.random.default_rng(18)
    X = X / (np.abs(X).max() + 1e-9) + rng.normal(scale=0.02, size=X.shape)
    A = np.array(adj, dtype=float)
    kk = 1.6 / np.sqrt(n)
    step = 0.05
    for _ in range(400):
        diff = X[:, None, :] - X[None, :, :]
        d = np.linalg.norm(diff, axis=2) + np.eye(n)
        rep = (kk * kk / d ** 2)[:, :, None] * diff
        att = (A * d / kk)[:, :, None] * diff
        F = (rep - att).sum(axis=1)
        L = np.linalg.norm(F, axis=1, keepdims=True) + 1e-12
        X = X + F / L * np.minimum(L, step)
        step *= 0.993
    return X


def bipartition(adj):
    n = len(adj)
    col = [-1] * n
    for s in range(n):
        if col[s] >= 0:
            continue
        col[s] = 0
        q = [s]
        for u in q:
            for v in range(n):
                if adj[u][v]:
                    if col[v] < 0:
                        col[v] = 1 - col[u]
                        q.append(v)
                    elif col[v] == col[u]:
                        return None
    return col


def draw(adj, title, path):
    n = len(adj)
    X = layout(adj)
    part = bipartition(adj)
    tri_edges = set()
    for a in range(n):
        for b in range(a + 1, n):
            if adj[a][b]:
                for c in range(b + 1, n):
                    if adj[a][c] and adj[b][c]:
                        tri_edges |= {(a, b), (a, c), (b, c)}

    fig, ax = plt.subplots(figsize=(6.4, 6.4), dpi=150)
    for u in range(n):
        for v in range(u + 1, n):
            if adj[u][v]:
                on_tri = (u, v) in tri_edges
                ax.plot(*zip(X[u], X[v]), color="#c0392b" if on_tri else "#555555",
                        linewidth=2.0 if on_tri else 1.2, zorder=1)
    if part is None:
        colors = ["#f5f5f5"] * n
    else:
        colors = ["#aed6f1" if part[v] == 0 else "#f9e79f" for v in range(n)]
    ax.scatter(X[:, 0], X[:, 1], s=420, c=colors, edgecolors="#222222", linewidths=1.2, zorder=2)
    for v in range(n):
        ax.text(X[v, 0], X[v, 1], str(v + 1), ha="center", va="center", fontsize=9, zorder=3)
    ax.set_title(title, fontsize=10)
    ax.set_aspect("equal")
    ax.axis("off")
    fig.tight_layout()
    fig.savefig(path)
    plt.close(fig)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--g6", required=True)
    ap.add_argument("--out", required=True, help="katalog na pliki PNG")
    ap.add_argument("--prefix", default="graf_18_28_")
    args = ap.parse_args()
    os.makedirs(args.out, exist_ok=True)
    lines = [ln.strip() for ln in open(args.g6, encoding="ascii") if ln.strip()]
    for i, g6 in enumerate(lines, start=1):
        adj = decode_graph6(g6)
        res, _ = exact_check(adj, len(adj), sum(map(sum, adj)) // 2)
        title = f"Graf {i}: {g6}\nwidmo: {spectrum_str(res['spectrum'])}"
        path = os.path.join(args.out, f"{args.prefix}{i}.png")
        draw(adj, title, path)
        print(path)


if __name__ == "__main__":
    main()
