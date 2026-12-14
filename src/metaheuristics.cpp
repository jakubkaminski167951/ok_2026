#include "graph_bit.hpp"
#include "spectrum.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <mutex>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

enum class AlgoType { SA, VNS };

struct Config {
    int n = 18;
    int k = 28;
    AlgoType algo = AlgoType::SA;
    int threads = 8;
    double time_limit_sec = 30.0;
    uint64_t seed = 20261129ULL;
    std::string output_path = "";
    std::string log_csv_path = "";
    std::string summary_csv_path = "";  // dopisywany wiersz z podsumowaniem przebiegu
    bool quiet = false;

    // Parametry algorytmow
    double sa_t0 = 0.18;
    double sa_t_min = 0.0002;
    double sa_alpha = 0.99985;
    int sa_reheat_limit = 60000;

    int descent_samples = 96;   // liczba losowych ruchow ocenianych w kroku przeszukiwania lokalnego

    int vns_kmax = 8;           // liczba struktur sasiedztwa N_1..N_kmax (N_k = k losowych ruchow)
    int vns_max_cycles = 6;     // pelne cykle k=1..kmax bez poprawy -> restart
    int vns_descent_noimp = 10; // tolerancja stagnacji w przeszukiwaniu lokalnym
};

// Funkcja prowadzaca F(G) = E(G) + 0.15 * sum sqrt(|lambda_i - round(lambda_i)|)
inline double guide_score(const SpectrumResult& sp) {
    double l05 = 0.0;
    for (int i = 0; i < sp.n; ++i) {
        double d = std::abs(sp.evals[i] - std::round(sp.evals[i]));
        l05 += std::sqrt(d);
    }
    return sp.l1_energy + 0.15 * l05;
}

struct FoundGraph {
    std::string graph6;
    std::vector<int> evals;
    std::string algo_name;
    double found_at_sec = 0.0;
};

struct SharedState {
    std::atomic<bool> stop_flag{false};
    std::atomic<long long> total_evals{0};
    std::atomic<long long> total_restarts{0};
    std::atomic<long long> total_accepted{0};

    std::mutex mtx;
    double best_energy = std::numeric_limits<double>::infinity();
    std::string best_g6;
    std::array<double, 32> best_evals{};
    std::vector<FoundGraph> found_graphs;
    std::set<std::string> seen_g6;
    std::set<std::vector<int>> seen_spectra;
    std::ofstream out_file;
    std::ofstream log_file;
    std::chrono::steady_clock::time_point start_time;

    void init_files(const Config& cfg) {
        start_time = std::chrono::steady_clock::now();
        if (!cfg.output_path.empty()) {
            out_file.open(cfg.output_path, std::ios::app);
        }
        if (!cfg.log_csv_path.empty()) {
            log_file.open(cfg.log_csv_path, std::ios::out);
            log_file << "czas_s,algorytm,ewaluacje,najlepsza_energia,znalezione_grafy\n";
        }
    }

    double elapsed_sec() const {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - start_time).count();
    }

    void report_candidate(const GraphBit& G, const SpectrumResult& spec, const std::string& algo_name, const Config& cfg) {
        std::lock_guard<std::mutex> lock(mtx);
        if (spec.l1_energy < best_energy) {
            best_energy = spec.l1_energy;
            best_g6 = G.to_graph6();
            best_evals = spec.evals;
        }
        if (spec.l1_energy < 1e-5) {
            std::vector<int> int_evals;
            if (verify_exact_integral(G, spec, int_evals)) {
                std::string g6 = G.to_graph6();
                if (seen_g6.insert(g6).second) {
                    double t = elapsed_sec();
                    seen_spectra.insert(int_evals);
                    found_graphs.push_back({g6, int_evals, algo_name, t});
                    if (out_file.is_open()) {
                        out_file << g6 << "\n";
                        out_file.flush();
                    }
                    if (!cfg.quiet) {
                        std::cout << "[ZNALEZIONO][" << algo_name << "][" << std::fixed << std::setprecision(2) << t
                                  << "s] " << g6 << "  widmo=[";
                        for (size_t i = 0; i < int_evals.size(); ++i) {
                            if (i) std::cout << ",";
                            std::cout << int_evals[i];
                        }
                        std::cout << "]\n" << std::flush;
                    }
                }
            }
        }
    }

    void log_snapshot(const std::string& algo_name) {
        std::lock_guard<std::mutex> lock(mtx);
        if (log_file.is_open()) {
            log_file << std::fixed << std::setprecision(3) << elapsed_sec() << ","
                     << algo_name << ","
                     << total_evals.load(std::memory_order_relaxed) << ","
                     << std::setprecision(8) << best_energy << ","
                     << found_graphs.size() << "\n";
            log_file.flush();
        }
    }
};

