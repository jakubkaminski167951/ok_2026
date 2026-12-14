// Algorytm zachlanny (AZ) i zachlanny ulosowiony (AZU) dla spojnych grafow calkowitych (n, k).
//
// Konstrukcja grafu w dwoch fazach (w obu ocena to F(G) z metaheurystyk, czyli guide_score):
//   faza 1 (drzewo): wierzcholki dokladamy po kolei; nowy wierzcholek v laczymy z jednym
//                    z juz dodanych wierzcholkow u, wybierajac u o najmniejszym F,
//   faza 2 (cykle):  dokladamy k-(n-1) krawedzi; za kazdym razem wybieramy krawedz,
//                    po ktorej dodaniu F jest najmniejsze.
// Graf jest spojny juz po fazie 1, wiec kazdy wynik jest spojnym grafem (n, k).
// Wierzcholki jeszcze nie dodane sa izolowane i wnosza do widma same zera,
// ktore nie zmieniaja wartosci F.
//
// AZ  (--rcl 1): kolejnosc wierzcholkow 0..n-1 i zawsze najlepszy kandydat
//                (remisy -> najmniejszy indeks), wynik jest deterministyczny.
// AZU (--rcl r): losowa kolejnosc wierzcholkow i wybor jednostajny sposrod r najlepszych
//                kandydatow (lista RCL), powtarzane wiele razy (--restarts / --time).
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

// graph6 moze zawierac znak '\\', ktory w JSON trzeba poprzedzic ukosnikiem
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

// Wybiera krawedz z listy kandydatow: rcl == 1 -> najlepsza, inaczej losowa z r najlepszych.
static Cand pick(std::vector<Cand>& c, int rcl, std::mt19937_64& rng) {
    std::stable_sort(c.begin(), c.end(), [](const Cand& a, const Cand& b) { return a.f < b.f; });
    int r = std::min<int>(rcl, static_cast<int>(c.size()));
    if (r <= 1) return c[0];
    std::uniform_int_distribution<int> d(0, r - 1);
    return c[d(rng)];
}

// Jedna konstrukcja zachlanna. Zwraca graf (n, k) i jego widmo.
static GraphBit build_greedy(int n, int k, int rcl, std::mt19937_64& rng, long long& evals) {
    GraphBit G;
    G.init(n, k);
    std::vector<int> order(n);
    std::iota(order.begin(), order.end(), 0);
    if (rcl > 1) std::shuffle(order.begin(), order.end(), rng);

    std::vector<Cand> cand;
    // faza 1: drzewo rozpinajace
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
    // faza 2: brakujace krawedzie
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
    if (rcl == 1) restarts = 1;  // AZ jest deterministyczny, powtarzanie nic nie zmienia

    std::mt19937_64 rng(seed);
    auto t0 = std::chrono::steady_clock::now();
    long long evals = 0;
    double best_E = 1e18, sum_E = 0.0, first_hit = -1.0;
    std::string best_g6;
    std::set<std::string> found;  // grafy calkowite (graph6, bez kanonizacji)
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
