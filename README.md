# Alpaca Markets C++ SDK

[![CI](https://github.com/Reddimus/alpaca-markets-cpp/actions/workflows/ci.yml/badge.svg)](https://github.com/Reddimus/alpaca-markets-cpp/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/Reddimus/alpaca-markets-cpp)](https://github.com/Reddimus/alpaca-markets-cpp/releases)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue.svg)](https://en.cppreference.com/w/cpp/23)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Sponsor](https://img.shields.io/badge/Sponsor-GitHub%20Sponsors-ea4aaa?logo=githubsponsors&logoColor=white)](https://github.com/sponsors/Reddimus)

A lean, third-party C++23 SDK and read-only CLI for Alpaca Trading v2, Market Data v2, Crypto v1beta3, and TLS-verified WebSocket streaming. Originally forked from archived `marpaia/alpaca-trade-api-cpp` and modernized for C++23.

## What this SDK does

- **Plain-language summary:** Connect C++ applications to Alpaca's stock, options, and crypto brokerage APIs with persistent HTTP/1.1 keep-alive connections, single-pass JSON decoding, and real-time TLS WebSocket streams.
- **Modern C++23 + full compatibility:** Call `client.v2()` for `std::expected<T, Status>` (`Expected<T>`) results, or keep existing `std::pair<Status, T>` calls unchanged.
- **Safe by default:** Unset trading URLs default to Paper Trading (`https://paper-api.alpaca.markets`). TLS certificate verification is enforced on both REST and WebSockets, redirects are disabled, and incoming payload/frame sizes are bounded.

> **Paper vs. Live safety notice:** Always develop and test against Paper Trading (`https://paper-api.alpaca.markets`). Switch to Live Trading (`https://api.alpaca.markets`) only when you explicitly intend to route real capital. The opt-in `alpaca-cli` binary is strictly read-only and never submits or modifies orders.

## Visual tour

![Alpaca CLI offline sample demo](docs/assets/demo.gif)

![Architecture overview](docs/assets/architecture.svg)

![REST keep-alive and WebSocket streaming flows](docs/assets/keepalive-ws-flow.svg)

## Try the read-only CLI in one command

Evaluators can inspect the SDK without credentials or network access using `--sample`:

```sh
make cli && ./build/apps/alpaca-cli --sample
```

With paper credentials exported (`ALPACA_MARKETS_KEY_ID` and `ALPACA_MARKETS_SECRET_KEY`), run read-only live checks:

```sh
./build/apps/alpaca-cli --status
./build/apps/alpaca-cli --quote AAPL
```

## Quick start in C++23

### C++23 `Expected<T>` API (`client.v2()`)

```cpp
#include <alpaca/markets/markets.hpp>

#include <iostream>

int main() {
    alpaca::markets::Environment environment;
    if (alpaca::markets::Status status = environment.parse(); !status.ok()) {
        std::cerr << status.getMessage() << '\n';
        return 1;
    }

    const alpaca::markets::Client client(environment);
    alpaca::markets::Expected<alpaca::markets::Account> account = client.v2().getAccount();
    if (!account) {
        std::cerr << account.error().getMessage() << '\n';
        return 1;
    }

    std::cout << account->id << " equity=$" << account->equity << '\n';
    return 0;
}
```

### Legacy `std::pair<Status, T>` API and `$1.00` notional orders

```cpp
#include <alpaca/markets/markets.hpp>

#include <iostream>

int main() {
    alpaca::markets::Environment environment;
    environment.setCredentials("paper-key", "paper-secret");

    const alpaca::markets::OrderRequest request =
        alpaca::markets::OrderRequest::notionalOrder("AAPL", "1.00", alpaca::markets::OrderSide::Buy);
    alpaca::markets::Expected<std::string> body = alpaca::markets::serializeOrderRequest(request);
    if (!body) {
        std::cerr << body.error().getMessage() << '\n';
        return 1;
    }

    std::cout << *body << '\n';
    return 0;
}
```

### Real-time TLS WebSocket streaming

```cpp
#include <alpaca/markets/markets.hpp>

#include <iostream>

int main() {
    alpaca::markets::Environment environment;
    environment.setCredentials("paper-key", "paper-secret");

    alpaca::markets::stream::StreamConfig config;
    config.mode = alpaca::markets::stream::StreamMode::MarketData;
    config.url = alpaca::markets::kMarketDataStreamURLIEX;
    config.data_subscription.trades = {"AAPL"};
    config.data_subscription.quotes = {"AAPL"};

    alpaca::markets::stream::Client stream_client(environment, config);
    stream_client.onDataMessage([](const alpaca::markets::stream::DataMessage& msg) {
        if (msg.type == alpaca::markets::stream::DataMessageType::Trade && msg.trade.has_value()) {
            std::cout << msg.symbol << " $" << msg.trade->price << '\n';
        }
    });
    return 0;
}
```

## Installation and CMake integration

### Requirements

- CMake 3.31+, C++23 compiler (GCC 13+, Clang 18+ with libc++ or Clang 19+ with libstdc++, AppleClang 16+, or MSVC 19.44+)
- OpenSSL 3+, zlib, `libwebsockets`, and optionally Brotli (Python 3 for loopback transport tests)
- Private build-time dependencies fetched with pinned SHA-256 hashes: Glaze `v9.1.0`, cpp-httplib `v0.70.0`, GoogleTest `v1.18.0`, and opt-in Google Benchmark `v1.10.0` (none are installed or exposed in public headers)

### CMake FetchContent

```cmake
include(FetchContent)
FetchContent_Declare(
    alpaca_cpp
    GIT_REPOSITORY https://github.com/Reddimus/alpaca-markets-cpp.git
    GIT_TAG v0.3.1
)
FetchContent_MakeAvailable(alpaca_cpp)
target_link_libraries(your_target PRIVATE alpaca::markets)
```

Tests, examples, CLI, benchmarks, and fuzzers default to `OFF` when embedded.

### Installed package (`find_package`), vcpkg, and Homebrew

- **Installed CMake package:** `cmake --install build --prefix /your/prefix`, then `find_package(alpaca_markets 0.3.1 CONFIG REQUIRED)` and link `alpaca::markets`.
- **vcpkg overlay port:** `ports/alpaca-markets-cpp/` and `versions/` provide static-library vcpkg registry scaffolding alongside root `vcpkg.json`.
- **Homebrew formula:** `Formula/alpaca-markets-cpp.rb` installs both the SDK and `alpaca-cli`.

## Build, test, and verification commands

[Build and test from source on Windows 11 or Ubuntu under WSL 2](CONTRIBUTING.md#windows-11-and-ubuntu-on-wsl).

```sh
# Ubuntu 24.04 (install CMake 3.31+ from Kitware's APT repo or official binaries; Ubuntu's default apt cmake is 3.28)
sudo apt install build-essential ninja-build pkg-config libssl-dev zlib1g-dev libbrotli-dev libwebsockets-dev clang-format-18
# macOS
brew install cmake ninja pkg-config zlib brotli libwebsockets
export CMAKE_PREFIX_PATH="$(brew --prefix "$(brew deps --direct libwebsockets | grep -E '^openssl@[0-9]+$')")"

make build        # Release build (library, tests, examples)
make cli          # Build opt-in read-only alpaca-cli binary
make test         # Run GTest, loopback WS, loopback HTTP keep-alive, property, and corpus tests
make lint         # clang-format check + tools/cpp_auto_audit.py
make sanitize     # Debug ASan + UBSan with strict halt_on_error
make tsan         # Debug ThreadSanitizer
make bench        # Google Benchmark dry-run (single-pass vs legacy double-serialization)
make docs         # Doxygen 1.18 API reference (zero warnings)
make consumers    # Installed + FetchContent consumer checks + README C++ compilation
```

## Credentials and runtime policies

```sh
export ALPACA_MARKETS_KEY_ID="your-paper-key"
export ALPACA_MARKETS_SECRET_KEY="your-paper-secret"
# Optional; defaults to Paper Trading
export ALPACA_MARKETS_TRADING_URL="https://paper-api.alpaca.markets"
export ALPACA_MARKETS_DATA_URL="https://data.alpaca.markets"
export ALPACA_MARKETS_BROKER_URL="https://broker-api.sandbox.alpaca.markets"
```

Legacy `APCA_API_KEY_ID`, `APCA_API_SECRET_KEY`, `APCA_API_BASE_URL`, and `APCA_API_DATA_URL` remain supported (`ALPACA_MARKETS_*` takes precedence).

- **Connection pooling & secret hygiene:** `Client` maintains thread-safe idle keep-alive pools per host (Trading, Data, Broker/Sandbox) with lock-free network I/O, TLS verification enabled, redirects disabled, a 64 MiB response cap, and `OPENSSL_cleanse` zeroization of stored API secret material on `Environment` and transport teardown/replacement.
- **Timeouts and retries.** Defaults are 10 s to connect and 30 s each for reads and writes, capped at one day. `GET` requests can retry HTTP 429 and 5xx responses with backoff and jitter. One stale keep-alive reconnect counts against the same `0..100` retry budget. The SDK does not retry writes.
- **Data fidelity:** 64-bit integer IDs preserve full precision; trade/quote sizes and bar volumes use `double` for fractional equities and crypto; invalid numeric fields and trailing JSON are rejected; reused models reset cleanly.
- **WebSocket safety:** `stream::Client` and `stream::Handler` run libwebsockets on a dedicated service thread, enforce `max_frame_bytes` (default 4 MiB), restrict OpenSSL trust to default system/OpenSSL verify paths, fail closed on unauthenticated streams, and support safe `stop()` from callbacks.

## API coverage summary

| Domain | Endpoints / Capabilities |
| :--- | :--- |
| **Trading v2** | Account, configurations, activities, orders (`OrderRequest` whole/fractional/`$1.00` notional/crypto/bracket/OTO/OCO/options `position_intent`, replace, cancel), positions (full/partial close, option exercise), assets, clock, calendar, watchlists, portfolio history, announcements, option contracts |
| **Market Data v2** | Stock bars, latest/historical single & multi-symbol trades/quotes/bars, snapshots, auctions, news (`v1beta1`), corporate actions (`v1beta1`) |
| **Crypto v1beta3** | Latest & historical trades, quotes, bars, snapshots, and L2 orderbooks (`US` & `Global` feeds) |
| **WebSockets** | JSON streaming for Trading Updates (`authenticate` + `listen` for `trade_updates`/`account_updates`) and Market Data v2 / Crypto v1beta3 (`auth` + `subscribe`/`unsubscribe` for `trades`/`quotes`/`bars`). Option stream URL constants (`kOptionDataStreamURLIndicative`, `kOptionDataStreamURLOPRA`) are exported, though binary MessagePack decoding required by live option streams is not yet implemented. |

### Scope and non-goals

- **Execution model:** Synchronous `Expected<T>` (`client.v2()`) and `std::pair<Status, T>` REST calls paired with dedicated-thread callback WebSockets (`stream::Client`); C++20/23 coroutine event loops are outside scope.
- **Safety defaults:** Unset trading endpoints default to paper trading (`kTradingBaseURLPaper`), and `alpaca-cli` is strictly read-only.
- **Broker/Sandbox scope:** `Environment::getBrokerBaseURL()` / `kBrokerBaseURLSandbox` provide sandbox host routing alongside Trading v2, Market Data v2, and Crypto v1beta3; Broker account-provisioning and omnibus sub-account onboarding APIs are outside scope.

See [ARCHITECTURE.md](ARCHITECTURE.md), [CONTRIBUTING.md](CONTRIBUTING.md), [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md), [CHANGELOG.md](CHANGELOG.md), [RELEASING.md](RELEASING.md), and [SECURITY.md](SECURITY.md) for deeper guides.
