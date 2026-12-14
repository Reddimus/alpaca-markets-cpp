# Development guide

Read [README.md](README.md) and [ARCHITECTURE.md](ARCHITECTURE.md) for build,
usage, module layout, and runtime policies. Run
`make build test lint docs bench consumers` before submitting changes. CI builds
and tests Linux (x86_64 and arm64), macOS, Windows, sanitizers (ASan+UBSan and
TSan), clang-tidy, libFuzzer corpus replay, docs, and Markdown lint.

C++23, namespace `alpaca::markets`, four-space indentation, 120 columns.
Use explicit local types enforced by `tools/cpp_auto_audit.py` (structured
bindings, lambdas, iterators, and documented `// auto-ok` idioms are allowed).
Keep public compatibility forwarding headers and `std::pair<Status, T>` methods
alongside `client.v2()` (`Expected<T>`). Glaze and cpp-httplib are private;
model parsing helpers live in `src/detail/json.hpp` and `src/detail/model_parse.hpp`.
REST uses pooled keep-alive `cpp-httplib` transports; WebSocket streaming uses
`libwebsockets` with OpenSSL TLS verification. `OBJECT` modules are combined
into `alpaca::markets`: propagate their link dependencies to the final library.

This repository is a fork of archived `marpaia/alpaca-trade-api-cpp`; pre-fork
tags are historical. Keep comments and documentation concise. Do not include
credentials in fixtures, logs, or committed configuration.
