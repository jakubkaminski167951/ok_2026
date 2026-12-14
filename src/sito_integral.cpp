#include "graph_bit.hpp"
#include "spectrum.hpp"

#include <chrono>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

static void print_usage(const char* prog) {
    std::cerr << "Uzycie: " << prog << " [opcje] < grafy.g6\n"
              << "Opcje:\n"
              << "  --show-evals     Wypisuje wartosci wlasne za kazdym grafem calkowitym (na stderr lub z --with-evals)\n"
              << "  --with-evals     Dopisuje widmo w linii za kodem graph6\n"
              << "  --require-conn   Pomija grafy niespojne (domyslnie wlaczone)\n"
              << "  --allow-disconn  Pozwala rowniez na grafy niespojne\n"
              << "  --stats          Wypisuje statystyki czasu i liczby przetworzonych grafow na stderr\n";
}

int main(int argc, char** argv) {
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    bool with_evals = false;
    bool require_conn = true;
    bool show_stats = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--with-evals") {
            with_evals = true;
        } else if (arg == "--allow-disconn") {
            require_conn = false;
        } else if (arg == "--require-conn") {
            require_conn = true;
        } else if (arg == "--stats") {
            show_stats = true;
        } else if (arg == "-h" || arg == "--help") {
            print_usage(argv[0]);
            return 0;
        }
    }

    auto t0 = std::chrono::steady_clock::now();
    std::string line;
    long long total_read = 0;
    long long total_integral = 0;
    GraphBit G;
    std::vector<int> int_evals;

    while (std::getline(std::cin, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
            line.pop_back();
        }
        if (line.empty()) continue;

        if (!GraphBit::from_graph6(line, G)) continue;
        ++total_read;

        if (require_conn && !G.is_connected()) continue;

        SpectrumResult spec = evaluate_spectrum(G);
        if (verify_exact_integral(G, spec, int_evals)) {
            ++total_integral;
            if (with_evals) {
                std::cout << line << "\t[";
                for (size_t i = 0; i < int_evals.size(); ++i) {
                    if (i) std::cout << ", ";
                    std::cout << int_evals[i];
                }
                std::cout << "]\n";
            } else {
                std::cout << line << "\n";
            }
        }
    }

    if (show_stats) {
        auto t1 = std::chrono::steady_clock::now();
        double secs = std::chrono::duration<double>(t1 - t0).count();
        std::cerr << "[sito_integral] Przetworzono: " << total_read
                  << ", calkowitych: " << total_integral
                  << ", czas: " << secs << " s\n";
    }
    return 0;
}
