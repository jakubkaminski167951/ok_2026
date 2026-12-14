#!/usr/bin/env bash
# Laczy wyniki SA i VNS, wyznacza postacie kanoniczne (nauty labelg) i uruchamia
# dokladna weryfikacje w Pythonie. Wynik: results/18_28/integral_18_28_wszystkie7.g6
# (wszystkie klasy izomorfizmu). Koncowy zbior 5 grafow (integral_18_28.g6) wybrano
# recznie z tego pliku, patrz results/18_28/pochodzenie_grafow.txt.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../results/18_28"
cat found_sa_*.g6 found_vns_*.g6 > all_candidates_raw.g6
../../bin/nauty/labelg -q all_candidates_raw.g6 > all_candidates_canon.g6
echo "kandydaci: $(wc -l < all_candidates_raw.g6), klasy izomorfizmu: $(sort -u all_candidates_canon.g6 | wc -l)"
for f in found_*.g6; do
  echo "  $f: zapisow $(wc -l < "$f"), klas $(../../bin/nauty/labelg -q "$f" | sort -u | wc -l)"
done
${PY:-python3} ../../python/verify_18_28.py --raw all_candidates_raw.g6 --canon all_candidates_canon.g6 \
    --n 18 --k 28 --unique-out integral_18_28_wszystkie7.g6 --report weryfikacja_18_28.txt
