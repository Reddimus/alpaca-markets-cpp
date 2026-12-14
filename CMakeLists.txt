cmake_minimum_required(VERSION 3.31)
project(alpaca_markets VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

if(PROJECT_IS_TOP_LEVEL)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
endif()

# Options
option(ALPACA_MARKETS_BUILD_TESTS "Build tests" ${PROJECT_IS_TOP_LEVEL})
option(ALPACA_MARKETS_BUILD_EXAMPLES "Build examples" ${PROJECT_IS_TOP_LEVEL})
option(ALPACA_MARKETS_BUILD_CLI "Build the read-only alpaca-cli binary" OFF)
option(ALPACA_MARKETS_BUILD_BENCHMARKS "Build Google Benchmark suite (never installed)" OFF)
option(ALPACA_MARKETS_BUILD_FUZZERS "Build libFuzzer targets (requires Clang with libFuzzer)" OFF)
option(ALPACA_MARKETS_USE_SYSTEM_HTTPLIB "Use system cpp-httplib instead of FetchContent" OFF)
option(ALPACA_MARKETS_ENABLE_SANITIZERS "Enable AddressSanitizer and UBSan" OFF)
option(ALPACA_MARKETS_ENABLE_THREAD_SANITIZER "Enable ThreadSanitizer" OFF)
option(ALPACA_MARKETS_ENABLE_CLANG_TIDY "Run clang-tidy while compiling library targets" OFF)
option(ALPACA_MARKETS_WARNINGS_AS_ERRORS "Treat compiler warnings on project targets as errors" OFF)

if(ALPACA_MARKETS_ENABLE_CLANG_TIDY)
    find_program(ALPACA_MARKETS_CLANG_TIDY_EXECUTABLE NAMES clang-tidy REQUIRED)
endif()

function(alpaca_set_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 $<$<BOOL:${ALPACA_MARKETS_WARNINGS_AS_ERRORS}>:/WX>)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic
            $<$<BOOL:${ALPACA_MARKETS_WARNINGS_AS_ERRORS}>:-Werror>)
    endif()
endfunction()

function(alpaca_configure_target target)
    alpaca_set_warnings(${target})
    if(ALPACA_MARKETS_ENABLE_CLANG_TIDY)
        set_property(TARGET ${target} PROPERTY CXX_CLANG_TIDY
            "${ALPACA_MARKETS_CLANG_TIDY_EXECUTABLE};--warnings-as-errors=*")
    endif()
endfunction()

if(ALPACA_MARKETS_ENABLE_SANITIZERS AND ALPACA_MARKETS_ENABLE_THREAD_SANITIZER)
    message(FATAL_ERROR "ALPACA_MARKETS_ENABLE_SANITIZERS and ALPACA_MARKETS_ENABLE_THREAD_SANITIZER require separate builds")
endif()
if((ALPACA_MARKETS_ENABLE_SANITIZERS OR ALPACA_MARKETS_ENABLE_THREAD_SANITIZER) AND MSVC)
    message(FATAL_ERROR "Sanitizer options support GCC and Clang only")
endif()

if(ALPACA_MARKETS_BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR MSVC)
        message(FATAL_ERROR "ALPACA_MARKETS_BUILD_FUZZERS requires LLVM Clang with libFuzzer")
    endif()
    if(ALPACA_MARKETS_ENABLE_THREAD_SANITIZER)
        message(FATAL_ERROR "ALPACA_MARKETS_BUILD_FUZZERS cannot be combined with ThreadSanitizer")
    endif()
    include(CheckCXXSourceCompiles)
    include(CMakePushCheckState)
    cmake_push_check_state(RESET)
    set(CMAKE_REQUIRED_FLAGS "-fsanitize=fuzzer-no-link,address,undefined")
    set(CMAKE_REQUIRED_LINK_OPTIONS "-fsanitize=fuzzer,address,undefined")
    unset(ALPACA_MARKETS_HAS_LIBFUZZER CACHE)
    check_cxx_source_compiles(
        "#include <cstddef>\n#include <cstdint>\nextern \"C\" int LLVMFuzzerTestOneInput(const std::uint8_t*, std::size_t) { return 0; }"
        ALPACA_MARKETS_HAS_LIBFUZZER
    )
    cmake_pop_check_state()
    if(NOT ALPACA_MARKETS_HAS_LIBFUZZER)
        message(FATAL_ERROR
            "Selected Clang compiler lacks libFuzzer runtime; use LLVM Clang (for example clang++-19 or Homebrew LLVM)")
    endif()
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fsanitize=fuzzer-no-link,address,undefined>
                        -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
elseif(ALPACA_MARKETS_ENABLE_SANITIZERS)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
    add_link_options(-fsanitize=address,undefined)
endif()

if(ALPACA_MARKETS_ENABLE_THREAD_SANITIZER)
    add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
endif()

# Dependencies
include(FetchContent)