struct Move {
    bool is_2switch = false;
    int u1 = -1, v1 = -1; // usuwana krawedz 1 (lub jedyna w 1-move)
    int u2 = -1, v2 = -1; // usuwana krawedz 2 (tylko 2-switch)
    int a1 = -1, b1 = -1; // dodawana krawedz 1
    int a2 = -1, b2 = -1; // dodawana krawedz 2 (tylko 2-switch)
};

inline bool sample_valid_move(const GraphBit& G, std::mt19937_64& rng, Move& mv) {
    // 2-switch w ok. 20% losowan (zachowuje stopnie), w pozostalych 1-move
    bool try_2switch = (rng() % 5 == 0);
    if (try_2switch && G.edges.size() >= 2) {
        std::uniform_int_distribution<int> dist_e(0, static_cast<int>(G.edges.size()) - 1);
        for (int tries = 0; tries < 8; ++tries) {
            int e1 = dist_e(rng);
            int e2 = dist_e(rng);
            if (e1 == e2) continue;
            auto [u, v] = G.edges[e1];
            auto [x, y] = G.edges[e2];
            if (u == x || u == y || v == x || v == y) continue;
            if (rng() & 1ULL) std::swap(x, y);
            if (!G.has_edge(u, x) && !G.has_edge(v, y)) {
                mv.is_2switch = true;
                mv.u1 = u; mv.v1 = v;
                mv.u2 = x; mv.v2 = y;
                mv.a1 = u; mv.b1 = x;
                mv.a2 = v; mv.b2 = y;
                return true;
            }
        }
    }

    if (G.edges.empty() || G.non_edges.empty()) return false;
    std::uniform_int_distribution<int> dist_e(0, static_cast<int>(G.edges.size()) - 1);
    std::uniform_int_distribution<int> dist_ne(0, static_cast<int>(G.non_edges.size()) - 1);
    int e_idx = dist_e(rng);
    int ne_idx = dist_ne(rng);
    mv.is_2switch = false;
    mv.u1 = G.edges[e_idx].first;
    mv.v1 = G.edges[e_idx].second;
    mv.a1 = G.non_edges[ne_idx].first;
    mv.b1 = G.non_edges[ne_idx].second;
    return true;
}

inline void apply_move_raw(GraphBit& G, const Move& mv) {
    if (mv.is_2switch) {
        G.remove_edge(mv.u1, mv.v1);
        G.remove_edge(mv.u2, mv.v2);
        G.add_edge(mv.a1, mv.b1);
        G.add_edge(mv.a2, mv.b2);
    } else {
        G.remove_edge(mv.u1, mv.v1);
        G.add_edge(mv.a1, mv.b1);
    }
}

inline void undo_move_raw(GraphBit& G, const Move& mv) {
    if (mv.is_2switch) {
        G.remove_edge(mv.a1, mv.b1);
        G.remove_edge(mv.a2, mv.b2);
        G.add_edge(mv.u1, mv.v1);
        G.add_edge(mv.u2, mv.v2);
    } else {
        G.remove_edge(mv.a1, mv.b1);
        G.add_edge(mv.u1, mv.v1);
    }
}

