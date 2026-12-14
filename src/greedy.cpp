// Algorytm zachlanny (AZ) i zachlanny ulosowiony (AZU).
//
// Buduje graf w dwoch krokach, oceniam tak samo jak w SA/VNS (funkcja F):
//  1) drzewo - dokladam wierzcholki po kolei i kazdy nowy lacze z tym wierzcholkiem,
//     przy ktorym F wychodzi najmniejsze,
//  2) reszta krawedzi - dokladam k-(n-1) krawedzi, zawsze te z najmniejszym F.
// Po kroku 1 graf juz jest spojny, wiec na koncu zawsze mam spojny graf (n, k).
// Wierzcholki, ktorych jeszcze nie dodalem, daja w widmie same zera, wiec nie psuja F.
//
// AZ  (--rcl 1): wierzcholki po kolei 0..n-1, zawsze najlepsza krawedz, wynik zawsze ten sam.
// AZU (--rcl r): losowa kolejnosc wierzcholkow, krawedz losuje z r najlepszych (lista RCL),
//                powtarzam to wiele razy (--restarts albo --time).
#include "graph_bit.hpp"
#include "spectrum.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <numeric>
#include <random>
#include <set>
#include <string>
#include <vector>

// w graph6 moze trafic sie backslash, a w JSON trzeba przed nim dac drugi
static std::string json_escape(const std::string& s) {
    std::string r;
    for (char c : s) {
        if (c == '\\' || c == '"') r.push_back('\\');
        r.push_back(c);
    }
    return r;
}

static double score_F(const SpectrumResult& sp) {
    double s = 0.0;
    for (int i = 0; i < sp.n; ++i) s += std::sqrt(std::abs(sp.evals[i] - std::round(sp.evals[i])));
    return sp.l1_energy + 0.15 * s;
}

struct Cand {
    int u, v;
    double f;
};

// wybor krawedzi: przy rcl = 1 najlepsza, w innym przypadku losowa z r najlepszych
static Cand pick(std::vector<Cand>& c, int rcl, std::mt19937_64& rng) {
    std::stable_sort(c.begin(), c.end(), [](const Cand& a, const Cand& b) { return a.f < b.f; });
    int r = std::min<int>(rcl, static_cast<int>(c.size()));
    if (r <= 1) return c[0];
    std::uniform_int_distribution<int> d(0, r - 1);
    return c[d(rng)];
}

// jedna konstrukcja zachlanna, zwraca gotowy graf (n, k)
static GraphBit build_greedy(int n, int k, int rcl, std::mt19937_64& rng, long long& evals) {
    GraphBit G;
    G.init(n, k);
    std::vector<int> order(n);
    std::iota(order.begin(), order.end(), 0);
    if (rcl > 1) std::shuffle(order.begin(), order.end(), rng);

    std::vector<Cand> cand;
    // krok 1: drzewo
    for (int i = 1; i < n; ++i) {
        int v = order[i];
        cand.clear();
        for (int j = 0; j < i; ++j) {
            int u = order[j];
            G.add_edge(u, v);
            SpectrumResult sp = evaluate_spectrum(G);
            ++evals;
            cand.push_back({u, v, score_F(sp)});
            G.remove_edge(u, v);
        }
        Cand c = pick(cand, rcl, rng);
        G.add_edge(c.u, c.v);
    }
    // krok 2: reszta krawedzi
    for (int t = n - 1; t < k; ++t) {
        cand.clear();
        for (int u = 0; u < n; ++u) {
            for (int v = u + 1; v < n; ++v) {
                if (G.has_edge(u, v)) continue;
                G.add_edge(u, v);
                SpectrumResult sp = evaluate_spectrum(G);
                ++evals;
                cand.push_back({u, v, score_F(sp)});
                G.remove_edge(u, v);
            }
        }
        Cand c = pick(cand, rcl, rng);
        G.add_edge(c.u, c.v);
    }
    G.rebuild_edge_lists();
    return G;
}

static void print_help(const char* prog) {
    std::cerr << "Uzycie: " << prog << " [opcje]\n"
              << "  -n N            liczba wierzcholkow (domyslnie 18)\n"
              << "  -k K            liczba krawedzi (domyslnie 28)\n"
              << "  --rcl R         dlugosc listy RCL; 1 = zachlanny AZ (domyslnie 1)\n"
              << "  --restarts R    liczba konstrukcji dla AZU (domyslnie 1000)\n"
              << "  --time S        limit czasu w sekundach (0 = bez limitu)\n"
              << "  --seed S        ziarno (domyslnie 2026)\n"
              << "  -o PLIK         zapis znalezionych grafow calkowitych (graph6)\n"
              << "  --json PLIK     podsumowanie przebiegu w JSON\n";
}

