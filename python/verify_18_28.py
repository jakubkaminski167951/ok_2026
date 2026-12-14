#!/usr/bin/env python3
"""
Weryfikacja i deduplikacja grafow znalezionych przez metaheurystyki (n=18, k=28).

Wejscie:
  --raw    plik .g6 ze wszystkimi kandydatami (polaczone wyjscia SA i VNS),
  --canon  ten sam plik po przejsciu przez `labelg -q` (postacie kanoniczne nauty,
           kolejnosc wierszy taka sama jak w --raw).

Dla kazdej klasy izomorfizmu (ta sama postac kanoniczna) sprawdzane jest dokladnie:
  * liczba wierzcholkow i krawedzi, brak petli (graph6 nie pozwala na petle),
  * spojnosc (BFS),
  * calkowitosc widma - dwa niezalezne certyfikaty w arytmetyce dokladnej:
      1) wielomian charakterystyczny (algorytm Berkowitza, bez dzielen, na liczbach
         calkowitych Pythona) jest rowny iloczynowi czynnikow liniowych (x - lambda)^m;
         pierwiastki calkowite szukane dzieleniem Hornera po dzielnikach wyrazu wolnego,
      2) dla kazdego lambda z widma: n - rank(A - lambda*I) = m, rzad liczony
         eliminacja Bareissa na liczbach calkowitych Pythona (bez przepelnien),
  * slady: sum lambda = 0, sum lambda^2 = 2k, sum lambda^3 = 6 * (liczba trojkatow).
Dodatkowo sprawdzane jest, ze graf oryginalny i jego postac kanoniczna maja ten
sam wielomian charakterystyczny (kontrola poprawnosci kanonizacji).

Nie wymaga zadnych bibliotek zewnetrznych (tylko biblioteka standardowa Pythona).
"""

import argparse
import sys
from collections import Counter, OrderedDict



def decode_graph6(line):
    s = line.strip()
    if s.startswith(">>graph6<<"):
        s = s[10:]
    n = ord(s[0]) - 63
    if not (1 <= n <= 62):
        raise ValueError("obslugiwane sa tylko grafy n <= 62: " + s)
    bits = []
    for ch in s[1:]:
        v = ord(ch) - 63
        if not (0 <= v <= 63):
            raise ValueError("niepoprawny znak graph6: " + s)
        bits.extend((v >> (5 - b)) & 1 for b in range(6))
    need = n * (n - 1) // 2
    if len(bits) < need:
        raise ValueError("za krotki zapis graph6: " + s)
    adj = [[0] * n for _ in range(n)]
    idx = 0
    for j in range(1, n):
        for i in range(j):
            if bits[idx]:
                adj[i][j] = adj[j][i] = 1
            idx += 1
    return adj


def is_connected(adj):
    n = len(adj)
    seen = {0}
    stack = [0]
    while stack:
        u = stack.pop()
        for v in range(n):
            if adj[u][v] and v not in seen:
                seen.add(v)
                stack.append(v)
    return len(seen) == n


def diameter(adj):
    n = len(adj)
    best = 0
    for s in range(n):
        dist = [-1] * n
        dist[s] = 0
        q = [s]
        for u in q:
            for v in range(n):
                if adj[u][v] and dist[v] < 0:
                    dist[v] = dist[u] + 1
                    q.append(v)
        best = max(best, max(dist))
    return best


def is_bipartite(adj):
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
                        return False
    return True


def triangles(adj):
    n = len(adj)
    t = 0
    for a in range(n):
        for b in range(a + 1, n):
            if adj[a][b]:
                for c in range(b + 1, n):
                    if adj[a][c] and adj[b][c]:
                        t += 1
    return t


