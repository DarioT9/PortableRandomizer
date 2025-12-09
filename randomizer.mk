# ============================================================================
# Randomizer Configuration
# ============================================================================

SYSTEM_FILES ?= $(SV_FILE)

# QuestaSim configuration
QUESTA_HOME = /opt/mentor/questasim

# Test directory and auto-detection
MK_DIR := $(dir $(abspath $(lastword $(MAKEFILE_LIST))))
TEST_DIR := $(MK_DIR)/tests
TEST_FILES = $(notdir $(wildcard $(TEST_DIR)/*.sv))

# File naming
SV_FILE_BASENAME = $(basename $(notdir $(SV_FILE)))
JSON_FILE = $(basename $(SV_FILE)).json
LOG_FILE = $(SV_FILE_BASENAME).log
TOP_MODULE = $(SV_FILE_BASENAME)
OPT_MODULE = opt_$(SV_FILE_BASENAME)

# Build artifacts
DPI_HEADER = dpi_types.h
SO_FILE = foreign.so
DEBUG_EXECUTABLE = randomizer_debug
SEED = random
NUM_ITER ?= 

# ============================================================================
# Source Directory Structure
# ============================================================================
SRC_DIR = $(MK_DIR)/src
CORE_DIR = $(SRC_DIR)/core
SOLVER_DIR = $(SRC_DIR)/solver
PARSING_DIR = $(SRC_DIR)/parsing

# Automatically find all source files
CORE_SOURCES = $(wildcard $(CORE_DIR)/*.cpp)
SOLVER_SOURCES = $(wildcard $(SOLVER_DIR)/*.cpp)
PARSING_SOURCES = $(wildcard $(PARSING_DIR)/*.cpp)
DPI_SOURCES = $(SRC_DIR)/dpi.cpp
DEBUG_SOURCES = $(SRC_DIR)/main.cpp

# Source collections
SOURCES = $(CORE_SOURCES) $(SOLVER_SOURCES) $(PARSING_SOURCES)
DEBUG_SRC = $(SOURCES) $(DEBUG_SOURCES)
FOREIGN_SRC = $(SOURCES) $(DPI_SOURCES)

# Header files
CORE_HEADERS = $(wildcard $(CORE_DIR)/*.h)
SOLVER_HEADERS = $(wildcard $(SOLVER_DIR)/*.h)
PARSING_HEADERS = $(wildcard $(PARSING_DIR)/*.h)
ALL_HEADERS = $(CORE_HEADERS) $(SOLVER_HEADERS) $(PARSING_HEADERS)

# ============================================================================
# Compiler and Linker Configuration
# ============================================================================
HOME_DIR = $(HOME)
LOCAL_INCLUDE = -I$(HOME_DIR)/.local/include -I/usr/local/include
LOCAL_LIB_PATH = -L$(HOME_DIR)/.local/lib -L/usr/local/lib

INCLUDE_PATHS = -I$(SRC_DIR) -I$(CORE_DIR) -I$(SOLVER_DIR) -I$(PARSING_DIR) -I$(QUESTA_HOME)/include

# Gecode libraries
GECODE_LIBS = -lgecodesearch -lgecodeint -lgecodefloat -lgecodekernel -lgecodesupport -lpthread

# JSON file absolute path (for compilation)
JSON_PATH_ABS = $(shell realpath $(JSON_FILE) 2>/dev/null || echo $(JSON_FILE))

# Compiler flags
COMPILE_FLAGS = g++ -std=c++17 -DJSON_FILE_PATH=\"$(JSON_PATH_ABS)\" $(INCLUDE_PATHS) $(LOCAL_INCLUDE)

# Linker flags
ALL_LIBS = $(LOCAL_LIB_PATH) $(GECODE_LIBS)
LDFLAGS = $(ALL_LIBS) -static-libgcc -static-libstdc++

# ============================================================================
# Build Targets
# ============================================================================

all: slang worklib compile foreign_static optimize sim_opt

all_no_dpi: slang worklib compile_no_dpi optimize sim_opt_no_dpi

debug: slang worklib compile-debug run-debug

# ============================================================================
# Slang Parsing
# ============================================================================
slang:
	slang \
		$(SV_FILE) $(REAL_CONSTRAINTS) $(PACKAGES) \
		--ast-json $(JSON_FILE) \
		-Wno-unknown-sys-name \
		--ignore-unknown-modules \
		--std 1800-2023

# ============================================================================
# QuestaSim Compilation
# ============================================================================
worklib:
	vlib work

compile:
	vlog -cover sbceft -suppress 2583 -suppress 13314 \
	-dpiheader $(DPI_HEADER) \
	$(if $(NUM_ITER),+define+NUM_OF_ITERATIONS=$(NUM_ITER)) \
	$(INCLUDE_DIRS) $(ADDED_FILES) $(SYSTEM_FILES)

compile_no_dpi:
	vlog -cover sbceft -suppress 2583 -suppress 13314 \
	$(if $(NUM_ITER),+define+NUM_OF_ITERATIONS=$(NUM_ITER)) \
	$(INCLUDE_DIRS) $(ADDED_FILES) $(SYSTEM_FILES)

compile_mac:
	g++ -std=c++17 -g -O0 '-DJSON_FILE_PATH="$(JSON_FILE)"' \
		-I/Users/dariotedesco/.local/include -I/opt/homebrew/include \
		-Isrc/core -Isrc/solver -Isrc/parsing \
		src/main.cpp \
		src/core/structs.cpp \
		src/core/constraints.cpp \
		src/parsing/json_parser.cpp \
		src/solver/svmodel.cpp \
		src/solver/dist_brancher.cpp \
		src/solver/constraint_apply.cpp \
		src/solver/constraint_reify.cpp \
		src/solver/solution_extract.cpp \
		src/solver/variable_creation.cpp \
		src/solver/solver_utils.cpp \
		src/solver/svsolver.cpp \
		-L/Users/dariotedesco/.local/lib \
		-lgecodesearch -lgecodeint -lgecodefloat -lgecodekernel \
		-lgecodesupport -lgecodegist -lpthread \
		-o main

# ============================================================================
# C++ Build
# ============================================================================
compile-debug:
	$(COMPILE_FLAGS) $(DEBUG_SRC) -o $(DEBUG_EXECUTABLE) $(LDFLAGS)

run-debug:
	./$(DEBUG_EXECUTABLE)

foreign_static: $(FOREIGN_SRC) $(ALL_HEADERS)
	$(COMPILE_FLAGS) -fPIC -shared $(FOREIGN_SRC) -o $(SO_FILE) $(LDFLAGS)

# ============================================================================
# Simulation
# ============================================================================
optimize:
	vopt +acc +cover=sbceft $(TOP_MODULE) -o $(OPT_MODULE)

sim_opt:
	vsim -dpicpppath /usr/bin/gcc \
	-batch \
	-coverage \
	-l $(LOG_FILE) \
	-sv_seed $(SEED) \
	-do "run -all; coverage save coverage.ucdb; coverage report -cvg -details; quit" \
	$(OPT_MODULE) \
	-sv_lib foreign

sim_opt_no_dpi:
	vsim -dpicpppath /usr/bin/gcc \
	-batch \
	-coverage \
	-l $(LOG_FILE) \
	-sv_seed $(SEED) \
	-do "run -all; coverage save coverage.ucdb; coverage report -cvg -details; quit" \
	$(OPT_MODULE)

sim:
	vsim -dpicpppath /usr/bin/gcc -c -l $(LOG_FILE) -sv_seed $(SEED) work.$(TOP_MODULE) -do "run -all; quit"

# ============================================================================
# Test Suite
# ============================================================================
test_all:
	@echo "========================================="
	@echo "Running all tests..."
	@total=$(words $(TEST_FILES)); \
	echo "Found $$total test files"; \
	echo "========================================="
	@passed=0; \
	failed=0; \
	failed_tests=""; \
	current=0; \
	total=$(words $(TEST_FILES)); \
	for test in $(TEST_FILES); do \
		if [ "$$test" = "real.sv" ]; then \
			continue; \
		fi; \
		current=$$((current + 1)); \
		echo ""; \
		printf "[%2d/%2d] Running test: %s\n" $$current $$total "$$test"; \
		echo "-----------------------------------"; \
		$(MAKE) clean > /dev/null 2>&1; \
		if [ "$$test" = "test_real_constraints.sv" ]; then \
			REAL_ARGS="REAL_CONSTRAINTS=$(TEST_DIR)/real.sv"; \
		else \
			REAL_ARGS=""; \
		fi; \
		if $(MAKE) all SV_FILE=$(TEST_DIR)/$$test $$REAL_ARGS > test_$$test.log 2>&1; then \
			echo "PASSED"; \
			passed=$$((passed + 1)); \
		else \
			echo "FAILED"; \
			failed=$$((failed + 1)); \
			failed_tests="$$failed_tests $$test"; \
		fi; \
	done; \
	echo ""; \
	echo "========================================="; \
	if [ $$total -gt 0 ]; then \
		pass_rate=$$(echo "scale=1; $$passed * 100 / $$total" | bc); \
		printf "Results: %d passed, %d failed (%.1f%% pass rate)\n" $$passed $$failed $$pass_rate; \
	else \
		echo "Results: No tests found"; \
	fi; \
	if [ $$failed -gt 0 ]; then \
		echo ""; \
		echo "Failed tests:"; \
		for test in $$failed_tests; do \
			echo "$$test (see test_$$test.log)"; \
		done; \
	fi; \
	echo "========================================="; \
	if [ $$failed -gt 0 ]; then \
		exit 1; \
	else \
		echo "All tests passed!"; \
	fi

# ============================================================================
# Coverage Analysis
# ============================================================================
viewcov:
	vsim -viewcov coverage.ucdb

report:
	vcover report -html -htmldir cov_html coverage.ucdb

report_txt:
	vcover report coverage.ucdb

report_cvg_html:
	vcover report -html -htmldir cov_html_cvg -cvg coverage.ucdb

report_cvg:
	vcover report -cvg -details coverage.ucdb

# ============================================================================
# Batch Testing
# ============================================================================
run-sim-opt-with-counter:
	@LOG_DIR=log_$(NUM_ITER); REPORT_FILE=$$LOG_DIR/_report_$(NUM_ITER).txt; \
	mkdir -p $$LOG_DIR; \
	rm -f $$REPORT_FILE; \
	$(MAKE) slang; \
	$(MAKE) worklib; \
	$(MAKE) compile; \
	$(MAKE) foreign_static; \
	$(MAKE) optimize; \
	passed=0; failed=0; total_cov=0; count=0; \
	for i in $$(seq 1 1000); do \
		$(MAKE) sim_opt LOG_FILE=$$LOG_DIR/$${i}.log SEED=$${i} || exit 1; \
		coverage=$$(grep "TOTAL COVERGROUP COVERAGE:" $$LOG_DIR/$${i}.log | sed -E 's/.*TOTAL COVERGROUP COVERAGE: *([0-9.]+)%.*/\1/'); \
		if [ -n "$$coverage" ]; then \
			total_cov=$$(echo "$$total_cov + $$coverage" | bc); \
			count=$$((count+1)); \
		fi; \
		if [ "$$(echo "$$coverage == 100.00" | bc)" -eq 1 ]; then \
			passed=$$((passed+1)); \
		else \
			failed=$$((failed+1)); \
		fi; \
		printf "Iteration %3d: Coverage=%6.2f%% | Passed=%d | Failed=%d\n" $$i $$coverage $$passed $$failed; \
		printf "%3d %6.2f\n" $$i $$coverage >> $$REPORT_FILE; \
	done; \
	average=$$(echo "scale=2; $$total_cov / $$count" | bc); \
	echo "---------------------------------------"; \
	echo "Summary:"; \
	echo "  Total simulations: $$count"; \
	echo "  Passed (100%%): $$passed"; \
	echo "  Failed (<100%%): $$failed"; \
	echo "  Average coverage: $$average%"; \
	echo "---------------------------------------"; \
	sed -i "1iSummary:\n  Total simulations: $$count\n  Passed (100%%): $$passed\n  Failed (<100%%): $$failed\n  Average coverage: $$average%\n---------------------------------------" $$REPORT_FILE; \
	echo "Report saved to $$REPORT_FILE"

multiple-runs:
	$(MAKE) run-sim-opt-with-counter NUM_ITER=10
	$(MAKE) run-sim-opt-with-counter NUM_ITER=15
	$(MAKE) run-sim-opt-with-counter NUM_ITER=20
	$(MAKE) run-sim-opt-with-counter NUM_ITER=30
	$(MAKE) run-sim-opt-with-counter NUM_ITER=40
	$(MAKE) run-sim-opt-with-counter NUM_ITER=50
	$(MAKE) run-sim-opt-with-counter NUM_ITER=60
	$(MAKE) run-sim-opt-with-counter NUM_ITER=70
	$(MAKE) run-sim-opt-with-counter NUM_ITER=80
	$(MAKE) run-sim-opt-with-counter NUM_ITER=90
	$(MAKE) run-sim-opt-with-counter NUM_ITER=100

# ============================================================================
# Clean
# ============================================================================
clean:
	rm -rf work
	rm -f transcript vsim.wlf
	rm -f $(SO_FILE) *.dll
	rm -f $(TEST_DIR)/*.json *.json
	rm -f exports.obj
	rm -f $(DPI_HEADER)
	rm -f $(LOG_FILE) *.log
	rm -f *.ucdb
	rm -f $(DEBUG_EXECUTABLE)
	rm -f test_*.log

clean-test-logs:
	rm -f test_*.log

.PHONY: all all_no_dpi debug slang worklib compile compile_no_dpi
.PHONY: compile-debug run-debug foreign_static optimize sim_opt sim_opt_no_dpi sim
.PHONY: test-all viewcov report report_txt report_cvg_html report_cvg
.PHONY: run-sim-opt-with-counter multiple-runs clean clean-test-logs