# Built only when ALPACA_MARKETS_BUILD_FUZZERS=ON (requires LLVM Clang with libFuzzer). Never installed.
foreach(name rest_json ws_frame order_request)
    add_executable(alpaca_fuzz_${name} fuzz_${name}.cpp)
    alpaca_set_warnings(alpaca_fuzz_${name})
    target_compile_features(alpaca_fuzz_${name} PRIVATE cxx_std_23)
    target_link_libraries(alpaca_fuzz_${name} PRIVATE alpaca::markets)
    target_compile_options(alpaca_fuzz_${name} PRIVATE -fsanitize=fuzzer)
    target_link_options(alpaca_fuzz_${name} PRIVATE -fsanitize=fuzzer)
endforeach()
