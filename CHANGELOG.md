# Changelog

All notable changes to **alpaca-markets-cpp** are recorded here. The
format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/)
and the project uses [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

## [0.3.1] - 2026-12-27

### Fixed

- **WebSocket concurrency, callback ordering, and secret hygiene (`stream::Client`):**
  - Deliver all `onStateChange` transitions (`Connecting`, `Connected`, `Authenticated`, `Disconnecting`, `Disconnected`) sequentially on the service thread, eliminating cross-thread data races and out-of-order state callbacks during `start()` and `stop()`.
  - Defer joining workers retired from stream callbacks and reap exited workers non-blockingly using OS-level exit checks without a background thread, retaining each pool across teardown so shutdown cannot hit a destroyed pool; decouple `stop()` from lifecycle joining so a worker thread-local destructor calling `stop()` cannot deadlock, and preserve generation-scoped join ownership for active external `start()`, `stop()`, and `wait()` callers when a callback destroys or move-assigns the client.
  - Emit startup connection errors (excluding handshake timeouts) before `start()` returns and deliver rejected trading authorization replies to `onTradingReply` before stopping.
  - Keep the service state alive until `stop()` finishes and reject `start()` from a service callback before waiting on a concurrent join.
  - Serialize shutdown with worker launch so a concurrent start cannot lose cancellation. Keep `wait()` and failed handshake cleanup tied to the original worker.
  - Allow two stream callbacks to stop each other without waiting on each other's threads. Release pending callbacks before installing a replacement stream during move assignment.
  - Skip further delivery of a frame after a callback stops the stream. Release replaced callbacks outside the client lock and cancel pending callbacks on destruction.
  - Avoid waiting on another stream from a callback. Cap the initial handshake timeout at 65,535 seconds to prevent large durations from overflowing.
  - Zeroize outbound WebSocket frame buffers and queued payloads with `OPENSSL_cleanse`, and reject empty port delimiters (`wss://host:/path`) in `parseWebSocketUrl()`.
  - Enable `LWS_SERVER_OPTION_DO_SSL_GLOBAL_INIT` on the loopback TLS test vhost and add positive trusted-CA and hostname-mismatch loopback TLS tests.
- **REST keep-alive retry bounds & path parameter validation (`Client`):**
  - Prevent automatic resubmission of a write when TLS closes without an HTTP response. Count a stale-connection retry against the configured GET retry limit, including `noRetries()`.
  - Allow one reconnect for a stale socket within the GET retry budget, including a new connection reused after a 503. Read timeouts, oversized payloads and TLS verification failures do not trigger a reconnect.
  - Validate non-empty required ID and symbol path parameters before network I/O across Trading v2, Watchlists, Market Data v2, and Crypto v1beta3 endpoints, preventing empty path segments from misrouting mutating watchlist calls or hitting collection endpoints.
  - Reject control characters (`\r`, `\n`, `\0`, C0 controls except `\t`, and `0x7F`) in `APCA-API-KEY-ID` and `APCA-API-SECRET-KEY` credentials before sending REST requests.
- **Environment configuration & secret zeroization (`Environment`):**
  - Update auto-derived `trading_stream_url_` when `setTradingBaseURL()` changes the REST host unless `setTradingStreamURL()` or a stream environment variable explicitly configured it.
  - Treat empty POSIX environment variables (`""`) as unset so `APCA_*` fallbacks and the Paper Trading default URL apply consistently with Windows.
  - Cleanse overwritten `api_secret_key_` buffers with `OPENSSL_cleanse` in `Environment` copy-assignment and move-assignment operators.
- **Read-only CLI argument handling (`alpaca-cli`):**
  - Reject missing, empty, or flag-like symbols after `--quote` (for example `--quote --json` or `--quote ""`) and reject conflicting `--status --quote` combinations with exit code `2`; print focused sample quote output for `--sample --quote SYM`.
- **Documentation (`README.md`):**
  - Clarify that Ubuntu 24.04 requires CMake 3.31+ beyond the distro's default `apt` CMake 3.28 package.

### Documentation

- Add separate build and test instructions for native Windows 11 x64 and
  Ubuntu 24.04 or 26.04 on WSL 2 in `CONTRIBUTING.md`.

## [0.3.0] - 2026-12-14

### Added

- **C++23 `Expected<T>` API:** Added `alpaca::markets::Expected<T>` (`std::expected<T, Status>`), `Result<T>`, `toExpected()`, `toPair()`, and `client.v2()` exposing every REST method with `Expected<T>` while preserving all existing `std::pair<Status, T>` methods.
- **Real TLS WebSocket streaming (`libwebsockets` + OpenSSL 3):** Replaced the placeholder `stream::Handler::run()` with a full background-thread streaming client (`stream::Client` and updated `stream::Handler`) supporting Trading Updates (`authenticate` + `listen`) and Market Data v2, Crypto v1beta3, and Options v1beta1 (`kOptionDataStreamURLIndicative`, `kOptionDataStreamURLOPRA`) (`auth` + `subscribe`/`unsubscribe` for `trades`, `quotes`, `bars`), bounded incoming frame reassembly (`max_frame_bytes`), OpenSSL CA trust isolation, and loopback WebSocket tests.
- **Retry-After & secret hygiene:** Added `RetryConfig::parseRetryAfter()`, `RetryConfig::getDelayWithRetryAfter()` with bounded symmetric jitter (`jitter_ratio`), live GET `Retry-After` handling, and `OPENSSL_cleanse` secret zeroization in `~Environment()`, credential resets, and `~TransportPool()`.
- **Expanded Trading v2 & Crypto v1beta3 support:** Added validated `OrderRequest` (whole, fractional, `$1.00` notional equities & crypto, trailing stops, bracket/OTO/OCO, options `position_intent`), `ReplaceOrderRequest`, partial `closePosition(symbol, qty, percentage)`, `exerciseOptionPosition()`, `CryptoOrderbook` + `getLatestCryptoOrderbook(s)`, nested `Order::leg_orders`, programmatic `Environment` setters, Broker/Sandbox URL support, and `include/alpaca/markets/version.hpp`.
- **Read-only CLI (`apps/alpaca_cli.cpp`):** Added opt-in `ALPACA_MARKETS_BUILD_CLI` building `alpaca-cli` (`--version`, offline `--sample`, read-only `--status`, `--quote`, `--json`).
- **Benchmarks, fuzzing, property tests, and static analysis:** Added opt-in Google Benchmark v1.10.0 suite (`benchmarks/`), three Clang `libFuzzer` targets with seed corpora replayed in CTest (`tests/fuzz/`), deterministic SplitMix64 property tests (`tests/property_test.cpp`), `.clang-tidy`, `tools/cpp_auto_audit.py`, and ThreadSanitizer (`ALPACA_MARKETS_ENABLE_THREAD_SANITIZER`) + `-fno-sanitize-recover=all`.
- **Documentation, visuals, and packaging:** Added `ARCHITECTURE.md`, `CODE_OF_CONDUCT.md`, `docs/Doxyfile` (Doxygen 1.18 zero-warnings), `.github/workflows/docs.yml`, SVG architecture/flow diagrams and VHS demo GIF (`docs/assets/`), vcpkg overlay port (`vcpkg.json`, `ports/alpaca-markets-cpp/`, `versions/`), and Homebrew formula (`Formula/alpaca-markets-cpp.rb`).

### Changed

- **Persistent HTTP/1.1 Keep-Alive pooling:** Replaced per-request `httplib::Client` construction with thread-safe pooled keep-alive transports separated by host (Trading, Data, Broker/Sandbox) with TLS certificate verification preserved and lock-free I/O.
- **Zero double-serialization & fast Market Data decoding:** Eliminated AST re-serialization (`json_detail::write` + re-parse) across all 20 models and `src/rest/client.cpp`, and added a zero-AST compiled Glaze fast path for `Bar`/`Bars` (~6.8x faster and ~28.9x fewer allocations per multi-symbol decode).
- **Pinned dependencies:** Upgraded `CMakeLists.txt` FetchContent pins with SHA-256 verification to Glaze `v9.1.0`, cpp-httplib `v0.70.0`, GoogleTest `v1.18.0`, and Google Benchmark `v1.10.0`.
- **Expanded CI:** Added `build-linux-arm64`, `clang-tidy` (`clang-18` + `libc++`), `fuzz-corpus-replay` (`clang-19`), `sanitizers` matrix (`asan-ubsan` + `thread-sanitizer`), `consumer-smoke`, and `libwebsockets` across Linux, macOS, and Windows.

### Removed

- Pruned legacy subdirectory `Makefile` stubs and redundant subdirectory `README.md` files under `cmake/`, `examples/`, `include/`, `src/`, and `tests/`.

## [0.2.0] - 2026-10-25

### Changed

- Require CMake 3.31 and OpenSSL 3; update private Glaze to 9.0.0,
  cpp-httplib to 0.63.0, and Google Test to 1.18.0.
- Trade/quote sizes and bar volumes use double for fractional quantities.
- Apply REST timeouts and bounded GET retries; writes remain single-attempt.

### Fixed

- Preserve 64-bit IDs, reject invalid integer/numeric fields and trailing
  JSON, clear reused models, and retain null array positions.
- Encode URL components and honor full base URLs including ports.
- Correct optional Brotli, Apple framework, Windows, and installed-package
  linkage; enable macOS/Windows tests and sanitizer builds.
- Enforce formatting failures and verify installed/embedded consumers,
  README compilation, and REST behavior with a local server.
- Replace stale setup, dependency, streaming, and testing documentation.

## [0.1.0] - 2026-05-12

### Changed

- **BREAKING**: C++ standard bumped from C++20 to C++23. Consumers must compile with `-std=c++23` (or `cxx_std_23`).
- **BREAKING**: JSON library migrated from RapidJSON to [Glaze](https://github.com/stephenberry/glaze) v7.6.0 via FetchContent. The `Client::*` public API surface and `Status T::fromJSON(const std::string&)` contracts remained intact; `-DALPACA_MARKETS_USE_SYSTEM_RAPIDJSON` was removed.
- Streaming `{stream, data}` envelope migrated to Glaze.

### Added

- `tests/glaze_test.cpp` shape-parity suite and `tests/parse_benchmark.cpp` throughput guard.

### Removed

- RapidJSON FetchContent dependency and `ALPACA_MARKETS_USE_SYSTEM_RAPIDJSON`.

## [0.0.2] - 2026-05-10

### CI

- Added CI workflows for Linux, macOS, Windows, Markdown lint, and tag-driven GitHub Releases.

### Docs

- Added `CHANGELOG.md`, `CLAUDE.md`, badges, and `.gitignore` hardening.

## [0.0.1] - 2026-01-17

### Added

- Initial pre-release C++ client library for Alpaca Trading API and Market Data API with 40+ REST endpoints, data models, and unit tests.

[Unreleased]: https://github.com/Reddimus/alpaca-markets-cpp/compare/v0.3.1...HEAD
[0.3.1]: https://github.com/Reddimus/alpaca-markets-cpp/compare/v0.3.0...v0.3.1
[0.3.0]: https://github.com/Reddimus/alpaca-markets-cpp/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/Reddimus/alpaca-markets-cpp/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/Reddimus/alpaca-markets-cpp/compare/v0.0.2...v0.1.0
[0.0.2]: https://github.com/Reddimus/alpaca-markets-cpp/compare/v0.0.1...v0.0.2
[0.0.1]: https://github.com/Reddimus/alpaca-markets-cpp/releases/tag/v0.0.1