int main(int argc, char** argv) {
    int n = 18, k = 28, rcl = 1, restarts = 1000;
    double time_limit = 0.0;
    unsigned long long seed = 2026;
    std::string out_path, json_path;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= argc) { std::cerr << "Brak wartosci dla " << name << "\n"; std::exit(1); }
            return argv[++i];
        };
        if (a == "-n") n = std::stoi(need("-n"));
        else if (a == "-k") k = std::stoi(need("-k"));
        else if (a == "--rcl") rcl = std::stoi(need("--rcl"));
        else if (a == "--restarts") restarts = std::stoi(need("--restarts"));
        else if (a == "--time") time_limit = std::stod(need("--time"));
        else if (a == "--seed") seed = std::stoull(need("--seed"));
        else if (a == "-o") out_path = need("-o");
        else if (a == "--json") json_path = need("--json");
        else if (a == "-h" || a == "--help") { print_help(argv[0]); return 0; }
        else { std::cerr << "Nieznana opcja: " << a << "\n"; print_help(argv[0]); return 1; }
    }
    if (n < 2 || n > 32 || k < n - 1 || k > n * (n - 1) / 2 || rcl < 1 || restarts < 1) {
        std::cerr << "Niepoprawne parametry\n";
        return 1;
    }
    if (rcl == 1) restarts = 1;  // AZ i tak wyjdzie zawsze taki sam

    std::mt19937_64 rng(seed);
    auto t0 = std::chrono::steady_clock::now();
    long long evals = 0;
    double best_E = 1e18, sum_E = 0.0, first_hit = -1.0;
    std::string best_g6;
    std::set<std::string> found;  // znalezione grafy calkowite (graph6)
    std::vector<int> int_evals;
    int done = 0;

    for (int r = 0; r < restarts; ++r) {
        GraphBit G = build_greedy(n, k, rcl, rng, evals);
        SpectrumResult sp = evaluate_spectrum(G);
        ++done;
        sum_E += sp.l1_energy;
        if (sp.l1_energy < best_E) { best_E = sp.l1_energy; best_g6 = G.to_graph6(); }
        double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (G.is_connected() && verify_exact_integral(G, sp, int_evals)) {
            if (found.empty()) first_hit = el;
            found.insert(G.to_graph6());
        }
        if (time_limit > 0.0 && el >= time_limit) break;
    }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const char* name = (rcl == 1) ? "AZ" : "AZU";

    std::printf("%s n=%d k=%d rcl=%d konstrukcje=%d ewaluacje=%lld czas=%.2fs\n",
                name, n, k, rcl, done, evals, secs);
    std::printf("  najlepsze E=%.6f  srednie E=%.6f  grafy calkowite (zapisy)=%zu  1. trafienie=%.2fs\n",
                best_E, sum_E / done, found.size(), first_hit);
    std::printf("  najlepszy graf: %s\n", best_g6.c_str());

    if (!out_path.empty()) {
        std::ofstream f(out_path, std::ios::binary);
        for (const auto& s : found) f << s << "\n";
    }
    if (!json_path.empty()) {
        std::ofstream f(json_path, std::ios::binary);
        f << "{\n  \"algorytm\": \"" << name << "\",\n  \"n\": " << n << ",\n  \"k\": " << k
          << ",\n  \"rcl\": " << rcl << ",\n  \"seed\": " << seed << ",\n  \"konstrukcje\": " << done
          << ",\n  \"ewaluacje\": " << evals << ",\n  \"czas_s\": " << secs
          << ",\n  \"najlepsze_E\": " << best_E << ",\n  \"srednie_E\": " << sum_E / done
          << ",\n  \"najlepszy_graph6\": \"" << json_escape(best_g6) << "\",\n  \"grafy_calkowite\": [";
        bool first = true;
        for (const auto& s : found) { f << (first ? "" : ", ") << "\"" << json_escape(s) << "\""; first = false; }
        f << "]\n}\n";
    }
    return 0;
}
