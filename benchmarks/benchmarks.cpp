#include <alpaca/markets/markets.hpp>

#include <benchmark/benchmark.h>
#include <glaze/glaze.hpp>
#include <glaze/json/generic.hpp>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <string_view>
#include <vector>

#include "detail/json.hpp"

namespace {

std::atomic<bool> g_count_allocs{false};
std::atomic<std::size_t> g_alloc_count{0};
std::atomic<std::size_t> g_alloc_bytes{0};

}  // namespace

void* operator new(std::size_t size) {
    if (g_count_allocs.load(std::memory_order_relaxed)) {
        g_alloc_count.fetch_add(1, std::memory_order_relaxed);
        g_alloc_bytes.fetch_add(size, std::memory_order_relaxed);
    }
    void* ptr = std::malloc(size == 0 ? 1 : size);
    if (ptr == nullptr) {
        throw std::bad_alloc();
    }
    return ptr;
}

void operator delete(void* ptr) noexcept {
    std::free(ptr);
}

void operator delete(void* ptr, std::size_t /*size*/) noexcept {
    std::free(ptr);
}

namespace {

void appendSymbolBars(std::string& json, std::string_view symbol, int count, double base_price, double amp, double freq,
                      int base_vol, int vol_step, int base_trades) {
    json += '"';
    json += symbol;
    json += R"(":[)";
    for (int i = 0; i < count; ++i) {
        char buf[256];
        const double offset = amp * std::sin(static_cast<double>(i) * freq);
        std::snprintf(buf, sizeof(buf),
                      R"({"t":"2026-01-01T%02d:%02d:00Z","o":%.2f,"h":%.2f,"l":%.2f,"c":%.2f,"v":%d,"n":%d,"vw":%.2f})",
                      9 + (i / 60), i % 60, base_price + offset, base_price + 1.5 + offset, base_price - 0.5 + offset,
                      base_price + 0.5 + offset, base_vol + (i * vol_step), base_trades + i, base_price + 0.5 + offset);
        if (i != 0) {
            json.push_back(',');
        }
        json += buf;
    }
    json.push_back(']');
}

std::string makeBarsPayload(int bars_per_symbol) {
    std::string json;
    json.reserve(static_cast<std::size_t>(bars_per_symbol) * 240U);
    json += R"({"bars":{)";
    appendSymbolBars(json, "AAPL", bars_per_symbol, 150.0, 0.5, 0.13, 1000000, 100, 5000);
    json.push_back(',');
    appendSymbolBars(json, "GOOG", bars_per_symbol, 2800.0, 5.0, 0.11, 500000, 50, 2000);
    json += R"(},"next_page_token":"abc123"})";
    return json;
}

// Reproduces the v0.2.0 double-serialization path (generic AST + write_json + Bar::fromJSON).
alpaca::markets::Status legacyDoubleSerializeBars(const std::string& json, alpaca::markets::Bars& out) {
    glz::generic_u64 root{};
    if (glz::error_ctx ec = glz::read<alpaca::markets::json_detail::kReadOptions>(root, json); ec) {
        return alpaca::markets::Status(1, "parse error");
    }
    if (!root.is_object()) {
        return alpaca::markets::Status(1, "not object");
    }
    const glz::generic_u64::object_t& obj = root.get_object();
    const glz::generic_u64::object_t::const_iterator it = obj.find("bars");
    if (it != obj.end() && it->second.is_object()) {
        for (const auto& [sym, val] : it->second.get_object()) {
            std::vector<alpaca::markets::Bar> list;
            if (val.is_array()) {
                for (const glz::generic_u64& elem : val.get_array()) {
                    std::string tmp;
                    (void)glz::write_json(elem, tmp);
                    alpaca::markets::Bar bar;
                    if (alpaca::markets::Status s = bar.fromJSON(tmp); !s.ok()) {
                        return s;
                    }
                    list.push_back(std::move(bar));
                }
            }
            out.bars[sym] = std::move(list);
        }
    }
    return alpaca::markets::Status();
}

template <class Fn>
void runCountedBarsBench(benchmark::State& state, Fn&& fn) {
    const std::string payload = makeBarsPayload(100);
    std::size_t total_allocs = 0;
    std::size_t total_bytes = 0;
    std::size_t iters = 0;

    for (auto _ : state) {  // auto-ok: Google Benchmark loop idiom
        g_alloc_count.store(0, std::memory_order_relaxed);
        g_alloc_bytes.store(0, std::memory_order_relaxed);
        g_count_allocs.store(true, std::memory_order_relaxed);
        alpaca::markets::Bars bars;
        const alpaca::markets::Status s = fn(payload, bars);
        g_count_allocs.store(false, std::memory_order_relaxed);
        if (!s.ok()) {
            state.SkipWithError(s.getMessage());
            break;
        }
        total_allocs += g_alloc_count.load(std::memory_order_relaxed);
        total_bytes += g_alloc_bytes.load(std::memory_order_relaxed);
        ++iters;
        benchmark::DoNotOptimize(bars.bars.size());
    }
    state.SetBytesProcessed(static_cast<std::int64_t>(state.iterations()) * static_cast<std::int64_t>(payload.size()));
    if (iters > 0) {
        state.counters["allocs/op"] = static_cast<double>(total_allocs) / static_cast<double>(iters);
        state.counters["bytes/op"] = static_cast<double>(total_bytes) / static_cast<double>(iters);
    }
}

void BM_BarsSinglePass(benchmark::State& state) {
    runCountedBarsBench(state,
                        [](const std::string& payload, alpaca::markets::Bars& out) { return out.fromJSON(payload); });
}
BENCHMARK(BM_BarsSinglePass);

void BM_BarsLegacyDoubleSerialize(benchmark::State& state) {
    runCountedBarsBench(state, legacyDoubleSerializeBars);
}
BENCHMARK(BM_BarsLegacyDoubleSerialize);

void BM_SnapshotDecode(benchmark::State& state) {
    const std::string payload = R"({
        "latestTrade":{"p":151.75,"s":100,"x":"Q","i":1,"t":"2026-01-01T09:30:00Z","c":["@"],"z":"C"},
        "latestQuote":{"ap":152.5,"as":100,"bp":152.4,"bs":50,"t":"2026-01-01T09:30:00Z"},
        "minuteBar":{"t":"2026-01-01T09:30:00Z","o":150.0,"h":152.0,"l":149.5,"c":151.75,"v":100000,"n":1000,"vw":151.0},
        "dailyBar":{"t":"2026-01-01T00:00:00Z","o":145.0,"h":152.0,"l":144.0,"c":151.75,"v":10000000,"n":50000,"vw":148.0},
        "prevDailyBar":{"t":"2025-12-31T00:00:00Z","o":140.0,"h":146.0,"l":139.0,"c":145.0,"v":9000000,"n":45000,"vw":142.0}
    })";
    for (auto _ : state) {  // auto-ok: Google Benchmark loop idiom
        alpaca::markets::Snapshot snap;
        const alpaca::markets::Status s = snap.fromJSON(payload);
        if (!s.ok()) {
            state.SkipWithError(s.getMessage());
            break;
        }
        benchmark::DoNotOptimize(snap.latest_trade.price);
    }
    state.SetBytesProcessed(static_cast<std::int64_t>(state.iterations()) * static_cast<std::int64_t>(payload.size()));
}
BENCHMARK(BM_SnapshotDecode);

