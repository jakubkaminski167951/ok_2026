#!/usr/bin/env bash
# Krzyzowa kontrola koncowego pliku narzedziami nauty i sitem C++.
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/../results/18_28"
echo "pickg -cc1 -n18 -e28 (1 skladowa spojna, n=18, k=28): $(../../bin/nauty/pickg -q -cc1 -n18 -e28 integral_18_28.g6 | wc -l) / $(wc -l < integral_18_28.g6)"
echo "countg --cne:"; ../../bin/nauty/countg -q --cne integral_18_28.g6
echo "shortg (unikalne klasy izomorfizmu): $(../../bin/nauty/shortg -q < integral_18_28.g6 | wc -l)"
echo "sito_integral (C++, Bareiss __int128):"
../../bin/sito_integral --with-evals < integral_18_28.g6