def bareiss_rank(M):
    """Dokladny rzad macierzy calkowitej (eliminacja Bareissa, liczby calkowite Pythona)."""
    M = [row[:] for row in M]
    rows, cols = len(M), len(M[0])
    rank = 0
    prev = 1
    for c in range(cols):
        piv = None
        for r in range(rank, rows):
            if M[r][c] != 0:
                piv = r
                break
        if piv is None:
            continue
        M[rank], M[piv] = M[piv], M[rank]
        p = M[rank][c]
        for r in range(rank + 1, rows):
            for cc in range(c + 1, cols):
                num = M[r][cc] * p - M[r][c] * M[rank][cc]
                assert num % prev == 0  # wlasnosc Bareissa: dzielenie zawsze dokladne
                M[r][cc] = num // prev
            M[r][c] = 0
        prev = p
        rank += 1
        if rank == rows:
            break
    return rank


def charpoly(adj):
    """Wspolczynniki det(xI - A) od najwyzszej potegi (algorytm Berkowitza, bez dzielen)."""
    A = adj
    n = len(A)
    # wektor wspolczynnikow dla macierzy 1x1: [1, -a11]
    C = [1, -A[0][0]]
    for r in range(1, n):
        # podzial macierzy wiodacej (r+1)x(r+1): [[A_r, S],[R, a]]
        R = A[r][:r]
        S = [A[i][r] for i in range(r)]
        a = A[r][r]
        Ar = [row[:r] for row in A[:r]]
        # kolumna Toeplitza: 1, -a, -R S, -R A S, -R A^2 S, ...
        col = [1, -a]
        v = S[:]
        for _ in range(r):
            col.append(-sum(R[i] * v[i] for i in range(r)))
            v = [sum(Ar[i][j] * v[j] for j in range(r)) for i in range(r)]
        # mnozenie dolnotrojkatnej macierzy Toeplitza (r+2)x(r+1) przez C
        newC = []
        for i in range(r + 2):
            newC.append(sum(col[i - j] * C[j] for j in range(min(i, r) + 1) if i - j < len(col)))
        C = newC
    return C


def poly_div_root(coeffs, lam):
    """Dzielenie Hornera przez (x - lam); zwraca (iloraz, reszta)."""
    out = [coeffs[0]]
    for c in coeffs[1:]:
        out.append(c + lam * out[-1])
    return out[:-1], out[-1]


def integer_spectrum_from_poly(coeffs):
    """Zwraca (Counter pierwiastkow calkowitych z krotnosciami, czy rozklad pelny)."""
    spec = Counter()
    p = coeffs[:]
    while len(p) > 1 and p[-1] == 0:      # pierwiastek 0
        p = p[:-1]
        spec[0] += 1
    changed = True
    while len(p) > 1 and changed:
        changed = False
        c0 = abs(p[-1])
        divisors = [d for d in range(1, c0 + 1) if c0 % d == 0] if c0 <= 10**7 else []
        for d in divisors:
            for lam in (d, -d):
                q, rem = poly_div_root(p, lam)
                if rem == 0:
                    p = q
                    spec[lam] += 1
                    changed = True
                    break
            if changed:
                break
    return spec, len(p) == 1


def poly_str(spec):
    parts = []
    for lam in sorted(spec, reverse=True):
        base = "x" if lam == 0 else (f"(x - {lam})" if lam > 0 else f"(x + {-lam})")
        parts.append(base + (f"^{spec[lam]}" if spec[lam] > 1 else ""))
    return " * ".join(parts)


def exact_check(adj, n_req, k_req):
    n = len(adj)
    k = sum(map(sum, adj)) // 2
    res = OrderedDict()
    res["n"] = n
    res["k"] = k
    res["no_loops"] = all(adj[i][i] == 0 for i in range(n))
    res["connected"] = is_connected(adj)

    poly = charpoly(adj)
    spectrum, full = integer_spectrum_from_poly(poly)
    cert_poly = full and sum(spectrum.values()) == n

    cert_rank = True
    for lam, m in spectrum.items():
        M = [[adj[i][j] - (lam if i == j else 0) for j in range(n)] for i in range(n)]
        if n - bareiss_rank(M) != m:
            cert_rank = False
    cert_rank = cert_rank and sum(spectrum.values()) == n

    t = triangles(adj)
    tr1 = sum(l * m for l, m in spectrum.items())
    tr2 = sum(l * l * m for l, m in spectrum.items())
    tr3 = sum(l ** 3 * m for l, m in spectrum.items())
    res["cert_charpoly"] = cert_poly
    res["cert_rank"] = cert_rank
    res["traces_ok"] = (tr1 == 0 and tr2 == 2 * k and tr3 == 6 * t)
    res["spectrum"] = sorted(spectrum.elements(), reverse=True)
    res["triangles"] = t
    res["degrees"] = sorted((sum(r) for r in adj), reverse=True)
    res["diameter"] = diameter(adj) if res["connected"] else -1
    res["bipartite"] = is_bipartite(adj)
    res["charpoly"] = poly_str(spectrum) if cert_poly else str(poly)
    res["ok"] = (n == n_req and k == k_req and res["no_loops"] and res["connected"]
                 and cert_poly and cert_rank and res["traces_ok"])
    return res, poly


