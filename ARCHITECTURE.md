# Architecture

This document describes the module layout, dependency boundaries, performance design, and concurrency invariants of **alpaca-markets-cpp** `v0.3.1`.

## Module boundaries

Three CMake `OBJECT` libraries compile into a single static archive (`alpaca::markets`), keeping private third-party headers (`glaze`, `cpp-httplib`) out of installed headers:

```mermaid
flowchart TD
    APP["Consumer App / alpaca-cli"] --> PUB["Public C++23 Headers (include/alpaca/markets/)"]
    PUB --> MOD["alpaca_markets_models"]
    PUB --> REST["alpaca_markets_rest"]
    PUB --> WS["alpaca_markets_stream"]
    MOD --> GLZ["Glaze v9.1.0 (Private)"]
    REST --> HTTP["cpp-httplib v0.70.0 (Private)"]
    REST --> MOD
    REST --> OSSL["OpenSSL 3 + zlib + optional Brotli"]
    WS --> LWS["libwebsockets + OpenSSL 3"]
    WS --> MOD
```

- **`include/alpaca/markets/`**: Public headers (`markets.hpp` umbrella, `version.hpp`, `models/`, `rest/`, `stream/`, plus top-level compatibility forwarding headers). Zero private JSON/HTTP/WebSocket headers appear here.
- **`src/detail/`**: Private JSON parsing utilities (`json.hpp`, `model_parse.hpp`) shared across models, REST, and streaming without exposing Glaze publicly.
- **`src/models/`**: Per-domain parsers implementing `json_detail::parseObject(...)` and public `fromJSON(const std::string&)`.
- **`src/rest/`**: `Environment` configuration (`config.cpp`) and `Client` transport pool (`client.cpp`).
- **`src/stream/`**: URL parser, frame serializers/decoders, `stream::Client`, and `stream::Handler` (`streaming.cpp`, `lws_tls_backend.hpp`).

## Single-pass JSON decoding

Prior to `0.3.0`, container endpoints (`Bars`, `Snapshots`, `Client::getOrders`, etc.) parsed JSON into a generic AST, serialized each element back to a temporary JSON string, and re-parsed every item. In `0.3.0`:

1. Every model exposes an internal `json_detail::parseObject(const glz::generic_u64::object_t&, Model&)` entry point, eliminating all re-serialization across `src/models/` and `src/rest/client.cpp`.
2. Dense Market Data hot paths (`Bar`, `Bars`) decode directly into compiled Glaze structs (`FastBar` / `FastBars`) with zero AST heap nodes, falling back to single-pass `parseObject` only when encountering non-standard field types so legacy edge-case semantics stay intact.
3. Recursive `Order::leg_orders` parsing enforces a strict nesting depth cap (`kMaxOrderLegDepth = 4`) to prevent stack exhaustion on adversarial payloads.

Measured steady-state improvement on a 200-bar (`~21.6 KiB`) multi-symbol payload (`benchmarks/benchmarks.cpp`):

- **Single-pass `Bars::fromJSON`:** `~19.8 us/op`, **22 allocs/op**, **89.8 KiB/op** (`~1.02 GiB/s`)
- **Legacy double-serialization path:** `~133.5 us/op`, **636 allocs/op**, **296.1 KiB/op** (`~154.7 MiB/s`)

## Persistent REST keep-alive pool & WebSocket sequence

```mermaid
sequenceDiagram
    participant Caller as Caller Thread
    participant Pool as Client::TransportPool
    participant API as Alpaca REST (HTTPS)
    participant WS as stream::Client (LWS Thread)
    participant Feed as Alpaca Stream (WSS)

    Caller->>Pool: client.v2().getAccount()
    Pool->>Pool: Pop idle ConfiguredClient (mutex)
    Pool->>API: HTTPS GET /v2/account (Keep-Alive)
    API-->>Pool: 200 OK JSON
    Pool->>Pool: Return healthy socket to HostPool
    Pool-->>Caller: Expected<Account>

    Caller->>WS: start()
    WS->>Feed: TLS WSS handshake (OpenSSL verify)
    Feed-->>WS: connected
    WS->>Feed: auth / authenticate
    Feed-->>WS: authenticated / authorization
    WS->>Feed: subscribe / listen
    Feed-->>WS: Trade / Quote / Bar / trade_updates
    WS-->>Caller: Callback invoked unlocked
```

### Thread-safety invariants

- **`Client`**: Holds a `std::shared_ptr<TransportPool>` with independent `HostPool` mutexes for Trading, Data, and Broker/Sandbox hosts. Each request acquires a `ScopedLease` under lock, executes HTTP I/O lock-free, discards broken connections on transport errors, and returns healthy keep-alive clients (up to 8 idle per host). `Client` is safe to share across threads and copy cheaply.
- **`stream::Client`**: All libwebsockets calls (`lws_service`, `lws_callback_on_writable`, `lws_write`, `lws_context_destroy`) execute exclusively on the dedicated service thread. External threads enqueue outbound frames under `mutex` and wake the loop via mutex-guarded `lws_cancel_service`. User callbacks run unlocked, so calling `sendText()`, `subscribe()`, or `stop()` inside a callback never deadlocks.
- **Stream shutdown**. A stream callback may request shutdown of its own client or another client. In either case, `stop()` returns without joining. Keep callback captures alive until the worker finishes. Call `stop()` or `wait()` from outside stream callbacks to wait for completion. Coordinate moves and destruction with other uses of the wrapper.
- **OpenSSL lifetime & trust isolation**: One idle static LWS keeper context prevents libwebsockets 4.4+ from calling `OPENSSL_cleanup()` while REST clients remain active. `trustDefaultVerifyPathsOnly()` strips libwebsockets' relative `../share` CA directory so working-directory files cannot inject CAs.

## Verification layers

- **Unit & regression tests (`tests/*_test.cpp`)**: Full-width 64-bit IDs, fractional quantities, trailing garbage, model reuse, `OrderRequest` validation, and `Expected<T>` conversions.
- **Loopback HTTP & WebSocket tests**: Local ephemeral servers verify HTTP/1.1 keep-alive connection reuse (6 requests on 1 TCP socket), bounded retries, single-attempt writes, timeouts, Trading Updates + Market Data v2 WS handshakes, and `max_frame_bytes` enforcement.
- **Property tests & fuzzing**: Deterministic SplitMix64 property tests (`tests/property_test.cpp`), three LLVM `libFuzzer` targets (`tests/fuzz/`), and CTest seed corpus replay under ASan+UBSan and TSan.
