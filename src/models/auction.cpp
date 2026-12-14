#include <alpaca/markets/auction.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Auction& out) {
    PARSE_STRING(out.timestamp, "t");
    PARSE_DOUBLE(out.price, "p");
    PARSE_UINT64(out.size, "s");
    PARSE_STRING(out.exchange, "x");
    PARSE_STRING(out.condition, "c");
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, SymbolAuctions& out) {
    return parseArrayField(node, "d", "auction", out.daily_auctions);
}

Status parseObject(const glz::generic_u64::object_t& node, Auctions& out) {
    if (Status s = parseObjectMap(node, "auctions", "symbol auctions", out.auctions); !s.ok()) {
        return s;
    }
    PARSE_STRING(out.next_page_token, "next_page_token");
    return Status();
}

}  // namespace json_detail

Status Auction::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "auction", *this);
}

Status SymbolAuctions::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "symbol auctions", *this);
}

Status Auctions::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "auctions", *this);
}

}  // namespace alpaca::markets
