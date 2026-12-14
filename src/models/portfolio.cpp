#include <alpaca/markets/portfolio.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, PortfolioHistory& out) {
    PARSE_DOUBLE(out.base_value, "base_value");
    PARSE_VECTOR_DOUBLES(out.equity, "equity");
    PARSE_VECTOR_DOUBLES(out.profit_loss, "profit_loss");
    PARSE_VECTOR_DOUBLES(out.profit_loss_pct, "profit_loss_pct");
    PARSE_STRING(out.timeframe, "timeframe");
    PARSE_VECTOR_UINT64(out.timestamp, "timestamp");
    return Status();
}

}  // namespace json_detail

Status PortfolioHistory::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "portfolio history", *this);
}

}  // namespace alpaca::markets
