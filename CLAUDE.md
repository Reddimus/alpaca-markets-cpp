# Development guide

Read README.md for build, usage, supported scope, and runtime policies.
Use `make build test lint consumers` before submitting changes. CI builds
and tests Linux, macOS, and Windows; Markdown lint runs separately.

C++23, namespace alpaca::markets, four-space indentation, 120 columns.
Use explicit local types except structured bindings, lambdas, and
iterators. Keep public compatibility forwarding headers. Glaze is private;
model parsing helpers live in src/detail/json.hpp. REST uses cpp-httplib;
streaming has message helpers but no WebSocket transport. OBJECT modules
are combined into alpaca::markets: propagate their link dependencies to
the final library. Test fractional quantities and full-width integer IDs.

This repository is a fork of archived marpaia/alpaca-trade-api-cpp;
pre-fork tags are historical. Keep comments and documentation concise.
Do not include credentials in fixtures, logs, or committed configuration.

## Pre-release council

Right before creating a new release (or when running the `council` skill),
evaluate the frozen candidate against every applicable category in
[RELEASING.md](RELEASING.md) (plus newly identified categories) and benchmark it
against real-world peer SDKs using frozen, reproducible evidence.

- **Panel and effort:** Use two independent read-only judges—the current model
  and a model from another family (falling back to the same family one tier down
  if unavailable). Run at `medium` effort until top 2 in every applicable
  category is reached, then re-verify with both judges at `xhigh`.
- **Attribution and privacy:** Keep council briefs, evidence bundles, and
  verdicts private (outside Git). Do not add council score tables, model names,
  or tool attribution to commit messages, pull requests, or repository files
  (this overrides the `council` skill's default PR score table).
