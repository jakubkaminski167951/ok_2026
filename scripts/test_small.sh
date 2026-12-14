#!/usr/bin/env bash
# Testy poprawnosci na malej instancji, dla ktorej znamy pelny wynik (n=10, k=20).
# 1) geng + sito_integral wylicza WSZYSTKIE spojne grafy calkowite (10,20),
# 2) SA i VNS (po 10 s) maja znalezc te same klasy izomorfizmu,
# 3) weryfikator Pythona musi odrzucic grafy niecalkowite i niespojne,
# 4) AZ i AZU nie moga zwrocic grafu spoza zbioru dokladnego,
# 5) wlasny pelny przeglad (brute_force) dla n=7 i kazdego k daje te same klasy co geng,
# 6) dane testowe JSON i wyjscie generatora sa sprawdzane przez check_json.py.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
T=results/test_10_20
mkdir -p "$T"
PY=${PY:-python3}
fail=0

./bin/nauty/geng -c 10 20:20 -q | ./bin/sito_integral > "$T/exact_geng.g6"
./bin/nauty/labelg -q "$T/exact_geng.g6" | sort > "$T/exact_canon_sorted.g6"
echo "geng: $(wc -l < "$T/exact_canon_sorted.g6") spojne grafy calkowite (10,20)"

for ALG in sa vns; do
  rm -f "$T/found_$ALG.g6"
  ./bin/metaheuristics -n 10 -k 20 --algo $ALG --time 10 --threads 4 --seed 7 --quiet -o "$T/found_$ALG.g6" > /dev/null
  ./bin/nauty/labelg -q "$T/found_$ALG.g6" | sort -u > "$T/found_${ALG}_canon.g6"
  if comm -13 "$T/exact_canon_sorted.g6" "$T/found_${ALG}_canon.g6" | grep -q .; then
    echo "BLAD: $ALG zwrocil graf spoza zbioru dokladnego"; fail=1
  fi
  echo "$ALG: znalezione klasy izomorfizmu $(wc -l < "$T/found_${ALG}_canon.g6") / $(wc -l < "$T/exact_canon_sorted.g6")"
done

for RCL in 1 3; do
  rm -f "$T/found_greedy$RCL.g6"
  ./bin/greedy -n 10 -k 20 --rcl $RCL --restarts 100000 --time 5 --seed 7 -o "$T/found_greedy$RCL.g6" > "$T/greedy$RCL.log"
  if [ -s "$T/found_greedy$RCL.g6" ]; then
    ./bin/nauty/labelg -q "$T/found_greedy$RCL.g6" | sort -u > "$T/found_greedy${RCL}_canon.g6"
  else
    : > "$T/found_greedy${RCL}_canon.g6"
  fi
  if comm -13 "$T/exact_canon_sorted.g6" "$T/found_greedy${RCL}_canon.g6" | grep -q .; then
    echo "BLAD: zachlanny (rcl=$RCL) zwrocil graf spoza zbioru dokladnego"; fail=1
  fi
  echo "$( [ $RCL -eq 1 ] && echo AZ || echo AZU ): $(grep -o 'najlepsze E=[0-9.]*' "$T/greedy$RCL.log"), klasy $(wc -l < "$T/found_greedy${RCL}_canon.g6") / $(wc -l < "$T/exact_canon_sorted.g6")"
done

bf_ok=1
for K in $(seq 6 21); do
  ./bin/brute_force -n 7 -k $K 2>/dev/null | ./bin/nauty/labelg -q 2>/dev/null | sort -u > "$T/bf7.g6"
  ./bin/nauty/geng -c 7 $K:$K -q | ./bin/sito_integral | ./bin/nauty/labelg -q 2>/dev/null | sort -u > "$T/geng7.g6"
  cmp -s "$T/bf7.g6" "$T/geng7.g6" || { echo "BLAD: brute_force n=7 k=$K rozni sie od geng"; bf_ok=0; fail=1; }
done
[ $bf_ok -eq 1 ] && echo "brute_force n=7, k=6..21: te same klasy izomorfizmu co geng dla kazdego k"

$PY python/check_json.py data/instancje_testowe.json > "$T/json_check.txt" || { echo "BLAD: dane testowe JSON"; fail=1; }
echo "dane testowe JSON: $(tail -1 "$T/json_check.txt")"
./bin/generator -n 10 -k 20 --count 3 --seed 1 -o "$T/generator.json"
$PY python/check_json.py "$T/generator.json" > /dev/null || { echo "BLAD: wyjscie generatora"; fail=1; }

# testy negatywne: 2K_5 (calkowity, ale niespojny), C_10 (niecalkowity, zle k),
# K_4 (calkowity, zle n i k), I???FB~~w (spojny graf (10,20), niecalkowity)
printf 'I~{?GKF@w\nIhCGGC@_G\nC~\nI???FB~~w\n' > "$T/negative.g6"
./bin/nauty/labelg -q "$T/negative.g6" > "$T/negative_canon.g6"
echo "Weryfikator Pythona na grafach negatywnych (oczekiwane: BLAD):"
if $PY python/verify_18_28.py --raw "$T/negative.g6" --canon "$T/negative_canon.g6" --n 10 --k 20 \
     --unique-out "$T/negative_unique.g6" --report "$T/negative_report.txt" > /dev/null; then
  echo "BLAD: weryfikator przepuscil graf niepoprawny"; fail=1
else
  echo "  odrzucone poprawnie: $(grep -c 'BLAD' "$T/negative_report.txt") z 4"
fi

[ $fail -eq 0 ] && echo "[OK] testy zaliczone" || { echo "[BLAD] testy niezaliczone"; exit 1; }
