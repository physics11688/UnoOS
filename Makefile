CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Werror
CORE := UnoOS/kernel.cpp UnoOS/editor.cpp UnoOS/learning.cpp UnoOS/runtime.cpp
HEADERS := $(wildcard UnoOS/*.h)
UNOPYTHON_DIR ?= ../UnoPython/UnoPython
PY_CPP := $(wildcard $(UNOPYTHON_DIR)/*.cpp)
PY_DEFS := -DUNOPYTHON_RADIO=2 -DUNOPYTHON_SMALL_MATH=1
SAN := -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie
.PHONY: test roomy sanitize bench sim test-unopython sanitize-unopython board clean

test: test_uno test_runtime
	./test_uno
	./test_runtime
test_uno: $(CORE) $(HEADERS) tests/test.cpp
	$(CXX) $(CXXFLAGS) -IUnoOS $(CORE) tests/test.cpp -o $@
test_runtime: $(CORE) $(HEADERS) tests/test_runtime.cpp
	$(CXX) $(CXXFLAGS) -IUnoOS $(CORE) tests/test_runtime.cpp -o $@
roomy:
	$(CXX) $(CXXFLAGS) -DUNOOS_ROOMY=1 -IUnoOS $(CORE) tests/test.cpp -o test_roomy
	./test_roomy
	$(CXX) $(CXXFLAGS) -DUNOOS_ROOMY=1 -IUnoOS $(CORE) tests/test_runtime.cpp -o test_runtime_roomy
	./test_runtime_roomy
sanitize:
	$(CXX) $(SAN) -IUnoOS $(CORE) tests/test.cpp -o test_san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./test_san
	$(CXX) $(SAN) -IUnoOS $(CORE) tests/test_runtime.cpp -o test_runtime_san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./test_runtime_san
test-unopython:
	test -f "$(UNOPYTHON_DIR)/UnoVM.h" || { echo 'Set UNOPYTHON_DIR to the separately checked-out UnoPython/UnoPython directory'; exit 1; }
	$(CXX) -std=c++17 -O2 $(PY_DEFS) -IUnoOS -Iintegration -I"$(UNOPYTHON_DIR)" $(CORE) $(PY_CPP) tests/test_unopython.cpp -o test_unopython
	./test_unopython
sanitize-unopython:
	test -f "$(UNOPYTHON_DIR)/UnoVM.h"
	$(CXX) $(SAN) $(PY_DEFS) -IUnoOS -Iintegration -I"$(UNOPYTHON_DIR)" $(CORE) $(PY_CPP) tests/test_unopython.cpp -o test_unopython_san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./test_unopython_san
bench:
	$(CXX) $(CXXFLAGS) -DUNOOS_BENCH_BATCH -IUnoOS $(CORE) tests/bench.cpp -o bench
	./bench
sim:
	$(CXX) $(CXXFLAGS) -IUnoOS $(CORE) tests/simulator.cpp -pthread -o uno_sim
board:
	arduino-cli compile --fqbn arduino:renesas_uno:unor4wifi UnoOS
clean:
	rm -f test_uno test_runtime test_roomy test_runtime_roomy test_san test_runtime_san test_unopython test_unopython_san bench uno_sim
