#pragma once

#include <alpaca/markets/markets.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace alpaca::markets::fuzz {

inline void runRestJson(const std::uint8_t* data, std::size_t size) {
    if (size == 0) {
        return;
    }
    const std::uint8_t selector = data[0] % 16U;
    const std::string payload(reinterpret_cast<const char*>(data + 1), size - 1);

    switch (selector) {
        case 0: {
            Account model;
            (void)model.fromJSON(payload);
            break;
        }
        case 1: {
            Order model;
            (void)model.fromJSON(payload);
            break;
        }
        case 2: {
            Position model;
            (void)model.fromJSON(payload);
            break;
        }
        case 3: {
            Asset model;
            (void)model.fromJSON(payload);
            break;
        }
        case 4: {
            Bars model;
            (void)model.fromJSON(payload);
            break;
        }
        case 5: {
            Snapshot model;
            (void)model.fromJSON(payload);
            break;
        }
        case 6: {
            Trade model;
            (void)model.fromJSON(payload);
            break;
        }
        case 7: {
            Quote model;
            (void)model.fromJSON(payload);
            break;
        }
        case 8: {
            OptionContracts model;
            (void)model.fromJSON(payload);
            break;
        }
        case 9: {
            NewsArticles model;
            (void)model.fromJSON(payload);
            break;
        }
        case 10: {
            CryptoSnapshot model;
            (void)model.fromJSON(payload);
            break;
        }
        case 11: {
            CryptoOrderbook model;
            (void)model.fromJSON(payload);
            break;
        }
        case 12: {
            CorporateActions model;
            (void)model.fromJSON(payload);
            break;
        }
        case 13: {
            Auctions model;
            (void)model.fromJSON(payload);
            break;
        }
        case 14: {
            Watchlist model;
            (void)model.fromJSON(payload);
            break;
        }
        default: {
            PortfolioHistory model;
            (void)model.fromJSON(payload);
            break;
        }
    }
}

inline void runWsFrame(const std::uint8_t* data, std::size_t size) {
    const std::string text(reinterpret_cast<const char*>(data), size);
    (void)stream::parseReply(text);
    (void)stream::parseDataMessages(text);
    (void)stream::parseWebSocketUrl(text);
}

inline void runOrderRequest(const std::uint8_t* data, std::size_t size) {
    if (size < 4) {
        return;
    }
    const std::uint8_t flags = data[0];
    const std::string_view rest(reinterpret_cast<const char*>(data + 1), size - 1);
    const std::size_t split1 = rest.size() / 3U;
    const std::size_t split2 = (rest.size() * 2U) / 3U;

    const std::string part1(rest.substr(0, split1));
    const std::string part2(rest.substr(split1, split2 - split1));
    const std::string part3(rest.substr(split2));

    OrderRequest req;
    req.symbol = part1;
    if ((flags & 1U) != 0U) {
        req.notional = part2;
    } else {
        req.qty = part2;
    }
    req.side = (flags & 2U) != 0U ? OrderSide::Sell : OrderSide::Buy;
    req.type = static_cast<OrderType>((flags >> 2U) % 5U);
    req.time_in_force = static_cast<OrderTimeInForce>((flags >> 5U) % 6U);
    req.client_order_id = part3;
    req.extended_hours = (flags & 4U) != 0U;
    if ((flags & 8U) != 0U) {
        req.order_class = OrderClass::Bracket;
        req.take_profit = TakeProfitParams{part2};
        req.stop_loss = StopLossParams{part2, part3};
    }

    (void)isValidPositiveDecimal(part2);
    if (Expected<std::string> body = serializeOrderRequest(req); body.has_value()) {
        Order round_trip;
        (void)round_trip.fromJSON(*body);
    }

    ReplaceOrderRequest replace;
    replace.qty = part2;
    replace.limit_price = part3;
    replace.client_order_id = part1;
    (void)serializeReplaceOrderRequest(replace);

    const stream::MessageGenerator gen;
    (void)gen.authentication(part1, part2);
    (void)gen.dataAuthentication(part1, part2);
    stream::DataStreamSubscription sub;
    sub.trades = {part1};
    sub.quotes = {part2};
    sub.bars = {part3};
    (void)gen.dataSubscribe(sub);
}

}  // namespace alpaca::markets::fuzz
