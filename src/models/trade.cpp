#include <alpaca/markets/trade.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Trade& out) {
    PARSE_DOUBLE(out.price, "p");
    PARSE_DOUBLE(out.size, "s");
    PARSE_STRING(out.exchange, "x");
    PARSE_UINT64(out.id, "i");
    PARSE_STRING(out.timestamp, "t");
    PARSE_VECTOR_STRINGS(out.conditions, "c");
    PARSE_STRING(out.tape, "z");
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, LatestTrade& out) {
    PARSE_STRING(out.symbol, "symbol");
    return parseNestedObject(node, "trade", "trade", out.trade);
}

}  // namespace json_detail

Status Trade::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "trade", *this);
}

Status LatestTrade::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "latest trade", *this);
}

}  // namespace alpaca::markets
