#pragma once

#include "graph_bit.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <vector>

struct SpectrumResult {
    double l1_energy = 0.0;   // sum |lambda_i - round(lambda_i)|
    double l2_energy = 0.0;   // sum (lambda_i - round(lambda_i))^2
    std::array<double, 32> evals{};
    int n = 0;
};

// Szybkie wyznaczanie wszystkich wartosci wlasnych macierzy symetrycznej n x n
// (Householder tridiagonalization + implicit QL shift, bez alokacji na stercie).
inline void symmetric_eigenvalues(const GraphBit& G, std::array<double, 32>& out_evals) {
    const int n = G.n;
    double a[32][32];
    double d[32];
    double e[32];

    for (int i = 0; i < n; ++i) {
        uint32_t mask = G.adj[i];
        for (int j = 0; j < n; ++j) {
            a[i][j] = ((mask >> j) & 1u) ? 1.0 : 0.0;
        }
    }

    // 1. Redukcja Householdera do postaci trojprzekatniowej (bez akumulacji wektorow wlasnych)
    for (int i = n - 1; i > 0; --i) {
        int l = i - 1;
        double h = 0.0;
        double scale = 0.0;
        if (l > 0) {
            for (int k = 0; k <= l; ++k) {
                scale += std::abs(a[i][k]);
            }
            if (scale == 0.0) {
                e[i] = a[i][l];
            } else {
                for (int k = 0; k <= l; ++k) {
                    a[i][k] /= scale;
                    h += a[i][k] * a[i][k];
                }
                double f = a[i][l];
                double g = (f >= 0.0) ? -std::sqrt(h) : std::sqrt(h);
                e[i] = scale * g;
                h -= f * g;
                a[i][l] = f - g;
                f = 0.0;
                for (int j = 0; j <= l; ++j) {
                    g = 0.0;
                    for (int k = 0; k <= j; ++k) {
                        g += a[j][k] * a[i][k];
                    }
                    for (int k = j + 1; k <= l; ++k) {
                        g += a[k][j] * a[i][k];
                    }
                    e[j] = g / h;
                    f += e[j] * a[i][j];
                }
                double hh = f / (h + h);
                for (int j = 0; j <= l; ++j) {
                    f = a[i][j];
                    e[j] = g = e[j] - hh * f;
                    for (int k = 0; k <= j; ++k) {
                        a[j][k] -= (f * e[k] + g * a[i][k]);
                    }
                }
            }
        } else {
            e[i] = a[i][l];
        }
        d[i] = h;
    }
    d[0] = 0.0;
    e[0] = 0.0;
    for (int i = 0; i < n; ++i) {
        d[i] = a[i][i];
    }

    // 2. Niejawny algorytm QL na macierzy trojprzekatniowej
    for (int i = 1; i < n; ++i) {
        e[i - 1] = e[i];
    }
    e[n - 1] = 0.0;

    auto pythag = [](double x, double y) -> double {
        double absx = std::abs(x);
        double absy = std::abs(y);
        if (absx > absy) {
            double r = absy / absx;
            return absx * std::sqrt(1.0 + r * r);
        }
        if (absy == 0.0) return 0.0;
        double r = absx / absy;
        return absy * std::sqrt(1.0 + r * r);
    };

    for (int l = 0; l < n; ++l) {
        int iter = 0;
        int m;
        do {
            for (m = l; m < n - 1; ++m) {
                double dd = std::abs(d[m]) + std::abs(d[m + 1]);
                if (std::abs(e[m]) <= 1e-15 * dd || (dd == 0.0 && std::abs(e[m]) <= 1e-15)) {
                    break;
                }
            }
            if (m != l) {
                if (iter++ >= 60) break;
                double g = (d[l + 1] - d[l]) / (2.0 * e[l]);
                double r = pythag(g, 1.0);
                g = d[m] - d[l] + e[l] / (g + ((g >= 0.0) ? std::abs(r) : -std::abs(r)));
                double s = 1.0;
                double c = 1.0;
                double p = 0.0;
                int i;
                for (i = m - 1; i >= l; --i) {
                    double f = s * e[i];
                    double b = c * e[i];
                    e[i + 1] = (r = pythag(f, g));
                    if (r == 0.0) {
                        d[i + 1] -= p;
                        e[m] = 0.0;
                        break;
                    }
                    s = f / r;
                    c = g / r;
                    g = d[i + 1] - p;
                    r = (d[i] - g) * s + 2.0 * c * b;
                    d[i + 1] = g + (p = s * r);
                    g = c * r - b;
                }
                if (r == 0.0 && i >= l) continue;
                d[l] -= p;
                e[l] = g;
                e[m] = 0.0;
            }
        } while (m != l);
    }

    for (int i = 0; i < n; ++i) {
        out_evals[i] = d[i];
    }
    std::sort(out_evals.begin(), out_evals.begin() + n, std::greater<double>());
}

