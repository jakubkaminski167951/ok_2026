#!/usr/bin/env bash
# AZ (raz, deterministyczny) i AZU dla (18, 28): 5 przebiegow po CZAS sekund,
# w kazdym WATKI niezaleznych procesow (ziarno*100 + t), czyli ten sam budzet co SA/VNS.
# Uzycie: bash scripts/run_greedy_18_28.sh [CZAS=60] [WATKI=8] [PRZEBIEGI=5] [RCL=3]
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
TIME=${1:-60}; THREADS=${2:-8}; RUNS=${3:-5}; RCL=${4:-3}
OUT=results/18_28_greedy
mkdir -p "$OUT"

./bin/greedy -n 18 -k 28 --rcl 1 -o "$OUT/found_az.g6" --json "$OUT/az.json" | tee "$OUT/log_az.txt"

echo "algorytm,seed,procesy,czas_s,konstrukcje,ewaluacje,min_E,srednie_E,grafy_calkowite_zapisy" > "$OUT/azu_summary.csv"
for r in $(seq 1 "$RUNS"); do
  SEED=$((2026000 + r))
  for t in $(seq 1 "$THREADS"); do
    ./bin/greedy -n 18 -k 28 --rcl "$RCL" --restarts 100000000 --time "$TIME" --seed $((SEED * 100 + t)) \
      -o "$OUT/found_azu_${SEED}_$t.g6" --json "$OUT/azu_${SEED}_$t.json" > "$OUT/log_azu_${SEED}_$t.txt" &
  done
  wait
  python3 - "$OUT" "$SEED" "$THREADS" "$TIME" >> "$OUT/azu_summary.csv" <<'PY'
import json, sys
out, seed, th, tm = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
js = [json.load(open(f"{out}/azu_{seed}_{t}.json")) for t in range(1, th + 1)]
c = sum(j["konstrukcje"] for j in js); e = sum(j["ewaluacje"] for j in js)
mn = min(j["najlepsze_E"] for j in js); avg = sum(j["srednie_E"] * j["konstrukcje"] for j in js) / c
g = sum(len(j["grafy_calkowite"]) for j in js)
print(f"AZU,{seed},{th},{tm},{c},{e},{mn:.6f},{avg:.6f},{g}")
PY
  tail -1 "$OUT/azu_summary.csv"
done
cat "$OUT"/found_azu_*.g6 > "$OUT/found_azu_all.g6" || true
echo "AZU: zapisy grafow calkowitych: $(wc -l < "$OUT/found_azu_all.g6")"
