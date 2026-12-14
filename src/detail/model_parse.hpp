#pragma once

// Internal single-pass AST model parsers (zero re-serialization).

#include <alpaca/markets/account.hpp>
#include <alpaca/markets/announcement.hpp>
#include <alpaca/markets/asset.hpp>
#include <alpaca/markets/auction.hpp>
#include <alpaca/markets/bars.hpp>
#include <alpaca/markets/calendar.hpp>
#include <alpaca/markets/clock.hpp>
#include <alpaca/markets/corporate_action.hpp>
#include <alpaca/markets/crypto.hpp>
#include <alpaca/markets/multi_quote.hpp>
#include <alpaca/markets/multi_trade.hpp>
#include <alpaca/markets/news.hpp>
#include <alpaca/markets/option.hpp>
#include <alpaca/markets/order.hpp>
#include <alpaca/markets/portfolio.hpp>
#include <alpaca/markets/position.hpp>
#include <alpaca/markets/quote.hpp>
#include <alpaca/markets/snapshot.hpp>
#include <alpaca/markets/trade.hpp>
#include <alpaca/markets/watchlist.hpp>

#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "json.hpp"

namespace alpaca::markets::json_detail {

// Per-model direct AST object parsers (defined in src/models/*.cpp).
Status parseObject(const glz::generic_u64::object_t& node, Account& out);
Status parseObject(const glz::generic_u64::object_t& node, AccountConfigurations& out);
Status parseObject(const glz::generic_u64::object_t& node, TradeActivity& out);
Status parseObject(const glz::generic_u64::object_t& node, NonTradeActivity& out);
Status parseObject(const glz::generic_u64::object_t& node, Announcement& out);
Status parseObject(const glz::generic_u64::object_t& node, Asset& out);
Status parseObject(const glz::generic_u64::object_t& node, Auction& out);
Status parseObject(const glz::generic_u64::object_t& node, SymbolAuctions& out);
Status parseObject(const glz::generic_u64::object_t& node, Auctions& out);
Status parseObject(const glz::generic_u64::object_t& node, Bar& out);
Status parseObject(const glz::generic_u64::object_t& node, Bars& out);
Status parseObject(const glz::generic_u64::object_t& node, Date& out);
Status parseObject(const glz::generic_u64::object_t& node, Clock& out);
Status parseObject(const glz::generic_u64::object_t& node, CorporateAction& out);
Status parseObject(const glz::generic_u64::object_t& node, CorporateActions& out);
Status parseObject(const glz::generic_u64::object_t& node, CryptoTrade& out);
Status parseObject(const glz::generic_u64::object_t& node, CryptoQuote& out);
Status parseObject(const glz::generic_u64::object_t& node, CryptoBar& out);
Status parseObject(const glz::generic_u64::object_t& node, CryptoOrderbook& out);
Status parseObject(const glz::generic_u64::object_t& node, CryptoSnapshot& out);
Status parseObject(const glz::generic_u64::object_t& node, CryptoTrades& out);
Status parseObject(const glz::generic_u64::object_t& node, CryptoQuotes& out);
Status parseObject(const glz::generic_u64::object_t& node, CryptoBars& out);
Status parseObject(const glz::generic_u64::object_t& node, MultiQuotes& out);
Status parseObject(const glz::generic_u64::object_t& node, MultiTrades& out);
Status parseObject(const glz::generic_u64::object_t& node, News& out);
Status parseObject(const glz::generic_u64::object_t& node, NewsArticles& out);
Status parseObject(const glz::generic_u64::object_t& node, OptionContract& out);
Status parseObject(const glz::generic_u64::object_t& node, OptionContracts& out);
Status parseObject(const glz::generic_u64::object_t& node, Order& out);
Status parseObject(const glz::generic_u64::object_t& node, PortfolioHistory& out);
Status parseObject(const glz::generic_u64::object_t& node, Position& out);
Status parseObject(const glz::generic_u64::object_t& node, Quote& out);
Status parseObject(const glz::generic_u64::object_t& node, LatestQuote& out);
Status parseObject(const glz::generic_u64::object_t& node, Snapshot& out);
Status parseObject(const glz::generic_u64::object_t& node, Snapshots& out);
Status parseObject(const glz::generic_u64::object_t& node, Trade& out);
Status parseObject(const glz::generic_u64::object_t& node, LatestTrade& out);
Status parseObject(const glz::generic_u64::object_t& node, Watchlist& out);

template <class T>
Status parseNode(const glz::generic_u64& value, const char* tag, T& out) {
    if (!value.is_object()) {
        return Status(1, std::string("Deserialized valid JSON but it wasn't a ") + tag + " object");
    }
    out = T{};
    return parseObject(value.get_object(), out);
}

template <class T>
Status parseJsonString(std::string_view json, const char* tag, T& out) {
    glz::generic_u64 root{};
    if (Status s = parseJsonRoot(json, tag, root); !s.ok()) {
        return s;
    }
    return parseNode(root, tag, out);
}

template <class T>
Status parseNestedObject(const glz::generic_u64::object_t& obj, std::string_view key, const char* tag, T& out) {
    const glz::generic_u64::object_t::const_iterator it = obj.find(key);
    if (it == obj.end() || !it->second.is_object()) {
        return Status();
    }
    return parseNode(it->second, tag, out);
}

template <class T>
Status parseArrayNodes(const glz::generic_u64::array_t& arr, const char* tag, std::vector<T>& out) {
    out.reserve(out.size() + arr.size());
    for (const glz::generic_u64& elem : arr) {
        T item;
        if (Status s = parseNode(elem, tag, item); !s.ok()) {
            return s;
        }
        out.push_back(std::move(item));
    }
    return Status();
}

template <class T>
Status parseRootArray(const glz::generic_u64& root, const char* tag, std::vector<T>& out) {
    if (!root.is_array()) {
        return Status(1, "Expected JSON array at root");
    }
    return parseArrayNodes(root.get_array(), tag, out);
}

template <class T>
Status parseArrayField(const glz::generic_u64::object_t& obj, std::string_view key, const char* tag,
                       std::vector<T>& out) {
    const glz::generic_u64::object_t::const_iterator it = obj.find(key);
    if (it == obj.end() || !it->second.is_array()) {
        return Status();
    }
    return parseArrayNodes(it->second.get_array(), tag, out);
}

template <class T>
Status parseObjectMapNodes(const glz::generic_u64::object_t& map_obj, const char* tag, std::map<std::string, T>& out) {
    for (const auto& [sym, val] : map_obj) {
        T item;
        if (Status s = parseNode(val, tag, item); !s.ok()) {
            return s;
        }
        out[sym] = std::move(item);
    }
    return Status();
}

template <class T>
Status parseObjectMap(const glz::generic_u64::object_t& obj, std::string_view key, const char* tag,
                      std::map<std::string, T>& out) {
    const glz::generic_u64::object_t::const_iterator it = obj.find(key);
    if (it == obj.end() || !it->second.is_object()) {
        return Status();
    }
    return parseObjectMapNodes(it->second.get_object(), tag, out);
}

template <class T>
Status parseSymbolVectorMap(const glz::generic_u64::object_t& obj, std::string_view key, const char* tag,
                            std::map<std::string, std::vector<T>>& out) {
    const glz::generic_u64::object_t::const_iterator it = obj.find(key);
    if (it == obj.end() || !it->second.is_object()) {
        return Status();
    }
    for (const auto& [symbol, value] : it->second.get_object()) {
        std::vector<T> items;
        if (value.is_array()) {
            if (Status s = parseArrayNodes(value.get_array(), tag, items); !s.ok()) {
                return s;
            }
        }
        out[symbol] = std::move(items);
    }
    return Status();
}

template <class T>
Status parseSymbolFromObjectMap(std::string_view body, std::string_view outer_key, std::string_view symbol,
                                const char* tag, T& out, const std::string& not_found_msg) {
    glz::generic_u64 root{};
    if (glz::error_ctx ec = glz::read<kReadOptions>(root, body); ec) {
        return Status(1, std::string("Received parse error when deserializing ") + std::string(outer_key) + " JSON");
    }
    if (!root.is_object()) {
        return Status(1, not_found_msg);
    }
    const glz::generic_u64::object_t& root_obj = root.get_object();
    const glz::generic_u64::object_t::const_iterator outer_it = root_obj.find(outer_key);
    if (outer_it == root_obj.end() || !outer_it->second.is_object()) {
        return Status(1, not_found_msg);
    }
    const glz::generic_u64::object_t& outer = outer_it->second.get_object();
    const glz::generic_u64::object_t::const_iterator sym_it = outer.find(symbol);
    if (sym_it == outer.end() || !sym_it->second.is_object()) {
        return Status(1, not_found_msg);
    }
    return parseNode(sym_it->second, tag, out);
}

}  // namespace alpaca::markets::json_detail
