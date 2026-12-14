# Built only when ALPACA_MARKETS_BUILD_BENCHMARKS=ON. Never installed.
add_executable(alpaca_markets_benchmarks
    alloc_counter.cpp
    benchmarks.cpp
)
alpaca_set_warnings(alpaca_markets_benchmarks)
target_compile_features(alpaca_markets_benchmarks PRIVATE cxx_std_23)
target_link_libraries(alpaca_markets_benchmarks PRIVATE
    alpaca::markets
    glaze::glaze
    benchmark::benchmark
    benchmark::benchmark_main
)
target_include_directories(alpaca_markets_benchmarks PRIVATE
    ${PROJECT_SOURCE_DIR}/src
)
