BUILD_DIR ?= build
CMAKE_BUILD_TYPE ?= Release
CMAKE_ARGS ?=
CTEST_FLAGS := --output-on-failure --no-tests=error --timeout 120
# Honor smaller caller limits while keeping both suites bounded (CTest treats zero as unlimited).
TEST_JOBS := $(or $(filter 1 2 3,$(CTEST_PARALLEL_LEVEL)),4)
SANITIZER_TEST_JOBS := $(or $(filter 1,$(CTEST_PARALLEL_LEVEL)),2)
CLANG_FORMAT ?= clang-format
DOXYGEN ?= doxygen
PYTHON ?= python3
NPROC ?= $(shell nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)
UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Linux)
ASAN_OPTIONS_DEFAULT := detect_leaks=1:detect_stack_use_after_return=1:strict_string_checks=1
else
ASAN_OPTIONS_DEFAULT := detect_stack_use_after_return=1:strict_string_checks=1
endif
SOURCES := $(shell find include src tests examples apps benchmarks 2>/dev/null -type f \( -name '*.hpp' -o -name '*.cpp' \))

.PHONY: all configure build debug cli smart-build models rest stream test lint format sanitize tsan configure-tidy tidy bench fuzz docs consumers clean help

all: build

configure:
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=$(CMAKE_BUILD_TYPE) $(CMAKE_ARGS)

build: configure
	cmake --build $(BUILD_DIR) --parallel $(NPROC)

debug:
	$(MAKE) build BUILD_DIR=build-debug CMAKE_BUILD_TYPE=Debug

cli:
	cmake -S . -B $(BUILD_DIR) -DCMAKE_BUILD_TYPE=$(CMAKE_BUILD_TYPE) -DALPACA_MARKETS_BUILD_CLI=ON $(CMAKE_ARGS)
	cmake --build $(BUILD_DIR) --target alpaca-cli --parallel $(NPROC)

smart-build: build

models rest stream: configure
	cmake --build $(BUILD_DIR) --target alpaca_markets_$@ --parallel $(NPROC)

test: build
	ctest --test-dir $(BUILD_DIR) $(CTEST_FLAGS) --parallel $(TEST_JOBS)

lint:
	$(CLANG_FORMAT) --dry-run --Werror $(SOURCES)
	$(PYTHON) tools/cpp_auto_audit.py

format:
	$(CLANG_FORMAT) -i $(SOURCES)

sanitize:
	cmake -S . -B build-asan -DCMAKE_BUILD_TYPE=Debug -DALPACA_MARKETS_ENABLE_SANITIZERS=ON \
		-DALPACA_MARKETS_BUILD_EXAMPLES=OFF $(CMAKE_ARGS)
	cmake --build build-asan --parallel $(NPROC)
	ASAN_OPTIONS=$${ASAN_OPTIONS:-$(ASAN_OPTIONS_DEFAULT)} \
	UBSAN_OPTIONS=$${UBSAN_OPTIONS:-halt_on_error=1:print_stacktrace=1} \
		ctest --test-dir build-asan $(CTEST_FLAGS) --parallel $(SANITIZER_TEST_JOBS)

tsan:
	cmake -S . -B build-tsan -DCMAKE_BUILD_TYPE=Debug -DALPACA_MARKETS_ENABLE_THREAD_SANITIZER=ON \
		-DALPACA_MARKETS_BUILD_EXAMPLES=OFF $(CMAKE_ARGS)
	cmake --build build-tsan --parallel $(NPROC)
	TSAN_OPTIONS=halt_on_error=1:second_deadlock_stack=1 \
		ctest --test-dir build-tsan $(CTEST_FLAGS) --parallel $(SANITIZER_TEST_JOBS)

configure-tidy:
	cmake -S . -B build-tidy -DCMAKE_BUILD_TYPE=Debug -DALPACA_MARKETS_ENABLE_CLANG_TIDY=ON \
		-DALPACA_MARKETS_BUILD_TESTS=OFF -DALPACA_MARKETS_BUILD_EXAMPLES=OFF $(CMAKE_ARGS)

tidy: configure-tidy
	cmake --build build-tidy --parallel $(NPROC)

bench:
	cmake -S . -B build-bench -DCMAKE_BUILD_TYPE=Release -DALPACA_MARKETS_BUILD_BENCHMARKS=ON \
		-DALPACA_MARKETS_BUILD_TESTS=OFF -DALPACA_MARKETS_BUILD_EXAMPLES=OFF $(CMAKE_ARGS)
	cmake --build build-bench --target alpaca_markets_benchmarks --parallel $(NPROC)
	./build-bench/benchmarks/alpaca_markets_benchmarks --benchmark_dry_run=true

fuzz:
	cmake -S . -B build-fuzz -DCMAKE_BUILD_TYPE=Debug -DALPACA_MARKETS_BUILD_FUZZERS=ON \
		-DALPACA_MARKETS_BUILD_TESTS=OFF -DALPACA_MARKETS_BUILD_EXAMPLES=OFF $(CMAKE_ARGS)
	cmake --build build-fuzz --parallel $(NPROC)

docs:
	ALPACA_DOCS_VERSION="$$(bash tools/project_version.sh)" $(DOXYGEN) docs/Doxyfile

consumers:
	bash tools/test_consumers.sh $(CMAKE_ARGS)

clean:
	rm -rf $(BUILD_DIR) build-debug build-asan build-tsan build-tidy build-bench build-fuzz build-docs

help:
	@echo 'Targets: build debug cli test lint format sanitize tsan tidy bench fuzz docs consumers clean models rest stream'
	@echo 'Variables: NPROC=4, BUILD_DIR=build, CMAKE_BUILD_TYPE=Release, CMAKE_ARGS=..., CLANG_FORMAT=clang-format'
