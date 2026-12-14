vcpkg_check_linkage(ONLY_STATIC_LIBRARY)

vcpkg_from_github(
    OUT_SOURCE_PATH source_path
    REPO Reddimus/alpaca-markets-cpp
    REF "v${VERSION}"
    SHA512 a1fe1565e90ee17c5ca623d02e064ac8e03ccba7cd11221be69bc9eb1d85ea9617bbe210ecc641d67e36b9b0fcc80268b83f91a44d5e981baa051447aa3168c5
)

vcpkg_from_github(
    OUT_SOURCE_PATH glaze_path
    REPO stephenberry/glaze
    REF v9.1.0
    SHA512 220c4648ffe06959f3a524df632f972c92c5cf419edf5e71b17201b49bda339730cb3c33b8d07b042c4e7917c1d221d212e7ca640dc1f666acf8b4138a6e3f7d
)

vcpkg_from_github(
    OUT_SOURCE_PATH httplib_path
    REPO yhirose/cpp-httplib
    REF v0.70.0
    SHA512 37f4ac151ba4a012919b55998894f18ad69569ce107d629b0b0cc5d55f4cf18f6c01c1433ac836c340bf5a19091fd10cbada07d65ce39e6209e56b8ffaf40a69
)

vcpkg_cmake_configure(
    SOURCE_PATH "${source_path}"
    OPTIONS
        "-DFETCHCONTENT_SOURCE_DIR_GLAZE=${glaze_path}"
        "-DFETCHCONTENT_SOURCE_DIR_HTTPLIB=${httplib_path}"
        -DALPACA_MARKETS_BUILD_TESTS=OFF
        -DALPACA_MARKETS_BUILD_EXAMPLES=OFF
        -DALPACA_MARKETS_BUILD_CLI=OFF
        -DALPACA_MARKETS_BUILD_BENCHMARKS=OFF
        -DALPACA_MARKETS_BUILD_FUZZERS=OFF
)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup(PACKAGE_NAME alpaca_markets CONFIG_PATH lib/cmake/alpaca_markets)
file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")

set(licenses "${CURRENT_PACKAGES_DIR}/share/licenses/alpaca_markets")
vcpkg_install_copyright(
    FILE_LIST
        "${licenses}/LICENSE"
        "${licenses}/glaze-LICENSE"
        "${licenses}/httplib-LICENSE"
)
file(REMOVE_RECURSE
    "${CURRENT_PACKAGES_DIR}/debug/include"
    "${CURRENT_PACKAGES_DIR}/debug/share"
    "${CURRENT_PACKAGES_DIR}/share/licenses"
)
