# Builds the simulator from the same sources as the firmware's analysis core.
CORE := ../../lib/vibration/src
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Werror

simulator: simulator.cpp $(wildcard $(CORE)/evm/*.cpp $(CORE)/evm/*.hpp)
	$(CXX) $(CXXFLAGS) -I$(CORE) simulator.cpp $(wildcard $(CORE)/evm/*.cpp) -o $@

clean:
	rm -f simulator

.PHONY: clean
