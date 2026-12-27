# Tests CMakeLists.txt

file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "*_test.cpp")

add_executable(alpaca_markets_tests ${TEST_SOURCES})
alpaca_set_warnings(alpaca_markets_tests)

target_link_libraries(alpaca_markets_tests
    PRIVATE
        alpaca_markets
        ${ALPACA_MARKETS_WEBSOCKETS_TARGET}
        glaze::glaze
        GTest::gtest
        GTest::gtest_main
)
target_include_directories(alpaca_markets_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_definitions(alpaca_markets_tests PRIVATE
    ALPACA_FUZZ_CORPUS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fuzz/corpus"
)

include(GoogleTest)
gtest_discover_tests(alpaca_markets_tests PROPERTIES TIMEOUT 30)

# Glaze parse-throughput regression guard.
add_executable(alpaca_markets_parse_benchmark
    parse_benchmark.cpp
)
alpaca_set_warnings(alpaca_markets_parse_benchmark)
target_link_libraries(alpaca_markets_parse_benchmark PRIVATE
    alpaca_markets
)
if(ALPACA_MARKETS_ENABLE_SANITIZERS OR ALPACA_MARKETS_ENABLE_THREAD_SANITIZER)
    add_test(NAME alpaca_markets_parse_benchmark COMMAND alpaca_markets_parse_benchmark --no-timing)
else()
    add_test(NAME alpaca_markets_parse_benchmark COMMAND alpaca_markets_parse_benchmark $<$<CONFIG:Debug>:--no-timing>)
    # Keep the latency guard isolated even when CTest schedules the rest of the suite in parallel.
    set_tests_properties(alpaca_markets_parse_benchmark PROPERTIES RUN_SERIAL TRUE)
endif()
set_tests_properties(alpaca_markets_parse_benchmark PROPERTIES TIMEOUT 30)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_executable(alpaca_markets_rest_probe rest_transport_probe.cpp)
alpaca_set_warnings(alpaca_markets_rest_probe)
target_link_libraries(alpaca_markets_rest_probe PRIVATE alpaca::markets)
add_test(NAME alpaca_markets_rest_transport
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_rest_transport.py"
        $<TARGET_FILE:alpaca_markets_rest_probe>)
set_tests_properties(alpaca_markets_rest_transport PROPERTIES TIMEOUT 30)

# cpp-httplib uses OpenSSL's SSL_CERT_FILE trust path on Linux.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_program(ALPACA_TEST_OPENSSL openssl)
    if(ALPACA_TEST_OPENSSL)
        target_compile_definitions(alpaca_markets_rest_probe PRIVATE ALPACA_TEST_TLS_CLOSE)
        target_link_options(alpaca_markets_rest_probe PRIVATE "LINKER:--wrap=SSL_write")
        add_test(NAME alpaca_markets_rest_tls_close
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/test_rest_tls_close.py"
                $<TARGET_FILE:alpaca_markets_rest_probe> "${ALPACA_TEST_OPENSSL}")
        set_tests_properties(alpaca_markets_rest_tls_close PROPERTIES TIMEOUT 30)
    endif()
endif()