def spectrum_str(spec):
    c = Counter(spec)
    return ", ".join(f"{l}^{c[l]}" if c[l] > 1 else f"{l}" for l in sorted(c, reverse=True))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--raw", required=True)
    ap.add_argument("--canon", required=True)
    ap.add_argument("--n", type=int, default=18)
    ap.add_argument("--k", type=int, default=28)
    ap.add_argument("--unique-out", required=True, help="plik .g6 z unikalnymi, zweryfikowanymi grafami")
    ap.add_argument("--report", required=True, help="raport tekstowy")
    args = ap.parse_args()

    read = lambda p: [ln.strip() for ln in open(p, encoding="ascii") if ln.strip() and not ln.startswith(">")]
    raw = read(args.raw)
    canon = read(args.canon)
    if len(raw) != len(canon):
        sys.exit(f"Rozna liczba wierszy: raw={len(raw)}, canon={len(canon)}")

    classes = OrderedDict()
    for r, c in zip(raw, canon):
        classes.setdefault(c, []).append(r)

    lines = []
    out = lambda s="": (lines.append(s), print(s))
    out(f"Kandydaci (zapisy graph6 z SA i VNS, roznie etykietowane): {len(raw)}")
    out(f"Klasy izomorfizmu (rozne postacie kanoniczne labelg): {len(classes)}")
    out(f"Usuniete duplikaty izomorficzne: {len(raw) - len(classes)}")
    out()

    all_ok = True
    unique = []
    for idx, (c, members) in enumerate(classes.items(), start=1):
        adj_c = decode_graph6(c)
        res, poly_c = exact_check(adj_c, args.n, args.k)
        # kontrola kanonizacji: oryginal ma ten sam wielomian charakterystyczny
        adj_r = decode_graph6(members[0])
        same_poly = charpoly(adj_r) == poly_c
        raw_ok = all(exact_check(decode_graph6(m), args.n, args.k)[0]["ok"] for m in members[:3])
        ok = res["ok"] and same_poly and raw_ok
        all_ok &= ok
        if ok:
            unique.append(c)
        out(f"[{idx}] {c}   {'OK' if ok else 'BLAD'}")
        out(f"    n={res['n']}, k={res['k']}, spojny={res['connected']}, petle={not res['no_loops']}")
        out(f"    widmo: [{spectrum_str(res['spectrum'])}]")
        out(f"    ciag stopni: {res['degrees']}")
        out(f"    trojkaty={res['triangles']}, srednica={res['diameter']}, dwudzielny={res['bipartite']}")
        out(f"    certyfikat wielomianu={res['cert_charpoly']}, certyfikat rzedow={res['cert_rank']}, "
            f"slady={res['traces_ok']}, zgodnosc z oryginalem={same_poly}")
        out(f"    chi(x) = {res['charpoly']}")
        out(f"    liczba zapisow w tej klasie: {len(members)} (np. {members[0]})")
        out()

    with open(args.unique_out, "w", encoding="ascii", newline="\n") as f:
        for c in unique:
            f.write(c + "\n")
    out(f"WYNIK: {len(unique)} nieizomorficznych spojnych grafow calkowitych (n={args.n}, k={args.k}), "
        f"wszystkie poprawne: {all_ok}")
    with open(args.report, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    sys.exit(0 if all_ok else 1)


if __name__ == "__main__":
    main()