// Graf startowy: losowe drzewo + losowe krawedzie albo graf prawie regularny (co drugi restart)
inline GraphBit make_initial_graph(const Config& cfg, int tid, int restart_idx, std::mt19937_64& rng) {
    if ((2 * cfg.k) % cfg.n == 0 || (tid + restart_idx) % 2 != 0) {
        return generate_random_near_regular(cfg.n, cfg.k, rng);
    }
    return generate_random_connected(cfg.n, cfg.k, rng);
}

// ============================================================================
// Dokladne przeszukiwanie calego sasiedztwa 1-move (dla lokalnych optimow E < 2.2)
// ============================================================================
inline SpectrumResult full_steepest_polish(GraphBit& G, SpectrumResult cur_spec, const Config& cfg,
                                           SharedState& state, const std::string& tag) {
    double cur_g = guide_score(cur_spec);
    for (int round = 0; round < 30 && !state.stop_flag.load(std::memory_order_relaxed); ++round) {
        bool improved = false;
        Move best_mv;
        SpectrumResult best_sp = cur_spec;
        double best_g = cur_g;

        for (const auto& e : G.edges) {
            for (const auto& ne : G.non_edges) {
                Move mv;
                mv.is_2switch = false;
                mv.u1 = e.first; mv.v1 = e.second;
                mv.a1 = ne.first; mv.b1 = ne.second;
                apply_move_raw(G, mv);
                if (!G.is_connected()) {
                    undo_move_raw(G, mv);
                    continue;
                }
                SpectrumResult sp = evaluate_spectrum(G);
                state.total_evals.fetch_add(1, std::memory_order_relaxed);
                undo_move_raw(G, mv);

                double g = guide_score(sp);
                if (g < best_g - 1e-12 || sp.l1_energy < best_sp.l1_energy - 1e-12) {
                    if (g < best_g - 1e-12) {
                        best_g = g;
                        best_sp = sp;
                        best_mv = mv;
                        improved = true;
                    }
                }
            }
            if (state.stop_flag.load(std::memory_order_relaxed)) break;
        }
        if (!improved) break;
        apply_move_raw(G, best_mv);
        G.rebuild_edge_lists();
        cur_spec = best_sp;
        cur_g = best_g;
        state.total_accepted.fetch_add(1, std::memory_order_relaxed);
        state.report_candidate(G, cur_spec, tag, cfg);
        if (cur_spec.l1_energy < 1e-6) break;
    }
    return cur_spec;
}

