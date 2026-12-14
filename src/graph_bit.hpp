#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

struct GraphBit {
    int n = 18;
    int k = 28;
    std::array<uint32_t, 32> adj{};
    std::vector<std::pair<int, int>> edges;
    std::vector<std::pair<int, int>> non_edges;

    void init(int _n, int _k) {
        assert(_n > 0 && _n <= 32);
        n = _n;
        k = _k;
        adj.fill(0);
        edges.clear();
        non_edges.clear();
    }

    inline void add_edge(int u, int v) {
        adj[u] |= (1u << v);
        adj[v] |= (1u << u);
    }

    inline void remove_edge(int u, int v) {
        adj[u] &= ~(1u << v);
        adj[v] &= ~(1u << u);
    }

    inline bool has_edge(int u, int v) const {
        return ((adj[u] >> v) & 1u) != 0u;
    }

    inline int degree(int v) const {
        return __builtin_popcount(adj[v]);
    }

    inline int count_edges() const {
        int sum_deg = 0;
        for (int i = 0; i < n; ++i) {
            sum_deg += __builtin_popcount(adj[i]);
        }
        return sum_deg / 2;
    }

    void rebuild_edge_lists() {
        edges.clear();
        non_edges.clear();
        edges.reserve(k);
        int max_edges = n * (n - 1) / 2;
        non_edges.reserve(std::max(0, max_edges - k));
        for (int i = 0; i < n; ++i) {
            for (int j = i + 1; j < n; ++j) {
                if (has_edge(i, j)) {
                    edges.emplace_back(i, j);
                } else {
                    non_edges.emplace_back(i, j);
                }
            }
        }
    }

    inline bool is_connected() const {
        if (n <= 1) return true;
        uint32_t visited = 1u;
        uint32_t frontier = 1u;
        uint32_t all_nodes = (n == 32) ? 0xFFFFFFFFu : ((1u << n) - 1u);
        while (frontier) {
            uint32_t next = 0u;
            uint32_t tmp = frontier;
            while (tmp) {
                int u = __builtin_ctz(tmp);
                tmp &= (tmp - 1);
                next |= adj[u];
            }
            next &= ~visited;
            visited |= next;
            frontier = next;
        }
        return visited == all_nodes;
    }

    std::string to_graph6() const {
        std::string out;
        if (n <= 62) {
            out.push_back(static_cast<char>(n + 63));
        } else {
            throw std::runtime_error("to_graph6 wspiera n <= 62");
        }
        int cur = 0;
        int bit_pos = 5;
        for (int j = 1; j < n; ++j) {
            for (int i = 0; i < j; ++i) {
                if (has_edge(i, j)) {
                    cur |= (1 << bit_pos);
                }
                --bit_pos;
                if (bit_pos < 0) {
                    out.push_back(static_cast<char>(cur + 63));
                    cur = 0;
                    bit_pos = 5;
                }
            }
        }
        if (bit_pos != 5) {
            out.push_back(static_cast<char>(cur + 63));
        }
        return out;
    }

    static bool from_graph6(const std::string& line, GraphBit& G) {
        if (line.empty()) return false;
        size_t pos = 0;
        if (line.rfind(">>graph6<<", 0) == 0) {
            pos = 10;
        }
        if (pos >= line.size()) return false;

        int n_val = static_cast<unsigned char>(line[pos]) - 63;
        if (n_val < 1 || n_val > 32) return false;
        ++pos;

        int total_pairs = n_val * (n_val - 1) / 2;
        int expected_chars = (total_pairs + 5) / 6;
        if (pos + static_cast<size_t>(expected_chars) > line.size()) return false;

        G.init(n_val, 0);
        int bit_idx = 0;
        int byte_val = 0;
        int e_count = 0;
        for (int j = 1; j < n_val; ++j) {
            for (int i = 0; i < j; ++i) {
                if (bit_idx == 0) {
                    byte_val = static_cast<unsigned char>(line[pos++]) - 63;
                    if (byte_val < 0 || byte_val > 63) return false;
                    bit_idx = 6;
                }
                --bit_idx;
                if ((byte_val >> bit_idx) & 1) {
                    G.add_edge(i, j);
                    ++e_count;
                }
            }
        }
        G.k = e_count;
        G.rebuild_edge_lists();
        return true;
    }
};

