# Contributing

Thank you for contributing to **alpaca-markets-cpp**. See [README.md](README.md) for platform dependencies and [ARCHITECTURE.md](ARCHITECTURE.md) for module boundaries.

## Windows 11 and Ubuntu on WSL

Run these commands from the repository root. Each platform needs its own build directory.

### Windows 11 or later (x64)

Install Visual Studio 2022 17.14+ with **Desktop development with C++**, Git, Python 3,
Ninja and CMake 3.31+. From Start, open **x64 Native Tools Command Prompt
for VS 2022** and run `powershell -NoProfile`. Check that `$env:VSCMD_ARG_TGT_ARCH`
prints `x64` and `cl` reports version 19.44 or newer for x64.
If `cmake --version` selects an older bundled copy, put the newer CMake
`bin` directory first on `PATH` in that shell. Set `$env:VCPKG_ROOT` to a
[bootstrapped vcpkg checkout](https://learn.microsoft.com/vcpkg/get_started/get-started).
CMake installs dependencies from `vcpkg.json` on the first configure.

```powershell
cmake -S . -B build-windows -G Ninja -DCMAKE_BUILD_TYPE=Release `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows -DALPACA_MARKETS_BUILD_CLI=ON
cmake --build build-windows --parallel 4
ctest --test-dir build-windows --output-on-failure
```

### Ubuntu on WSL 2

Use Ubuntu 24.04 or 26.04 with GCC 13+ and CMake 3.31+. Clone with Linux Git
under `~/src` and run the commands in Ubuntu.
Ubuntu 24.04 ships CMake 3.28, so the commands below install a newer copy with pipx.

```bash
sudo apt update
sudo apt install build-essential git cmake ninja-build pkg-config python3 pipx \
  libssl-dev zlib1g-dev libwebsockets-dev libbrotli-dev
. /etc/os-release
if [ "$VERSION_ID" = "24.04" ]; then
  pipx install 'cmake>=3.31'
  export PATH="$HOME/.local/bin:$PATH"
fi
cmake -S . -B build-wsl -G Ninja -DCMAKE_BUILD_TYPE=Release -DALPACA_MARKETS_BUILD_CLI=ON
cmake --build build-wsl --parallel 4
ctest --test-dir build-wsl --output-on-failure
```

## Local developer workflow

```sh
make build        # Release build (library, tests, examples)
make cli          # Build read-only alpaca-cli
make test         # Run unit, loopback HTTP/WS, property, and fuzz-corpus tests
make lint         # Check clang-format and explicit-type policy (tools/cpp_auto_audit.py)
make format       # Auto-format C++ sources in place
make docs         # Build Doxygen 1.18 API reference (zero warnings enforced)
make bench        # Build and dry-run Google Benchmark suite
make consumers    # Verify installed package, FetchContent, and README C++ snippets
```

### Sanitizers, static analysis, and fuzzing

```sh
make sanitize     # Debug ASan + UBSan (-fno-sanitize-recover=all)
make tsan         # Debug ThreadSanitizer
make tidy CMAKE_ARGS="-DCMAKE_CXX_COMPILER=clang++-18 -DCMAKE_CXX_FLAGS=-stdlib=libc++"
make fuzz CMAKE_ARGS="-DCMAKE_CXX_COMPILER=clang++-19"
mkdir -p build-fuzz/corpus/rest_json build-fuzz/corpus/ws_frame build-fuzz/corpus/order_request
./build-fuzz/tests/fuzz/alpaca_fuzz_rest_json build-fuzz/corpus/rest_json tests/fuzz/corpus/rest_json -runs=3000
./build-fuzz/tests/fuzz/alpaca_fuzz_ws_frame build-fuzz/corpus/ws_frame tests/fuzz/corpus/ws_frame -runs=3000
./build-fuzz/tests/fuzz/alpaca_fuzz_order_request build-fuzz/corpus/order_request tests/fuzz/corpus/order_request -runs=3000
npx --yes markdownlint-cli2 "**/*.md"
```

## Coding standards

- **Language & formatting:** C++23, 4-space indentation, 120-column limit (`.clang-format`, enforced with `clang-format-18`).
- **Explicit local types:** Spell out local variable types directly (`tools/cpp_auto_audit.py`). Structured bindings, lambda objects, iterator calls, and documented `// auto-ok` idioms are permitted.
- **Lean, modular code:** Avoid duplicated logic blocks; extract shared helpers in `src/detail/` or anonymous namespaces. Keep public headers free of Glaze, cpp-httplib, and libwebsockets includes.
- **Public documentation:** Add concise Doxygen comments (`@brief`, `@param`, `@return`) on public types and methods so `make docs` passes with zero warnings.
- **Testing & safety:** Add offline regression tests for behavior changes. Never commit credentials, never access personal config directories in tests, and never route live or paper orders from automated tests.

## Pull requests and issues

- Use the repository's `.github/ISSUE_TEMPLATE/` issue templates and `.github/pull_request_template.md` pull request template.
- Keep PRs focused, update [CHANGELOG.md](CHANGELOG.md) for user-visible changes, and ensure all CI jobs (Linux x86_64/arm64, macOS, Windows, ASan+UBSan, TSan, clang-tidy, fuzz corpus replay, consumers, docs, and markdown-lint) pass before merging.
- Report security issues privately via [SECURITY.md](SECURITY.md). Participation is governed by the [Code of Conduct](CODE_OF_CONDUCT.md), and contributions are licensed under the [MIT License](LICENSE).
