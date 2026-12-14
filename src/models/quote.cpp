#include <alpaca/markets/quote.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Quote& out) {
    PARSE_DOUBLE(out.ask_price, "ap");
    PARSE_DOUBLE(out.ask_size, "as");
    PARSE_STRING(out.ask_exchange, "ax");
    PARSE_DOUBLE(out.bid_price, "bp");
    PARSE_DOUBLE(out.bid_size, "bs");
    PARSE_STRING(out.bid_exchange, "bx");
    PARSE_STRING(out.timestamp, "t");
    PARSE_VECTOR_STRINGS(out.conditions, "c");
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, LatestQuote& out) {
    PARSE_STRING(out.symbol, "symbol");
    return parseNestedObject(node, "quote", "quote", out.quote);
}

}  // namespace json_detail

Status Quote::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "quote", *this);
}

Status LatestQuote::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "latest quote", *this);
}

}  // namespace alpaca::markets