// ============================================================================
// 1. SYMULOWANE WYZARZANIE (SA - Simulated Annealing z odgrzewaniem)
// ============================================================================
void run_sa_worker(int tid, const Config& cfg, SharedState& state) {
    std::mt19937_64 rng(cfg.seed + static_cast<uint64_t>(tid) * 1000003ULL + 2029ULL);
    std::uniform_real_distribution<double> u01(0.0, 1.0);

    int restart_idx = 0;
    while (!state.stop_flag.load(std::memory_order_relaxed)) {
        state.total_restarts.fetch_add(1, std::memory_order_relaxed);
        GraphBit G = make_initial_graph(cfg, tid, restart_idx++, rng);
        SpectrumResult cur_spec = evaluate_spectrum(G);
        state.total_evals.fetch_add(1, std::memory_order_relaxed);
        state.report_candidate(G, cur_spec, "SA", cfg);

        double cur_g = guide_score(cur_spec);
        GraphBit best_local = G;
        double best_local_e = cur_spec.l1_energy;
        double best_local_g = cur_g;
        double T = cfg.sa_t0;
        int since_best = 0;

        while (!state.stop_flag.load(std::memory_order_relaxed)) {
            Move mv;
            if (!sample_valid_move(G, rng, mv)) break;
            apply_move_raw(G, mv);
            if (!G.is_connected()) {
                undo_move_raw(G, mv);
                continue;
            }

            SpectrumResult sp = evaluate_spectrum(G);
            state.total_evals.fetch_add(1, std::memory_order_relaxed);
            double cand_g = guide_score(sp);

            double delta = cand_g - cur_g;
            bool accept = (delta <= 0.0) || (u01(rng) < std::exp(-delta / std::max(T, 1e-12)));

            if (accept) {
                G.rebuild_edge_lists();
                cur_spec = sp;
                cur_g = cand_g;
                state.total_accepted.fetch_add(1, std::memory_order_relaxed);
                state.report_candidate(G, cur_spec, "SA", cfg);
                if (sp.l1_energy < best_local_e - 1e-12 || cand_g < best_local_g - 1e-12) {
                    if (sp.l1_energy < best_local_e - 1e-12) best_local_e = sp.l1_energy;
                    if (cand_g < best_local_g - 1e-12) best_local_g = cand_g;
                    best_local = G;
                    since_best = 0;
                    if (cur_spec.l1_energy < 1.8) {
                        cur_spec = full_steepest_polish(G, cur_spec, cfg, state, "SA");
                        cur_g = guide_score(cur_spec);
                        if (cur_spec.l1_energy < best_local_e - 1e-12) {
                            best_local = G;
                            best_local_e = cur_spec.l1_energy;
                            best_local_g = cur_g;
                        }
                    }
                } else {
                    ++since_best;
                }
            } else {
                undo_move_raw(G, mv);
                ++since_best;
            }

            T *= cfg.sa_alpha;
            if (T < cfg.sa_t_min) {
                // Dokladne dopracowanie lokalnego optimum przed odgrzaniem/restartem
                SpectrumResult pol = full_steepest_polish(best_local, evaluate_spectrum(best_local), cfg, state, "SA");
                if (pol.l1_energy < best_local_e - 1e-12) {
                    best_local_e = pol.l1_energy;
                    best_local_g = guide_score(pol);
                    since_best = 0;
                }
                if (since_best > cfg.sa_reheat_limit) {
                    break;
                }
                G = best_local;
                cur_spec = evaluate_spectrum(G);
                cur_g = guide_score(cur_spec);
                T = cfg.sa_t0 * 0.4;
            }
            if (since_best > cfg.sa_reheat_limit * 2) {
                break;
            }
        }
    }
}

// ============================================================================
// Przeszukiwanie lokalne (uzywane przez VNS): najlepszy z probki ruchow, az do stagnacji
// ============================================================================
inline SpectrumResult local_descent(GraphBit& G, SpectrumResult cur_spec, const Config& cfg,
                                    SharedState& state, const std::string& tag,
                                    std::mt19937_64& rng, int max_no_imp) {
    int no_imp = 0;
    double cur_g = guide_score(cur_spec);
    while (no_imp < max_no_imp && !state.stop_flag.load(std::memory_order_relaxed)) {
        bool improved = false;
        Move best_mv;
        SpectrumResult best_sp = cur_spec;
        double best_g = cur_g;

        for (int s = 0; s < cfg.descent_samples; ++s) {
            Move mv;
            if (!sample_valid_move(G, rng, mv)) continue;
            apply_move_raw(G, mv);
            if (!G.is_connected()) {
                undo_move_raw(G, mv);
                continue;
            }
            SpectrumResult sp = evaluate_spectrum(G);
            state.total_evals.fetch_add(1, std::memory_order_relaxed);
            undo_move_raw(G, mv);

            double cand_g = guide_score(sp);
            if (cand_g < best_g - 1e-12) {
                best_sp = sp;
                best_g = cand_g;
                best_mv = mv;
                improved = true;
            }
        }

        if (improved) {
            apply_move_raw(G, best_mv);
            G.rebuild_edge_lists();
            cur_spec = best_sp;
            cur_g = best_g;
            state.total_accepted.fetch_add(1, std::memory_order_relaxed);
            state.report_candidate(G, cur_spec, tag, cfg);
            no_imp = 0;
        } else {
            ++no_imp;
        }
    }
    if (cur_spec.l1_energy < 2.2) {
        cur_spec = full_steepest_polish(G, cur_spec, cfg, state, tag);
    }
    return cur_spec;
}