inline GraphBit generate_random_connected(int n, int k, std::mt19937_64& rng) {
    assert(k >= n - 1 && k <= n * (n - 1) / 2);
    GraphBit G;
    G.init(n, k);

    if (n >= 2) {
        // Losowe drzewo rozpinajace przez losowy kod Prufera (jednostajny rozklad po wszystkich n^(n-2) drzewach)
        if (n == 2) {
            G.add_edge(0, 1);
        } else {
            std::vector<int> prufer(n - 2);
            std::vector<int> deg(n, 1);
            std::uniform_int_distribution<int> dist_v(0, n - 1);
            for (int i = 0; i < n - 2; ++i) {
                prufer[i] = dist_v(rng);
                deg[prufer[i]]++;
            }
            for (int x : prufer) {
                for (int v = 0; v < n; ++v) {
                    if (deg[v] == 1) {
                        G.add_edge(v, x);
                        deg[v]--;
                        deg[x]--;
                        break;
                    }
                }
            }
            int u = -1, v = -1;
            for (int i = 0; i < n; ++i) {
                if (deg[i] == 1) {
                    if (u == -1) u = i;
                    else v = i;
                }
            }
            G.add_edge(u, v);
        }
    }

    // Zbieramy brakujace krawedzie i dolosowujemy brakujace k - (n - 1)
    std::vector<std::pair<int, int>> avail;
    avail.reserve(n * (n - 1) / 2 - (n - 1));
    for (int i = 0; i < n; ++i) {
        for (int j = i + 1; j < n; ++j) {
            if (!G.has_edge(i, j)) {
                avail.emplace_back(i, j);
            }
        }
    }

    int need = k - (n - 1);
    std::shuffle(avail.begin(), avail.end(), rng);
    for (int i = 0; i < need; ++i) {
        G.add_edge(avail[i].first, avail[i].second);
    }

    G.rebuild_edge_lists();
    return G;
}

inline GraphBit generate_random_near_regular(int n, int k, std::mt19937_64& rng) {
    assert(k >= n - 1 && k <= n * (n - 1) / 2);
    GraphBit G;
    G.init(n, k);

    int d_low = (2 * k) / n;
    int rem = (2 * k) % n;
    std::vector<int> target_deg(n, d_low);
    for (int i = 0; i < rem; ++i) {
        target_deg[i] = d_low + 1;
    }
    std::shuffle(target_deg.begin(), target_deg.end(), rng);

    // Havel-Hakimi z losowym mieszaniem dla uzyskania spojnego grafu niemal regularnego
    std::vector<std::pair<int, int>> nodes(n);
    for (int i = 0; i < n; ++i) nodes[i] = {target_deg[i], i};

    bool ok = true;
    while (true) {
        std::sort(nodes.begin(), nodes.end(), [](const auto& a, const auto& b) {
            return a.first > b.first;
        });
        if (nodes[0].first == 0) break;
        auto [d, u] = nodes[0];
        nodes[0].first = 0;
        if (d > n - 1) {
            ok = false;
            break;
        }
        for (int i = 1; i <= d; ++i) {
            if (nodes[i].first <= 0) {
                ok = false;
                break;
            }
            nodes[i].first--;
            G.add_edge(u, nodes[i].second);
        }
        if (!ok) break;
    }

    if (!ok || !G.is_connected() || G.count_edges() != k) {
        return generate_random_connected(n, k, rng);
    }

    G.rebuild_edge_lists();
    // Mieszanie 2-switchami zachowujacymi stopnie i spojnosc
    if (G.edges.size() >= 2) {
        std::uniform_int_distribution<int> dist_e(0, static_cast<int>(G.edges.size()) - 1);
        for (int step = 0; step < 300; ++step) {
            int e1 = dist_e(rng);
            int e2 = dist_e(rng);
            if (e1 == e2) continue;
            auto [u, v] = G.edges[e1];
            auto [x, y] = G.edges[e2];
            if (u == x || u == y || v == x || v == y) continue;
            if (rng() & 1ULL) std::swap(x, y);
            if (!G.has_edge(u, x) && !G.has_edge(v, y)) {
                G.remove_edge(u, v);
                G.remove_edge(x, y);
                G.add_edge(u, x);
                G.add_edge(v, y);
                if (G.is_connected()) {
                    G.edges[e1] = {std::min(u, x), std::max(u, x)};
                    G.edges[e2] = {std::min(v, y), std::max(v, y)};
                } else {
                    G.remove_edge(u, x);
                    G.remove_edge(v, y);
                    G.add_edge(u, v);
                    G.add_edge(x, y);
                }
            }
        }
    }
    G.rebuild_edge_lists();
    return G;
}
