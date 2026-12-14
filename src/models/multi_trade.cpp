#include <alpaca/markets/multi_trade.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, MultiTrades& out) {
    if (Status s = parseSymbolVectorMap(node, "trades", "trade", out.trades); !s.ok()) {
        return s;
    }
    PARSE_STRING(out.next_page_token, "next_page_token");
    return Status();
}

}  // namespace json_detail

Status MultiTrades::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "multi trades", *this);
}

}  // namespace alpaca::markets
