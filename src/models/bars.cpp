#include <alpaca/markets/bars.hpp>

#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace bars_detail {

struct FastBar {
    std::optional<std::string> t;
    std::optional<double> o;
    std::optional<double> h;
    std::optional<double> l;
    std::optional<double> c;
    std::optional<double> v;
    std::optional<std::uint64_t> n;
    std::optional<double> vw;
};

struct FastBars {
    std::optional<std::map<std::string, std::optional<std::vector<FastBar>>>> bars;
    std::optional<std::string> next_page_token;
};

}  // namespace bars_detail

namespace {

bool finiteOrAbsent(const std::optional<double>& value) {
    return !value.has_value() || std::isfinite(*value);
}

bool convertFastBar(bars_detail::FastBar& src, Bar& dst) {
    if (!finiteOrAbsent(src.o) || !finiteOrAbsent(src.h) || !finiteOrAbsent(src.l) || !finiteOrAbsent(src.c) ||
        !finiteOrAbsent(src.v) || !finiteOrAbsent(src.vw)) {
        return false;
    }
    dst = Bar{};
    if (src.t.has_value()) {
        dst.timestamp = std::move(*src.t);
    }
    dst.open_price = src.o.value_or(0.0);
    dst.high_price = src.h.value_or(0.0);
    dst.low_price = src.l.value_or(0.0);
    dst.close_price = src.c.value_or(0.0);
    dst.volume = src.v.value_or(0.0);
    dst.trade_count = src.n.value_or(0);
    dst.vwap = src.vw.value_or(0.0);
    return true;
}

}  // namespace

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Bar& out) {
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

Status parseObject(const glz::generic_u64::object_t& node, Bars& out) {
    if (Status s = parseSymbolVectorMap(node, "bars", "bar", out.bars); !s.ok()) {
        return s;
    }
    PARSE_STRING(out.next_page_token, "next_page_token");
    return Status();
}

}  // namespace json_detail

Status Bar::fromJSON(const std::string& json) {
    bars_detail::FastBar fast{};
    if (glz::error_ctx ec = glz::read<json_detail::kFastReadOptions>(fast, json); !ec) {
        Bar parsed;
        if (convertFastBar(fast, parsed)) {
            *this = std::move(parsed);
            return Status();
        }
    }
    return json_detail::parseJsonString(json, "bar", *this);
}

Status Bars::fromJSON(const std::string& json) {
    bars_detail::FastBars fast{};
    if (glz::error_ctx ec = glz::read<json_detail::kFastReadOptions>(fast, json); !ec) {
        Bars parsed;
        bool valid = true;
        if (fast.bars.has_value()) {
            for (auto& [symbol, maybe_list] : *fast.bars) {
                std::vector<Bar> symbol_bars;
                if (maybe_list.has_value()) {
                    symbol_bars.reserve(maybe_list->size());
                    for (bars_detail::FastBar& item : *maybe_list) {
                        Bar bar;
                        if (!convertFastBar(item, bar)) {
                            valid = false;
                            break;
                        }
                        symbol_bars.push_back(std::move(bar));
                    }
                }
                if (!valid) {
                    break;
                }
                parsed.bars[symbol] = std::move(symbol_bars);
            }
        }
        if (valid) {
            if (fast.next_page_token.has_value()) {
                parsed.next_page_token = std::move(*fast.next_page_token);
            }
            *this = std::move(parsed);
            return Status();
        }
    }
    return json_detail::parseJsonString(json, "bars", *this);
}

}  // namespace alpaca::markets