// ============================================================================
// 2. PRZESZUKIWANIE ZE ZMIENNYM SASIEDZTWEM (VNS - Basic Variable Neighborhood Search)
// ============================================================================
// Struktury sasiedztwa: N_k(G) = grafy osiagalne z G przez k losowych ruchow
// (1-move lub 2-switch) z zachowaniem spojnosci, k = 1..vns_kmax.
// Schemat: wstrzas w N_k -> przeszukiwanie lokalne -> jesli poprawa, to
// przejscie do nowego rozwiazania i k = 1, w przeciwnym razie k = k + 1.
inline void shake_graph(GraphBit& G, int strength, std::mt19937_64& rng) {
    int done = 0;
    int guard = 0;
    while (done < strength && guard < strength * 20) {
        ++guard;
        Move mv;
        if (!sample_valid_move(G, rng, mv)) continue;
        apply_move_raw(G, mv);
        if (G.is_connected()) {
            G.rebuild_edge_lists();
            ++done;
        } else {
            undo_move_raw(G, mv);
        }
    }
}

void run_vns_worker(int tid, const Config& cfg, SharedState& state) {
    std::mt19937_64 rng(cfg.seed + static_cast<uint64_t>(tid) * 1000003ULL + 32749ULL);

    int restart_idx = 0;
    while (!state.stop_flag.load(std::memory_order_relaxed)) {
        state.total_restarts.fetch_add(1, std::memory_order_relaxed);
        GraphBit best_G = make_initial_graph(cfg, tid, restart_idx++, rng);
        SpectrumResult best_spec = evaluate_spectrum(best_G);
        state.total_evals.fetch_add(1, std::memory_order_relaxed);
        state.report_candidate(best_G, best_spec, "VNS", cfg);
        best_spec = local_descent(best_G, best_spec, cfg, state, "VNS", rng, cfg.vns_descent_noimp);
        double best_g = guide_score(best_spec);

        int cycles_no_imp = 0;
        while (cycles_no_imp < cfg.vns_max_cycles && !state.stop_flag.load(std::memory_order_relaxed)) {
            bool improved_in_cycle = false;
            int kk = 1;
            while (kk <= cfg.vns_kmax && !state.stop_flag.load(std::memory_order_relaxed)) {
                GraphBit cand = best_G;
                shake_graph(cand, kk, rng);                       // wstrzas w N_kk
                SpectrumResult sp = evaluate_spectrum(cand);
                state.total_evals.fetch_add(1, std::memory_order_relaxed);
                state.report_candidate(cand, sp, "VNS", cfg);
                sp = local_descent(cand, sp, cfg, state, "VNS", rng, cfg.vns_descent_noimp);
                double g = guide_score(sp);
                if (g < best_g - 1e-12) {                             // poprawa -> ruch i powrot do N_1
                    best_G = cand;
                    best_spec = sp;
                    best_g = g;
                    kk = 1;
                    improved_in_cycle = true;
                    state.total_accepted.fetch_add(1, std::memory_order_relaxed);
                } else {
                    ++kk;                                             // brak poprawy -> wieksze sasiedztwo
                }
            }
            cycles_no_imp = improved_in_cycle ? 0 : cycles_no_imp + 1;
        }
    }
}

static std::string algo_to_str(AlgoType a) {
    switch (a) {
        case AlgoType::SA: return "SA";
        case AlgoType::VNS: return "VNS";
    }
    return "SA";
}

