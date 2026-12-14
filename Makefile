CXX := g++
CXXFLAGS := -O3 -std=c++20 -march=native -mpopcnt -Wall -Wextra

all: bin/sito_integral bin/metaheuristics bin/generator bin/greedy bin/brute_force

bin:
	mkdir -p bin

bin/sito_integral: src/sito_integral.cpp src/graph_bit.hpp src/spectrum.hpp | bin
	$(CXX) $(CXXFLAGS) src/sito_integral.cpp -o bin/sito_integral

bin/metaheuristics: src/metaheuristics.cpp src/graph_bit.hpp src/spectrum.hpp | bin
	$(CXX) $(CXXFLAGS) -pthread src/metaheuristics.cpp -o bin/metaheuristics

bin/generator: src/generator.cpp src/graph_bit.hpp | bin
	$(CXX) $(CXXFLAGS) src/generator.cpp -o bin/generator

bin/greedy: src/greedy.cpp src/graph_bit.hpp src/spectrum.hpp | bin
	$(CXX) $(CXXFLAGS) src/greedy.cpp -o bin/greedy

bin/brute_force: src/brute_force.cpp src/graph_bit.hpp src/spectrum.hpp | bin
	$(CXX) $(CXXFLAGS) src/brute_force.cpp -o bin/brute_force

test: all
	bash scripts/test_small.sh

clean:
	rm -f bin/sito_integral bin/metaheuristics bin/generator bin/greedy bin/brute_force

.PHONY: all clean test
