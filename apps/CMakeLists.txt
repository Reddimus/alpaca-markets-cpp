# Built only when ALPACA_MARKETS_BUILD_CLI=ON.
add_executable(alpaca-cli alpaca_cli.cpp)
alpaca_set_warnings(alpaca-cli)
target_compile_features(alpaca-cli PRIVATE cxx_std_23)
target_link_libraries(alpaca-cli PRIVATE alpaca::markets)

if(NOT (ALPACA_MARKETS_BUILD_FUZZERS OR ALPACA_MARKETS_ENABLE_SANITIZERS OR ALPACA_MARKETS_ENABLE_THREAD_SANITIZER))
    install(TARGETS alpaca-cli RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
endif()
