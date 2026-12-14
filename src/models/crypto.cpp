#include <alpaca/markets/crypto.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace {

Status parseOrderbookLevels(const glz::generic_u64::object_t& obj, std::string_view key,
                            std::vector<CryptoOrderbookEntry>& out) {
    const glz::generic_u64::object_t::const_iterator it = obj.find(key);
    if (it == obj.end() || !it->second.is_array()) {
        return Status();
    }
    const glz::generic_u64::array_t& arr = it->second.get_array();
    out.reserve(arr.size());
    for (const glz::generic_u64& elem : arr) {
        if (!elem.is_object()) {
            return {1, "Deserialized valid JSON but orderbook level wasn't an object"};
        }
        const glz::generic_u64::object_t& node = elem.get_object();
        CryptoOrderbookEntry level;
        PARSE_DOUBLE(level.price, "p");
        PARSE_DOUBLE(level.size, "s");
        out.push_back(level);
    }
    return Status();
}

}  // namespace

std::string cryptoFeedToString(CryptoFeed feed) {
    switch (feed) {
        case CryptoFeed::US:
            return "us";
        case CryptoFeed::Global:
            return "global";
        default:
            return "us";
    }
}

CryptoFeed stringToCryptoFeed(const std::string& s) {
    if (s == "global") {
        return CryptoFeed::Global;
    }
    return CryptoFeed::US;
}

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, CryptoTrade& out) {
    PARSE_DOUBLE(out.price, "p");
    PARSE_DOUBLE(out.size, "s");
    PARSE_STRING(out.timestamp, "t");
    PARSE_UINT64(out.id, "i");
    PARSE_STRING(out.taker_side, "tks");
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, CryptoQuote& out) {
    PARSE_DOUBLE(out.ask_price, "ap");
    PARSE_DOUBLE(out.ask_size, "as");
    PARSE_DOUBLE(out.bid_price, "bp");
    PARSE_DOUBLE(out.bid_size, "bs");
    PARSE_STRING(out.timestamp, "t");
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, CryptoBar& out) {
    PARSE_STRING(out.timestamp, "t");
    PARSE_DOUBLE(out.open_price, "o");
    PARSE_DOUBLE(out.high_price, "h");
    PARSE_DOUBLE(out.low_price, "l");
    PARSE_DOUBLE(out.close_price, "c");
    PARSE_DOUBLE(out.volume, "v");
    PARSE_UINT64(out.trade_count, "n");
    PARSE_DOUBLE(out.vwap, "vw");
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, CryptoOrderbook& out) {
    PARSE_STRING(out.timestamp, "t");
    if (Status s = parseOrderbookLevels(node, "b", out.bids); !s.ok()) {
        return s;
    }
    return parseOrderbookLevels(node, "a", out.asks);
}

Status parseObject(const glz::generic_u64::object_t& node, CryptoSnapshot& out) {
    if (Status s = parseNestedObject(node, "latestTrade", "crypto trade", out.latest_trade); !s.ok()) {
        return s;
    }
    if (Status s = parseNestedObject(node, "latestQuote", "crypto quote", out.latest_quote); !s.ok()) {
        return s;
    }
    if (Status s = parseNestedObject(node, "minuteBar", "crypto bar", out.minute_bar); !s.ok()) {
        return s;
    }
    if (Status s = parseNestedObject(node, "dailyBar", "crypto bar", out.daily_bar); !s.ok()) {
        return s;
    }
    return parseNestedObject(node, "prevDailyBar", "crypto bar", out.prev_daily_bar);
}

Status parseObject(const glz::generic_u64::object_t& node, CryptoTrades& out) {
    if (Status s = parseSymbolVectorMap(node, "trades", "crypto trade", out.trades); !s.ok()) {
        return s;
    }
    PARSE_STRING(out.next_page_token, "next_page_token");
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, CryptoQuotes& out) {
    if (Status s = parseSymbolVectorMap(node, "quotes", "crypto quote", out.quotes); !s.ok()) {
        return s;
    }
    PARSE_STRING(out.next_page_token, "next_page_token");
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, CryptoBars& out) {
    if (Status s = parseSymbolVectorMap(node, "bars", "crypto bar", out.bars); !s.ok()) {
        return s;
    }
    PARSE_STRING(out.next_page_token, "next_page_token");
    return Status();
}

}  // namespace json_detail

Status CryptoTrade::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "crypto trade", *this);
}

Status CryptoQuote::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "crypto quote", *this);
}

Status CryptoBar::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "crypto bar", *this);
}

Status CryptoOrderbook::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "crypto orderbook", *this);
}

Status CryptoSnapshot::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "crypto snapshot", *this);
}

Status CryptoTrades::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "crypto trades", *this);
}

Status CryptoQuotes::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "crypto quotes", *this);
}

Status CryptoBars::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "crypto bars", *this);
}

}  // namespace alpaca::markets
