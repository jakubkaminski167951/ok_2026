#!/usr/bin/env bash
# Eksperymenty SA i VNS dla n=18, k=28.
# Uzycie: bash scripts/run_18_28.sh [czas_na_przebieg_s] [watki] [liczba_przebiegow]
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."

TIME="${1:-60}"
THREADS="${2:-8}"
RUNS="${3:-5}"
OUT=results/18_28
mkdir -p "$OUT"

for ALG in sa vns; do
  for ((r = 1; r <= RUNS; r++)); do
    SEED=$((2026000 + r))
    echo "=== $ALG przebieg $r/$RUNS (seed $SEED, ${TIME}s, $THREADS watkow) ==="
    ./bin/metaheuristics -n 18 -k 28 --algo "$ALG" --time "$TIME" --threads "$THREADS" --seed "$SEED" \
        -o "$OUT/found_${ALG}_seed${SEED}.g6" \
        --log-csv "$OUT/trace_${ALG}_seed${SEED}.csv" \
        --summary-csv "$OUT/runs_summary.csv" | tee "$OUT/log_${ALG}_seed${SEED}.txt"
  done
done
echo "[OK] Gotowe. Podsumowanie: $OUT/runs_summary.csv"
