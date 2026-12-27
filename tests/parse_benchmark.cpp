// Copyright (c) 2026 PredictionMarketsAI
// SPDX-License-Identifier: MIT
//
// Bars::fromJSON decodes this two-symbol payload directly into Glaze's
// reflected FastBars and FastBar structures. The generic parser handles
// nonstandard field types without re-serializing individual bars.
//
// Release runs measure 1,000 parses in isolation. Debug and sanitizer runs
// use --no-timing to verify the same 200-bar checksum with fewer iterations.

#include <alpaca/markets/bars.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <string_view>

namespace {

// One hundred 1-minute bars per symbol from /v2/stocks/bars.
std::string make_payload() {
    std::string json;
    json.reserve(32 * 1024);
    json += R"({"bars":{"AAPL":[)";

    constexpr int kBarsPerSymbol = 100;
    for (int i = 0; i < kBarsPerSymbol; ++i) {
        char buf[256];
        std::snprintf(buf, sizeof(buf),
                      "{\"t\":\"2026-01-01T%02d:%02d:00Z\","
                      "\"o\":%.2f,\"h\":%.2f,\"l\":%.2f,\"c\":%.2f,"
                      "\"v\":%d,\"n\":%d,\"vw\":%.2f}",
                      9 + (i / 60), i % 60, 150.0 + 0.5 * std::sin(i * 0.13), 151.5 + 0.5 * std::sin(i * 0.13),
                      149.5 + 0.5 * std::sin(i * 0.13), 150.5 + 0.5 * std::sin(i * 0.13), 1000000 + i * 100, 5000 + i,
                      150.5 + 0.5 * std::sin(i * 0.13));
        if (i != 0) {
            json += ',';
        }
        json += buf;
    }
    json += R"(],"GOOG":[)";
    for (int i = 0; i < kBarsPerSymbol; ++i) {
        char buf[256];
        std::snprintf(buf, sizeof(buf),
                      "{\"t\":\"2026-01-01T%02d:%02d:00Z\","
                      "\"o\":%.2f,\"h\":%.2f,\"l\":%.2f,\"c\":%.2f,"
                      "\"v\":%d,\"n\":%d,\"vw\":%.2f}",
                      9 + (i / 60), i % 60, 2800.0 + 5.0 * std::cos(i * 0.11), 2810.0 + 5.0 * std::cos(i * 0.11),
                      2790.0 + 5.0 * std::cos(i * 0.11), 2800.5 + 5.0 * std::cos(i * 0.11), 500000 + i * 50, 2000 + i,
                      2800.5 + 5.0 * std::cos(i * 0.11));
        if (i != 0) {
            json += ',';
        }
        json += buf;
    }
    json += R"(]},"next_page_token":"abc123"})";
    return json;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string payload = make_payload();
    const bool timed = !(argc == 2 && std::string_view(argv[1]) == "--no-timing");
    const int iterations = timed ? 1000 : 10;
    const int warmup_iterations = timed ? 50 : 0;

    // Warmup -- let the allocator and CPU settle.
    for (int i = 0; i < warmup_iterations; ++i) {
        alpaca::markets::Bars warm;
        (void)warm.fromJSON(payload);
    }

    std::chrono::nanoseconds total{0};
    std::size_t checksum = 0;
    for (int i = 0; i < iterations; ++i) {
        alpaca::markets::Bars bars;
        std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
        alpaca::markets::Status s = bars.fromJSON(payload);
        std::chrono::steady_clock::time_point t1 = std::chrono::steady_clock::now();
        if (!s.ok()) {
            std::fprintf(stderr, "glaze parse failed: %s\n", s.getMessage().c_str());
            return 1;
        }
        total += (t1 - t0);
        // Touch the parsed data so the optimizer can't elide it.
        if (auto it = bars.bars.find("AAPL"); it != bars.bars.end()) {
            checksum += it->second.size();
        }
        if (auto it = bars.bars.find("GOOG"); it != bars.bars.end()) {
            checksum += it->second.size();
        }
    }

    const std::size_t expected = 200U * static_cast<std::size_t>(iterations);
    if (checksum != expected) {
        std::fprintf(stderr, "checksum mismatch: got=%zu (expected %zu)\n", checksum, expected);
        return 1;
    }

    const double total_ms = total.count() / 1e6;
    const double us_per_op = (total.count() / 1e3) / iterations;

    std::printf("parse_benchmark: payload=%zuB iters=%d\n", payload.size(), iterations);
    std::printf("  glaze: %8.3f ms total  (%8.3f us/op)\n", total_ms, us_per_op);

    constexpr double kMaxUsPerOp = 1500.0;
    if (timed && us_per_op > kMaxUsPerOp) {
        std::fprintf(stderr, "REGRESSION: %.3f us/op exceeds cap of %.0f us/op\n", us_per_op, kMaxUsPerOp);
        return 1;
    }
    return 0;
}