static void run_single_algo(const Config& cfg) {
    SharedState state;
    state.init_files(cfg);
    std::string algo_name = algo_to_str(cfg.algo);

    if (!cfg.quiet) {
        std::cout << "=== Uruchomienie: " << algo_name
                  << " | n=" << cfg.n << ", k=" << cfg.k
                  << " | watki=" << cfg.threads
                  << " | czas=" << cfg.time_limit_sec << "s ===\n";
    }

    std::vector<std::thread> workers;
    workers.reserve(cfg.threads);
    for (int t = 0; t < cfg.threads; ++t) {
        workers.emplace_back([&, t]() {
            switch (cfg.algo) {
                case AlgoType::SA:  run_sa_worker(t, cfg, state); break;
                case AlgoType::VNS: run_vns_worker(t, cfg, state); break;
            }
        });
    }

    // Watek monitorujacy limit czasu i logujacy postep
    auto deadline = state.start_time + std::chrono::duration<double>(cfg.time_limit_sec);
    int tick = 0;
    while (std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        ++tick;
        state.log_snapshot(algo_name);
        if (!cfg.quiet && tick % 10 == 0) {
            std::lock_guard<std::mutex> lock(state.mtx);
            std::cout << "[" << algo_name << " t=" << std::fixed << std::setprecision(1) << state.elapsed_sec()
                      << "s] ewal=" << state.total_evals.load()
                      << " | restarty=" << state.total_restarts.load()
                      << " | min_E=" << std::setprecision(6) << state.best_energy
                      << " | znalezione=" << state.found_graphs.size() << "\n" << std::flush;
        }
    }

    state.stop_flag.store(true, std::memory_order_relaxed);
    for (auto& w : workers) w.join();
    state.log_snapshot(algo_name);

    std::cout << "\n[PODSUMOWANIE " << algo_name << "] "
              << "czas=" << std::fixed << std::setprecision(2) << state.elapsed_sec() << "s"
              << " | ewaluacje=" << state.total_evals.load()
              << " | restarty=" << state.total_restarts.load()
              << " | akceptacje=" << state.total_accepted.load()
              << " | min_E=" << std::setprecision(8) << state.best_energy
              << " | unikalne_g6=" << state.found_graphs.size()
              << " | unikalne_widma=" << state.seen_spectra.size() << "\n";
    if (!cfg.summary_csv_path.empty()) {
        std::ifstream probe(cfg.summary_csv_path);
        bool fresh = !probe.good() || probe.peek() == std::ifstream::traits_type::eof();
        probe.close();
        std::ofstream sf(cfg.summary_csv_path, std::ios::app);
        if (fresh) sf << "algorytm,seed,watki,czas_s,ewaluacje,restarty,akceptacje,min_E,znalezione_g6,unikalne_widma,czas_1_trafienia_s\n";
        double first_hit = state.found_graphs.empty() ? -1.0 : state.found_graphs.front().found_at_sec;
        sf << algo_name << "," << cfg.seed << "," << cfg.threads << "," << std::fixed << std::setprecision(2)
           << state.elapsed_sec() << "," << state.total_evals.load() << "," << state.total_restarts.load() << ","
           << state.total_accepted.load() << "," << std::setprecision(8) << state.best_energy << ","
           << state.found_graphs.size() << "," << state.seen_spectra.size() << ","
           << std::setprecision(2) << first_hit << "\n";
    }
    if (!state.best_g6.empty()) {
        std::cout << "  Najlepszy graph6: " << state.best_g6 << "\n";
        std::cout << "  Widmo: [";
        for (int i = 0; i < cfg.n; ++i) {
            if (i) std::cout << ", ";
            std::cout << std::fixed << std::setprecision(5) << state.best_evals[i];
        }
        std::cout << "]\n";
    }
}