# Private JSON dependency: Glaze v9.1.0 (MIT)
FetchContent_Declare(
    glaze
    URL https://github.com/stephenberry/glaze/archive/refs/tags/v9.1.0.tar.gz
    URL_HASH SHA256=55f8a675397c505f9bee6c160e1c26b0085868f185d04d7a7727531fdbff4bd4
    EXCLUDE_FROM_ALL
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(glaze)

# Private HTTP transport: cpp-httplib v0.70.0 (MIT)
if(ALPACA_MARKETS_USE_SYSTEM_HTTPLIB)
    find_package(httplib 0.70 CONFIG REQUIRED)
else()
    FetchContent_Declare(
        httplib
        URL https://github.com/yhirose/cpp-httplib/archive/refs/tags/v0.70.0.tar.gz
        URL_HASH SHA256=8692d235059c79e96967688f172e9db0ae3a3aebceeeadbe8606f28418775a48
        EXCLUDE_FROM_ALL
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    set(HTTPLIB_INSTALL OFF CACHE BOOL "" FORCE)
    set(HTTPLIB_USE_ZSTD_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
    set(HTTPLIB_USE_BROTLI_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(httplib)
endif()

find_package(OpenSSL 3.0 REQUIRED)
find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/AlpacaWebsockets.cmake")
alpaca_find_websockets(TRUE)

# Optional Brotli compression for cpp-httplib (pkg-config on POSIX, vcpkg CMake config on Windows).
if(NOT WIN32)
    find_package(PkgConfig)
    if(PkgConfig_FOUND)
        pkg_check_modules(BROTLI IMPORTED_TARGET GLOBAL libbrotlidec libbrotlienc)
    endif()
else()
    find_package(unofficial-brotli CONFIG QUIET)
    if(unofficial-brotli_FOUND)
        add_library(PkgConfig::BROTLI INTERFACE IMPORTED GLOBAL)
        target_link_libraries(PkgConfig::BROTLI INTERFACE
            unofficial::brotli::brotlidec
            unofficial::brotli::brotlienc
            unofficial::brotli::brotlicommon
        )
        set(BROTLI_FOUND TRUE)
    endif()
endif()

# ============================================================================
# Module targets (for selective builds)
# ============================================================================

file(GLOB ALPACA_MODELS_SOURCES CONFIGURE_DEPENDS "src/models/*.cpp")
add_library(alpaca_markets_models OBJECT ${ALPACA_MODELS_SOURCES})
alpaca_configure_target(alpaca_markets_models)
target_include_directories(alpaca_markets_models PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(alpaca_markets_models PRIVATE glaze::glaze)

file(GLOB ALPACA_REST_SOURCES CONFIGURE_DEPENDS "src/rest/*.cpp")
add_library(alpaca_markets_rest OBJECT ${ALPACA_REST_SOURCES})
alpaca_configure_target(alpaca_markets_rest)
target_include_directories(alpaca_markets_rest PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(alpaca_markets_rest PRIVATE httplib::httplib OpenSSL::SSL OpenSSL::Crypto glaze::glaze)
target_compile_definitions(alpaca_markets_rest PRIVATE CPPHTTPLIB_OPENSSL_SUPPORT)
if(WIN32)
    target_compile_definitions(alpaca_markets_rest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

file(GLOB ALPACA_STREAM_SOURCES CONFIGURE_DEPENDS "src/stream/*.cpp")
add_library(alpaca_markets_stream OBJECT ${ALPACA_STREAM_SOURCES})
alpaca_configure_target(alpaca_markets_stream)
target_include_directories(alpaca_markets_stream PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(alpaca_markets_stream PRIVATE
    ${ALPACA_MARKETS_WEBSOCKETS_TARGET}
    OpenSSL::SSL
    OpenSSL::Crypto
    glaze::glaze
)
if(WIN32)
    target_compile_definitions(alpaca_markets_stream PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

# ============================================================================
# Main library (combines all modules)
# ============================================================================
add_library(alpaca_markets
    $<TARGET_OBJECTS:alpaca_markets_models>
    $<TARGET_OBJECTS:alpaca_markets_rest>
    $<TARGET_OBJECTS:alpaca_markets_stream>
)

target_include_directories(alpaca_markets PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)

target_compile_features(alpaca_markets PUBLIC cxx_std_23)

target_link_libraries(alpaca_markets
    PUBLIC
        ${ALPACA_MARKETS_WEBSOCKETS_TARGET}
        OpenSSL::SSL
        OpenSSL::Crypto
        ZLIB::ZLIB
        Threads::Threads
)

if(ALPACA_MARKETS_USE_SYSTEM_HTTPLIB)
    target_link_libraries(alpaca_markets PRIVATE httplib::httplib)
endif()

set(ALPACA_MARKETS_BROTLI_ENABLED FALSE)
if(BROTLI_FOUND)
    target_link_libraries(alpaca_markets PUBLIC PkgConfig::BROTLI)
    target_compile_definitions(alpaca_markets_rest PRIVATE CPPHTTPLIB_BROTLI_SUPPORT)
    target_link_libraries(alpaca_markets_rest PRIVATE PkgConfig::BROTLI)
    set(ALPACA_MARKETS_BROTLI_ENABLED TRUE)
endif()

if(APPLE)
    target_link_libraries(alpaca_markets PUBLIC
        "-framework CFNetwork" "-framework CoreFoundation" "-framework Security")
elseif(WIN32)
    target_link_libraries(alpaca_markets PUBLIC ws2_32 crypt32)
endif()

target_compile_definitions(alpaca_markets PRIVATE CPPHTTPLIB_OPENSSL_SUPPORT)

if((ALPACA_MARKETS_ENABLE_SANITIZERS OR ALPACA_MARKETS_BUILD_FUZZERS) AND NOT MSVC)
    target_link_options(alpaca_markets INTERFACE -fsanitize=address,undefined)
endif()
if(ALPACA_MARKETS_ENABLE_THREAD_SANITIZER AND NOT MSVC)
    target_link_options(alpaca_markets INTERFACE -fsanitize=thread)
endif()

add_library(alpaca::markets ALIAS alpaca_markets)
set_target_properties(alpaca_markets PROPERTIES EXPORT_NAME markets)

# Tests
if(ALPACA_MARKETS_BUILD_TESTS)
    enable_testing()

    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.18.0.tar.gz
        URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
        EXCLUDE_FROM_ALL
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    foreach(third_party_target gtest gtest_main gmock gmock_main)
        if(TARGET ${third_party_target})
            target_compile_options(${third_party_target} PRIVATE $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-w>)
        endif()
    endforeach()

    add_subdirectory(tests)
endif()

# Fuzzers
if(ALPACA_MARKETS_BUILD_FUZZERS)
    add_subdirectory(tests/fuzz)
endif()

# Benchmarks
if(ALPACA_MARKETS_BUILD_BENCHMARKS)
    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_GTEST_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
        benchmark
        URL https://github.com/google/benchmark/archive/refs/tags/v1.10.0.tar.gz
        URL_HASH SHA256=acc5c7c0fbed855c4aaa2d7c3c36fb82b0c15c28f4e151e3f679c2fc0aa404af
        EXCLUDE_FROM_ALL
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(benchmark)
    add_subdirectory(benchmarks)
endif()

# Examples
if(ALPACA_MARKETS_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

include(GNUInstallDirs)

# CLI binary (opt-in)
if(ALPACA_MARKETS_BUILD_CLI)
    add_subdirectory(apps)
endif()

# Installation (skip when built with sanitizers or fuzzer coverage)
if(NOT (ALPACA_MARKETS_BUILD_FUZZERS OR ALPACA_MARKETS_ENABLE_SANITIZERS OR ALPACA_MARKETS_ENABLE_THREAD_SANITIZER))
    include(CMakePackageConfigHelpers)

    set(alpaca_markets_INSTALL_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/alpaca_markets")

    configure_package_config_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/alpaca_markets-config.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/alpaca_markets-config.cmake"
        INSTALL_DESTINATION "${alpaca_markets_INSTALL_CMAKEDIR}"
    )

    write_basic_package_version_file(
        "${CMAKE_CURRENT_BINARY_DIR}/alpaca_markets-config-version.cmake"
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMajorVersion
    )

    install(TARGETS alpaca_markets
        EXPORT alpaca_markets_targets
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )

    export(EXPORT alpaca_markets_targets
        FILE "${CMAKE_CURRENT_BINARY_DIR}/alpaca_markets-targets.cmake"
        NAMESPACE alpaca::
    )

    install(DIRECTORY include/alpaca
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )

    install(EXPORT alpaca_markets_targets
        FILE alpaca_markets-targets.cmake
        NAMESPACE alpaca::
        DESTINATION ${alpaca_markets_INSTALL_CMAKEDIR}
    )

    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/alpaca_markets-config.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/alpaca_markets-config-version.cmake"
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/AlpacaWebsockets.cmake"
        DESTINATION ${alpaca_markets_INSTALL_CMAKEDIR}
    )

    install(FILES "${PROJECT_SOURCE_DIR}/LICENSE"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/alpaca_markets"
    )
    if(DEFINED glaze_SOURCE_DIR AND EXISTS "${glaze_SOURCE_DIR}/LICENSE")
        install(FILES "${glaze_SOURCE_DIR}/LICENSE"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/alpaca_markets"
            RENAME "glaze-LICENSE"
        )
    endif()
    if(DEFINED httplib_SOURCE_DIR AND EXISTS "${httplib_SOURCE_DIR}/LICENSE")
        install(FILES "${httplib_SOURCE_DIR}/LICENSE"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/alpaca_markets"
            RENAME "httplib-LICENSE"
        )
    endif()
endif()
