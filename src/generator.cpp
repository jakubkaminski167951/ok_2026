// Generator danych testowych: losowe spojne grafy proste (n, k).
// Graf = losowe drzewo rozpinajace (kod Prufera) + brakujace krawedzie losowane
// jednostajnie (generate_random_connected z graph_bit.hpp).
// Wyjscie: JSON (domyslnie) albo graph6, na stdout lub do pliku -o.
#include "graph_bit.hpp"

#include <cstdlib>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <string>

// graph6 moze zawierac znak '\\', ktory w JSON trzeba poprzedzic ukosnikiem
static std::string json_escape(const std::string& s) {
    std::string r;
    for (char c : s) {
        if (c == '\\' || c == '"') r.push_back('\\');
        r.push_back(c);
    }
    return r;
}

static void print_help(const char* prog) {
    std::cerr << "Uzycie: " << prog << " [opcje]\n"
              << "  -n N            liczba wierzcholkow (domyslnie 18, max 32)\n"
              << "  -k K            liczba krawedzi (domyslnie 28, n-1 <= K <= n(n-1)/2)\n"
              << "  --count C       liczba grafow (domyslnie 5)\n"
              << "  --seed S        ziarno generatora (domyslnie 2026)\n"
              << "  --format F      json | g6 (domyslnie json)\n"
              << "  -o PLIK         plik wyjsciowy (domyslnie stdout)\n";
}

int main(int argc, char** argv) {
    int n = 18, k = 28, count = 5;
    unsigned long long seed = 2026;
    std::string format = "json", out_path;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto need = [&](const char* name) -> std::string {
            if (i + 1 >= argc) { std::cerr << "Brak wartosci dla " << name << "\n"; std::exit(1); }
            return argv[++i];
        };
        if (a == "-n") n = std::stoi(need("-n"));
        else if (a == "-k") k = std::stoi(need("-k"));
        else if (a == "--count") count = std::stoi(need("--count"));
        else if (a == "--seed") seed = std::stoull(need("--seed"));
        else if (a == "--format") format = need("--format");
        else if (a == "-o") out_path = need("-o");
        else if (a == "-h" || a == "--help") { print_help(argv[0]); return 0; }
        else { std::cerr << "Nieznana opcja: " << a << "\n"; print_help(argv[0]); return 1; }
    }
    if (n < 2 || n > 32 || k < n - 1 || k > n * (n - 1) / 2 || count < 1 ||
        (format != "json" && format != "g6")) {
        std::cerr << "Niepoprawne parametry (n=" << n << ", k=" << k << ", format=" << format << ")\n";
        return 1;
    }

    std::mt19937_64 rng(seed);
    std::ostringstream os;
    if (format == "json") {
        os << "{\n  \"opis\": \"losowe spojne grafy proste\",\n"
           << "  \"n\": " << n << ",\n  \"k\": " << k << ",\n  \"seed\": " << seed << ",\n"
           << "  \"instancje\": [\n";
    }
    for (int c = 0; c < count; ++c) {
        GraphBit G = generate_random_connected(n, k, rng);
        if (format == "g6") {
            os << G.to_graph6() << "\n";
            continue;
        }
        os << "    {\"id\": " << c + 1 << ", \"graph6\": \"" << json_escape(G.to_graph6()) << "\", \"krawedzie\": [";
        for (size_t e = 0; e < G.edges.size(); ++e) {
            if (e) os << ", ";
            os << "[" << G.edges[e].first << ", " << G.edges[e].second << "]";
        }
        os << "]}" << (c + 1 < count ? "," : "") << "\n";
    }
    if (format == "json") os << "  ]\n}\n";

    if (out_path.empty()) {
        std::cout << os.str();
    } else {
        std::ofstream f(out_path, std::ios::binary);
        if (!f) { std::cerr << "Nie moge otworzyc " << out_path << "\n"; return 1; }
        f << os.str();
    }
    return 0;
}
