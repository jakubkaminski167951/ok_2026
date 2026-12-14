// Pelny przeglad - sprawdzam po kolei wszystkie grafy (n, k), tylko dla malych n (do 9).
// Ide po wszystkich wyborach k krawedzi z n(n-1)/2 mozliwych (kolejnosc leksykograficzna),
// dla kazdego grafu sprawdzam spojnosc i licze widmo, a jak wyjdzie prawie calkowite
// to sprawdzam jeszcze dokladnie (verify_exact_integral).
// Wypisuje grafy etykietowane, izomorficzne usuwam potem labelg z nauty.
// Dla (18, 28) to by bylo C(153, 28) ~ 3,5 * 10^30 grafow, wiec tam sie nie da.
#include "graph_bit.hpp"
#include "spectrum.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    int n = 7, k = 9;
    std::string out_path;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-n" && i + 1 < argc) n = std::atoi(argv[++i]);
        else if (a == "-k" && i + 1 < argc) k = std::atoi(argv[++i]);
        else if (a == "-o" && i + 1 < argc) out_path = argv[++i];
        else {
            std::cerr << "Uzycie: " << argv[0] << " -n N -k K [-o plik.g6]   (2 <= N <= 9)\n";
            return 1;
        }
    }
    const int m = n * (n - 1) / 2;
    if (n < 2 || n > 9 || k < 0 || k > m) {
        std::cerr << "Niepoprawne parametry (pelny przeglad tylko dla n <= 9)\n";
        return 1;
    }

    std::vector<std::pair<int, int>> pairs;
    for (int u = 0; u < n; ++u)
        for (int v = u + 1; v < n; ++v) pairs.emplace_back(u, v);

    std::ofstream fout;
    if (!out_path.empty()) fout.open(out_path, std::ios::binary);
    std::ostream& out = out_path.empty() ? std::cout : fout;

    auto t0 = std::chrono::steady_clock::now();
    long long total = 0, connected = 0, integral = 0;
    std::vector<int> idx(k);
    for (int i = 0; i < k; ++i) idx[i] = i;
    std::vector<int> int_evals;
    GraphBit G;

    while (true) {
        G.init(n, k);
        for (int i = 0; i < k; ++i) G.add_edge(pairs[idx[i]].first, pairs[idx[i]].second);
        ++total;
        if (G.is_connected()) {
            ++connected;
            SpectrumResult sp = evaluate_spectrum(G);
            if (verify_exact_integral(G, sp, int_evals)) {
                ++integral;
                out << G.to_graph6() << "\n";
            }
        }
        // kolejny zestaw krawedzi
        int i = k - 1;
        while (i >= 0 && idx[i] == m - k + i) --i;
        if (i < 0) break;
        ++idx[i];
        for (int j = i + 1; j < k; ++j) idx[j] = idx[j - 1] + 1;
    }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::fprintf(stderr, "[brute_force] n=%d k=%d: grafy=%lld, spojne=%lld, calkowite (etykietowane)=%lld, czas=%.2fs\n",
                 n, k, total, connected, integral, secs);
    return 0;
}