inline SpectrumResult evaluate_spectrum(const GraphBit& G) {
    SpectrumResult res;
    res.n = G.n;
    symmetric_eigenvalues(G, res.evals);
    double l1 = 0.0;
    double l2 = 0.0;
    for (int i = 0; i < G.n; ++i) {
        double v = res.evals[i];
        double diff = v - std::round(v);
        l1 += std::abs(diff);
        l2 += diff * diff;
    }
    res.l1_energy = l1;
    res.l2_energy = l2;
    return res;
}

// Dokladna eliminacja Bareissa nad Q w arytmetyce __int128 do wyznaczenia rzedu (A - lambda * I).
// Bezpieczna bez przepelnien dla n <= 25 (ograniczenie Hadamarda < 10^25 << 1.7*10^38).
inline int exact_rank_shifted(const GraphBit& G, int lambda) {
    const int n = G.n;
    __int128 M[32][32];
    for (int i = 0; i < n; ++i) {
        for (int j = 0; j < n; ++j) {
            int val = G.has_edge(i, j) ? 1 : 0;
            if (i == j) val -= lambda;
            M[i][j] = static_cast<__int128>(val);
        }
    }

    __int128 prev_pivot = 1;
    int rank = 0;
    for (int p = 0; p < n; ++p) {
        int piv_r = -1;
        int piv_c = -1;
        for (int i = p; i < n && piv_r == -1; ++i) {
            for (int j = p; j < n; ++j) {
                if (M[i][j] != 0) {
                    piv_r = i;
                    piv_c = j;
                    break;
                }
            }
        }
        if (piv_r == -1) break;

        if (piv_r != p) {
            for (int j = p; j < n; ++j) std::swap(M[p][j], M[piv_r][j]);
        }
        if (piv_c != p) {
            for (int i = 0; i < n; ++i) std::swap(M[i][p], M[i][piv_c]);
        }

        __int128 piv = M[p][p];
        for (int i = p + 1; i < n; ++i) {
            for (int j = p + 1; j < n; ++j) {
                __int128 num = M[i][j] * piv - M[i][p] * M[p][j];
                M[i][j] = num / prev_pivot;
            }
            M[i][p] = 0;
        }
        prev_pivot = piv;
        ++rank;
    }
    return rank;
}

inline bool verify_exact_integral(const GraphBit& G, const SpectrumResult& spec, std::vector<int>& out_int_evals) {
    if (spec.l1_energy >= 1e-5) return false;
    const int n = G.n;
    out_int_evals.resize(n);

    int trace_sum = 0;
    long long sq_sum = 0;
    std::map<int, int, std::greater<int>> mults;
    for (int i = 0; i < n; ++i) {
        int r = static_cast<int>(std::llround(spec.evals[i]));
        if (std::abs(spec.evals[i] - static_cast<double>(r)) > 1e-5) return false;
        out_int_evals[i] = r;
        trace_sum += r;
        sq_sum += 1LL * r * r;
        mults[r]++;
    }

    // Podstawowe niezmienniki spektralne: Tr(A) = 0 oraz Tr(A^2) = 2k
    if (trace_sum != 0) return false;
    if (sq_sum != 2LL * G.count_edges()) return false;

    if (n <= 25) {
        int total_nullity = 0;
        for (const auto& [val, expected_mult] : mults) {
            int rank = exact_rank_shifted(G, val);
            int nullity = n - rank;
            if (nullity != expected_mult) return false;
            total_nullity += nullity;
        }
        return total_nullity == n;
    }

    // Dla n > 25 ostrzejszy prog numeryczny
    return spec.l1_energy < 1e-9;
}
