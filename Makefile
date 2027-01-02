CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Werror
CORE := UnoOS/kernel.cpp UnoOS/editor.cpp UnoOS/learning.cpp UnoOS/runtime.cpp UnoOS/files.cpp UnoOS/programs.cpp
HEADERS := $(wildcard UnoOS/*.h) tests/flash_fake.h
UNOPYTHON_DIR ?= ../UnoPython/UnoPython
PY_CPP := $(wildcard $(UNOPYTHON_DIR)/*.cpp)
PY_DEFS := -DUNOPYTHON_RADIO=2 -DUNOPYTHON_SMALL_MATH=1
SAN := -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie
.PHONY: test-micropython test roomy sanitize bench sim test-unopython sanitize-unopython test-integrated sanitize-integrated test-remote integrated board clean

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
# The integrated sketch on fake board headers from the UnoPython checkout.
SKETCH_COMMON = -DUNOPYTHON_R4_COMPACT=1 -DUNOOS_PROGRAM_FLASH='"../tests/flash_fake.h"' -DUNOPYTHON_RADIO=0 -DUNOPYTHON_SMALL_MATH=1 -IUnoOS -Iintegration -I"$(UNOPYTHON_DIR)" -I"$(UNOPYTHON_DIR)/../tests/stubs" $(CORE) $(PY_CPP)
SKETCH_SRC = $(SKETCH_COMMON) tests/test_integrated.cpp
test-integrated:
	$(CXX) -std=c++17 -O2 $(SKETCH_SRC) -o test_integrated
	./test_integrated
	$(CXX) -std=c++17 -O2 $(SKETCH_COMMON) tests/test_long.cpp -o test_long
	./test_long
test-remote:
	$(CXX) -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -DUNOOS_LINK_NET='"../tests/link_fake.h"' $(SKETCH_COMMON) tests/test_remote.cpp -o test_remote
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./test_remote
sanitize-integrated:
	$(CXX) $(SAN) $(SKETCH_SRC) -o test_integrated_san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./test_integrated_san
	$(CXX) $(SAN) $(SKETCH_COMMON) tests/test_long.cpp -o test_long_san
	ASAN_OPTIONS=detect_leaks=0:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./test_long_san
board_on_pty: tests/board_on_pty.cpp tests/link_socket.h $(CORE) $(HEADERS) $(PY_CPP) $(wildcard integration/* $(UNOPYTHON_DIR)/*.h)
	$(CXX) -std=c++17 -O2 -DUNOOS_LINK_NET='"../tests/link_socket.h"' $(SKETCH_COMMON) tests/board_on_pty.cpp -o board_on_pty
integrated:
	python3 tools/build_integrated.py --unopython "$(UNOPYTHON_DIR)/.."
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
	rm -f test_uno test_runtime test_roomy test_runtime_roomy test_san test_runtime_san test_unopython test_unopython_san test_integrated test_integrated_san test_long test_long_san test_remote bench uno_sim board_on_pty

# MICROPYTHON is a checkout of MicroPython; see tools/build_micropython.py
MICROPYTHON ?= ../micropython
test-micropython:
	python3 tools/build_micropython.py --micropython $(MICROPYTHON) host
	python3 tests/test_micropython.py build/micropython-host/unoos-host
