# Spójne grafy całkowite (n = 18, k = 28)

Projekt na Optymalizację Kombinatoryczną. Szukam spójnych grafów prostych o 18 wierzchołkach i 28 krawędziach,
w których wszystkie wartości własne macierzy sąsiedztwa są liczbami całkowitymi (grafy całkowite).

W repo są:
- dane testowe w JSON i generator losowych grafów,
- pełny przegląd dla małych n,
- algorytm zachłanny (AZ) i zachłanny ulosowiony (AZU),
- dwie metaheurystyki: symulowane wyżarzanie (SA) i VNS.

## Pomysł

Średni stopień to 56/18, więc graf nie może być regularny i trzeba przeszukiwać wszystkie spójne grafy (18, 28).
Graf zmieniam ruchem 1-move (usuwam jedną krawędź, dodaję inną) albo 2-switch, a po każdym ruchu sprawdzam spójność.

Funkcja celu to `E(G) = Σ |λᵢ − round(λᵢ)|`, czyli graf jest całkowity dokładnie wtedy, gdy E = 0.
Algorytmy minimalizują `F(G) = E(G) + 0,15 · Σ √|λᵢ − round(λᵢ)|`, bo dodatkowy składnik lepiej prowadzi
w pobliżu zera. Widmo liczę własną implementacją (Householder + QL). Każdy znaleziony graf sprawdzam
jeszcze dokładnie, na liczbach całkowitych.

## Programy

| Program | Co robi |
|---|---|
| `bin/generator` | losowe spójne grafy (n, k), zapis do JSON albo graph6 |
| `bin/brute_force` | pełny przegląd wszystkich grafów (n, k), dla n ≤ 9 |
| `bin/greedy --rcl 1` | AZ: zawsze dokłada krawędź z najmniejszym F |
| `bin/greedy --rcl 3` | AZU: losuje spośród 3 najlepszych krawędzi, wiele powtórzeń |
| `bin/metaheuristics --algo sa` | SA: T₀ = 0,18, chłodzenie α = 0,99985 do 0,0002, ponowne grzanie i restarty |
| `bin/metaheuristics --algo vns` | VNS: wstrząs k losowymi ruchami (k = 1..8) i przeszukiwanie lokalne |
| `python/check_json.py` | sprawdza instancje z pliku JSON |
| `python/verify_18_28.py` | dokładna weryfikacja i usuwanie duplikatów |
| `python/draw_graphs.py` | rysunki grafów do katalogu `rysunki/` |

## Katalogi

```text
src/       kod C++ (graf, widmo, generator, pełny przegląd, AZ/AZU, SA/VNS)
python/    weryfikacja, sprawdzanie JSON, rysunki
data/      instancje_testowe.json
scripts/   skrypty do eksperymentów i testów
bin/       skompilowane programy, w bin/nauty/ programy z pakietu nauty
results/   wyniki: 18_28/ (SA, VNS), 18_28_greedy/ (AZ, AZU), test_10_20/ (testy)
rysunki/   rysunki znalezionych grafów
```

## Kompilacja i testy

Linux albo WSL:

```bash
bash scripts/setup_nauty.sh   # tylko jeśli bin/nauty/ nie działa
make
make test
```

Testy robię na grafach (10, 20), dla których znam pełny wynik z `geng`. Sprawdzam też pełny przegląd dla n = 7,
dane JSON i to, czy weryfikator odrzuca złe grafy.

## Uruchamianie

```bash
./bin/metaheuristics -n 18 -k 28 --algo vns --time 60 --threads 8 --seed 2026001 -o wynik.g6
./bin/metaheuristics -n 18 -k 28 --algo sa --time 60 --threads 8

./bin/generator -n 18 -k 28 --count 5 --seed 2026 -o dane.json
./bin/greedy -n 18 -k 28 --rcl 3 --restarts 100000000 --time 60

bash scripts/run_18_28.sh 60 8 5      # SA i VNS, 5 przebiegów po 60 s
bash scripts/run_greedy_18_28.sh 60 8 5 3
bash scripts/dedup_18_28.sh           # usuwanie duplikatów i weryfikacja
```

Pozostałe opcje pokazuje `./bin/metaheuristics --help`.

## Wyniki

Każdy algorytm uruchomiłem 5 razy po 60 s na 8 wątkach (ziarna 2026001–2026005):

| Algorytm | Najlepsze E | Przebiegi z trafieniem | Różne grafy całkowite |
|---|---|---|---|
| AZ | 1,0732 | 0/1 | 0 |
| AZU | 0,3547 | 0/5 | 0 |
| SA | 0 | 1/5 | 1 |
| VNS | 0 | 5/5 | 6 |

Po usunięciu duplikatów (`labelg`) zostało 7 różnych grafów. Pięć z nich jest w
[`results/18_28/integral_18_28.g6`](results/18_28/integral_18_28.g6), a wszystkie siedem w
`results/18_28/integral_18_28_wszystkie7.g6`.

| Nr | graph6 | Widmo | Algorytm |
|---|---|---|---|
| 1 | `Q??GC@?????k???E_BXCcCacHd_` | 4, 3, 2, 1³, 0⁵, −1³, −2³, −3 | SA |
| 2 | `Q?????????_B?EGHAC[U?PoCKeW` | 4, 3, 2, 1³, 0⁵, −1³, −2³, −3 | VNS |
| 3 | `Q???@?????AAAGAA?F?KF@pROwW` | 4, 2², 1⁴, 0⁴, −1⁴, −2², −4 | VNS |
| 4 | `Q?????O@?C@??H?ECGIAC?NM]BG` | 4, 2², 1⁴, 0⁴, −1⁴, −2², −4 | VNS |
| 5 | ``Q??????????K?W?E?B?BoN`NMBO`` | 4, 2³, 0¹⁰, −2³, −4 | VNS |

Szczegóły weryfikacji są w `results/18_28/weryfikacja_18_28_zbior_koncowy.txt`. Metaheurystyki nie gwarantują,
że znajdą wszystkie takie grafy, więc to nie jest pełna lista.