static void print_help(const char* prog) {
    std::cout << "Uzycie: " << prog << " [opcje]\n"
              << "Opcje:\n"
              << "  -n <int>              Liczba wierzcholkow (domyslnie 18)\n"
              << "  -k <int>              Liczba krawedzi (domyslnie 28)\n"
              << "  --algo <nazwa>        sa | vns | all (= sa i vns), domyslnie sa\n"
              << "  --threads <int>       Liczba watkow (domyslnie 8)\n"
              << "  --time <sec>          Limit czasu na algorytm w sekundach (domyslnie 30)\n"
              << "  --seed <uint64>       Ziarno generatora losowego\n"
              << "  -o, --output <plik>   Plik wyjsciowy dla znalezionych grafow (format graph6)\n"
              << "  --log-csv <plik>      Plik CSV z przebiegiem zbieznosci w czasie\n"
              << "  --summary-csv <plik>  Dopisz wiersz z podsumowaniem przebiegu do pliku CSV\n"
              << "  --sa-t0 <x>           SA: temperatura poczatkowa (domyslnie 0.18)\n"
              << "  --sa-alpha <x>        SA: wspolczynnik chlodzenia na ruch (domyslnie 0.99985)\n"
              << "  --sa-tmin <x>         SA: temperatura koncowa (domyslnie 0.0002)\n"
              << "  --vns-kmax <int>      VNS: liczba sasiedztw N_1..N_kmax (domyslnie 8)\n"
              << "  --vns-cycles <int>    VNS: cykle bez poprawy przed restartem (domyslnie 6)\n"
              << "  --quiet               Cichy tryb pracy\n";
}

int main(int argc, char** argv) {
    Config cfg;
    bool run_all = false;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next_val = [&](const std::string& flag) -> std::string {
            if (i + 1 >= argc) {
                std::cerr << "Brak wartosci dla flagi " << flag << "\n";
                std::exit(1);
            }
            return argv[++i];
        };

        if (a == "-n") cfg.n = std::stoi(next_val(a));
        else if (a == "-k") cfg.k = std::stoi(next_val(a));
        else if (a == "--algo") {
            std::string v = next_val(a);
            if (v == "sa") cfg.algo = AlgoType::SA;
            else if (v == "vns") cfg.algo = AlgoType::VNS;
            else if (v == "all") run_all = true;
            else {
                std::cerr << "Nieznany algorytm: " << v << "\n";
                return 1;
            }
        } else if (a == "--threads") cfg.threads = std::max(1, std::stoi(next_val(a)));
        else if (a == "--time") cfg.time_limit_sec = std::stod(next_val(a));
        else if (a == "--seed") cfg.seed = std::stoull(next_val(a));
        else if (a == "-o" || a == "--output") cfg.output_path = next_val(a);
        else if (a == "--log-csv") cfg.log_csv_path = next_val(a);
        else if (a == "--summary-csv") cfg.summary_csv_path = next_val(a);
        else if (a == "--quiet") cfg.quiet = true;
        else if (a == "--sa-t0") cfg.sa_t0 = std::stod(next_val(a));
        else if (a == "--sa-alpha") cfg.sa_alpha = std::stod(next_val(a));
        else if (a == "--sa-tmin") cfg.sa_t_min = std::stod(next_val(a));
        else if (a == "--vns-kmax") cfg.vns_kmax = std::max(1, std::stoi(next_val(a)));
        else if (a == "--vns-cycles") cfg.vns_max_cycles = std::max(1, std::stoi(next_val(a)));
        else if (a == "-h" || a == "--help") {
            print_help(argv[0]);
            return 0;
        } else {
            std::cerr << "Nieznana opcja: " << a << " (uzyj --help)\n";
            return 1;
        }
    }

    if (run_all) {
        std::vector<AlgoType> algos = {AlgoType::SA, AlgoType::VNS};
        std::string base_log = cfg.log_csv_path;
        for (AlgoType at : algos) {
            Config sub = cfg;
            sub.algo = at;
            if (!base_log.empty()) {
                sub.log_csv_path = base_log + "_" + algo_to_str(at) + ".csv";
            }
            run_single_algo(sub);
        }
    } else {
        run_single_algo(cfg);
    }

    return 0;
}
