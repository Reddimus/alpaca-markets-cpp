#include <alpaca/markets/config.hpp>
#include <alpaca/markets/order.hpp>
#include <alpaca/markets/streaming.hpp>

#include <gtest/gtest.h>

#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace alpaca::markets {
namespace {

class SplitMix64 {
public:
    explicit SplitMix64(std::uint64_t seed) noexcept : state_(seed) {}

    std::uint64_t next() noexcept {
        std::uint64_t z = (state_ += 0x9e3779b97f4a7c15ULL);
        z = (z ^ (z >> 30U)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27U)) * 0x94d049bb133111ebULL;
        return z ^ (z >> 31U);
    }

    std::uint64_t range(std::uint64_t bound) noexcept { return bound == 0 ? 0 : next() % bound; }

private:
    std::uint64_t state_;
};

std::string formatDecimal(std::uint64_t whole, std::uint64_t frac, int decimals) {
    std::ostringstream oss;
    oss << whole;
    if (decimals > 0) {
        oss << '.' << std::setw(decimals) << std::setfill('0') << frac;
    }
    return oss.str();
}

std::string randomTicker(SplitMix64& rng) {
    const std::size_t len = 1U + static_cast<std::size_t>(rng.range(5));
    std::string sym;
    sym.reserve(len);
    for (std::size_t i = 0; i < len; ++i) {
        sym.push_back(static_cast<char>('A' + rng.range(26)));
    }
    if (rng.range(4) == 0) {
        sym += "/USD";
    }
    return sym;
}

TEST(PropertyTest, DecimalFormattingAndOrderSerializationRoundTrip) {
    SplitMix64 rng(0x5A17C0DE20260300ULL);
    for (int i = 0; i < 300; ++i) {
        const std::uint64_t whole = rng.range(50000);
        const int decimals = static_cast<int>(rng.range(6));
        std::uint64_t scale = 1;
        for (int d = 0; d < decimals; ++d) {
            scale *= 10;
        }
        const std::uint64_t frac = decimals == 0 ? 0 : rng.range(scale);
        const std::string amount = formatDecimal(whole, frac, decimals);

        const bool expected_valid = (whole > 0) || (decimals > 0 && frac > 0);
        EXPECT_EQ(isValidPositiveDecimal(amount), expected_valid) << "amount=" << amount;

        OrderRequest req;
        req.symbol = randomTicker(rng);
        req.side = (rng.next() & 1U) != 0 ? OrderSide::Buy : OrderSide::Sell;
        req.type = OrderType::Market;
        req.time_in_force =
            req.symbol.find('/') != std::string::npos ? OrderTimeInForce::GoodUntilCanceled : OrderTimeInForce::Day;
        if ((rng.next() & 1U) != 0) {
            req.notional = amount;
        } else {
            req.qty = amount;
        }
        req.client_order_id = "prop-" + std::to_string(i);

        Expected<std::string> json = serializeOrderRequest(req);
        ASSERT_EQ(json.has_value(), expected_valid) << "amount=" << amount;
        if (json.has_value()) {
            Order round_trip;
            ASSERT_TRUE(round_trip.fromJSON(*json).ok()) << *json;
            EXPECT_EQ(round_trip.symbol, req.symbol);
            EXPECT_EQ(round_trip.client_order_id, req.client_order_id);
            EXPECT_EQ(round_trip.qty, req.qty);
            EXPECT_EQ(round_trip.notional, req.notional);
        }
    }
}

TEST(PropertyTest, RejectsInvalidDecimalsAndDualQtyNotional) {
    const std::vector<std::string> bad_values = {
        "", "0", "0.0", "0.0000", "-1", "+1", "1.2.3", "1e5", " 1.0", "1.0 ", "NaN", "inf", ".", "abc",
    };
    for (const std::string& bad : bad_values) {
        EXPECT_FALSE(isValidPositiveDecimal(bad)) << "bad=" << bad;
    }

    OrderRequest dual;
    dual.symbol = "AAPL";
    dual.qty = "1";
    dual.notional = "1.00";
    EXPECT_FALSE(validateOrderRequest(dual).ok());

    OrderRequest neither;
    neither.symbol = "AAPL";
    EXPECT_FALSE(validateOrderRequest(neither).ok());
}

TEST(PropertyTest, StreamMessageRoundTrips) {
    SplitMix64 rng(0xDEADBEEF00000300ULL);
    const stream::MessageGenerator gen;

    for (int i = 0; i < 200; ++i) {
        const std::string sym = randomTicker(rng);
        const double price = static_cast<double>(1 + rng.range(100000)) / 100.0;
        const double size = static_cast<double>(1 + rng.range(100000)) / 1000.0;
        const std::uint64_t id = rng.next();

        std::ostringstream frame;
        frame << R"([{"T":"t","S":")" << sym << R"(","i":)" << id << R"(,"p":)" << std::fixed << std::setprecision(2)
              << price << R"(,"s":)" << std::setprecision(3) << size
              << R"(,"x":"V","t":"2026-06-01T15:00:00Z","c":["@"],"z":"C"}])";

        Expected<std::vector<stream::DataMessage>> decoded = stream::parseDataMessages(frame.str());
        ASSERT_TRUE(decoded.has_value()) << decoded.error().getMessage();
        ASSERT_EQ(decoded->size(), 1U);
        EXPECT_EQ((*decoded)[0].type, stream::DataMessageType::Trade);
        EXPECT_EQ((*decoded)[0].symbol, sym);
        ASSERT_TRUE((*decoded)[0].trade.has_value());
        EXPECT_EQ((*decoded)[0].trade->id, id);
        EXPECT_NEAR((*decoded)[0].trade->price, price, 1e-6);
        EXPECT_NEAR((*decoded)[0].trade->size, size, 1e-6);

        const std::string auth_json = gen.authentication("k-" + std::to_string(i), "s-" + std::to_string(id));
        EXPECT_NE(auth_json.find("authenticate"), std::string::npos);

        const std::string reply_frame =
            R"({"stream":"trade_updates","data":{"event":"fill","symbol":")" + sym + R"("}})";
        auto [status, reply] = stream::parseReply(reply_frame);
        ASSERT_TRUE(status.ok());
        EXPECT_EQ(reply.reply_type, stream::ReplyType::Update);
        EXPECT_EQ(reply.stream_type, stream::StreamType::TradeUpdates);
        EXPECT_NE(reply.data.find(sym), std::string::npos);
    }
}

TEST(PropertyTest, RetryBackoffIsMonotonicAndBounded) {
    SplitMix64 rng(0x123456789ABCDEF0ULL);
    for (int i = 0; i < 200; ++i) {
        RetryConfig cfg;
        cfg.initial_delay = std::chrono::milliseconds{static_cast<std::int64_t>(rng.range(5000))};
        cfg.max_delay = std::chrono::milliseconds{static_cast<std::int64_t>(rng.range(100000))};
        cfg.backoff_multiplier = 1.0 + static_cast<double>(rng.range(40)) / 10.0;

        std::chrono::milliseconds prev{0};
        for (int attempt = 0; attempt < 10; ++attempt) {
            const std::chrono::milliseconds delay = cfg.getDelay(attempt);
            EXPECT_GE(delay.count(), 0);
            EXPECT_LE(delay.count(), 86400000);
            if (attempt > 0) {
                EXPECT_GE(delay.count(), prev.count());
            }
            prev = delay;
        }
    }
}

}  // namespace
}  // namespace alpaca::markets