void BM_StreamDataMessagesDecode(benchmark::State& state) {
    const std::string payload =
        R"([{"T":"t","S":"AAPL","i":9001,"x":"V","p":201.5,"s":0.25,"t":"2026-01-01T14:30:00Z","c":["@"],"z":"C"},)"
        R"({"T":"q","S":"AAPL","bp":201.4,"bs":10,"ap":201.6,"as":20,"t":"2026-01-01T14:30:01Z"},)"
        R"({"T":"b","S":"AAPL","o":200.0,"h":202.0,"l":199.5,"c":201.5,"v":1234.5,"n":42,"vw":201.1,"t":"2026-01-01T14:30:00Z"}])";
    for (auto _ : state) {  // auto-ok: Google Benchmark loop idiom
        alpaca::markets::Expected<std::vector<alpaca::markets::stream::DataMessage>> msgs =
            alpaca::markets::stream::parseDataMessages(payload);
        if (!msgs.has_value()) {
            state.SkipWithError(msgs.error().getMessage());
            break;
        }
        benchmark::DoNotOptimize(msgs->size());
    }
    state.SetBytesProcessed(static_cast<std::int64_t>(state.iterations()) * static_cast<std::int64_t>(payload.size()));
}
BENCHMARK(BM_StreamDataMessagesDecode);

void BM_OrderRequestSerialize(benchmark::State& state) {
    const alpaca::markets::OrderRequest req = alpaca::markets::OrderRequest::notionalOrder(
        "AAPL", "1.00", alpaca::markets::OrderSide::Buy, alpaca::markets::OrderTimeInForce::Day, "bench-order-001");
    for (auto _ : state) {  // auto-ok: Google Benchmark loop idiom
        alpaca::markets::Expected<std::string> body = alpaca::markets::serializeOrderRequest(req);
        if (!body.has_value()) {
            state.SkipWithError(body.error().getMessage());
            break;
        }
        benchmark::DoNotOptimize(body->size());
    }
}
BENCHMARK(BM_OrderRequestSerialize);

}  // namespace
