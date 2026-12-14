# Security

Security fixes target the latest release. Upgrade the FetchContent tag, vcpkg overlay port, Homebrew formula, or installed `alpaca_markets` package; pre-fork tags and older releases are unsupported.

Report SDK vulnerabilities through GitHub's [private vulnerability reporting](https://github.com/Reddimus/alpaca-markets-cpp/security/advisories/new). Include the affected commit or version, a minimal reproduction, and impact. Do not post credentials or open a public issue containing exploit details.

REST authentication sends account key and secret headers, and WebSocket clients authenticate over TLS (`wss://`). Always use HTTPS/WSS and paper credentials while developing. Report service vulnerabilities to Alpaca and dependency vulnerabilities to their maintainers (OpenSSL, libwebsockets, cpp-httplib, Glaze, GoogleTest, or Google Benchmark). Ordinary SDK bugs belong in GitHub issues.
