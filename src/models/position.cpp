#include <alpaca/markets/position.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Position& out) {
    PARSE_STRING(out.asset_class, "asset_class");
    PARSE_STRING(out.asset_id, "asset_id");
    PARSE_STRING(out.avg_entry_price, "avg_entry_price");
    PARSE_STRING(out.change_today, "change_today");
    PARSE_STRING(out.cost_basis, "cost_basis");
    PARSE_STRING(out.current_price, "current_price");
    PARSE_STRING(out.exchange, "exchange");
    PARSE_STRING(out.lastday_price, "lastday_price");
    PARSE_STRING(out.market_value, "market_value");
    PARSE_STRING(out.qty, "qty");
    PARSE_STRING(out.side, "side");
    PARSE_STRING(out.symbol, "symbol");
    PARSE_STRING(out.unrealized_intraday_pl, "unrealized_intraday_pl");
    PARSE_STRING(out.unrealized_intraday_plpc, "unrealized_intraday_plpc");
    PARSE_STRING(out.unrealized_pl, "unrealized_pl");
    PARSE_STRING(out.unrealized_plpc, "unrealized_plpc");
    return Status();
}

}  // namespace json_detail

Status Position::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "position", *this);
}

}  // namespace alpaca::markets
