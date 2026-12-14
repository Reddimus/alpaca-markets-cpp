#include <alpaca/markets/account.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Account& out) {
    PARSE_BOOL(out.account_blocked, "account_blocked");
    PARSE_STRING(out.account_number, "account_number");
    PARSE_STRING(out.buying_power, "buying_power");
    PARSE_STRING(out.cash, "cash");
    PARSE_STRING(out.created_at, "created_at");
    PARSE_STRING(out.currency, "currency");
    PARSE_INT(out.daytrade_count, "daytrade_count");
    PARSE_STRING(out.daytrading_buying_power, "daytrading_buying_power");
    PARSE_STRING(out.equity, "equity");
    PARSE_STRING(out.id, "id");
    PARSE_STRING(out.initial_margin, "initial_margin");
    PARSE_STRING(out.last_equity, "last_equity");
    PARSE_STRING(out.last_maintenance_margin, "last_maintenance_margin");
    PARSE_STRING(out.long_market_value, "long_market_value");
    PARSE_STRING(out.maintenance_margin, "maintenance_margin");
    PARSE_STRING(out.multiplier, "multiplier");
    PARSE_BOOL(out.pattern_day_trader, "pattern_day_trader");
    PARSE_STRING(out.portfolio_value, "portfolio_value");
    PARSE_STRING(out.regt_buying_power, "regt_buying_power");
    PARSE_STRING(out.short_market_value, "short_market_value");
    PARSE_BOOL(out.shorting_enabled, "shorting_enabled");
    PARSE_STRING(out.sma, "sma");
    PARSE_STRING(out.status, "status");
    PARSE_BOOL(out.trade_suspended_by_user, "trade_suspended_by_user");
    PARSE_BOOL(out.trading_blocked, "trading_blocked");
    PARSE_BOOL(out.transfers_blocked, "transfers_blocked");
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, AccountConfigurations& out) {
    PARSE_STRING(out.dtbp_check, "dtbp_check");
    PARSE_BOOL(out.no_shorting, "no_shorting");
    PARSE_BOOL(out.suspend_trade, "suspend_trade");
    PARSE_STRING(out.trade_confirm_email, "trade_confirm_email");
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, TradeActivity& out) {
    PARSE_STRING(out.activity_type, "activity_type");
    PARSE_STRING(out.cum_qty, "cum_qty");
    PARSE_STRING(out.id, "id");
    PARSE_STRING(out.leaves_qty, "leaves_qty");
    PARSE_STRING(out.order_id, "order_id");
    PARSE_STRING(out.price, "price");
    PARSE_STRING(out.qty, "qty");
    PARSE_STRING(out.side, "side");
    PARSE_STRING(out.symbol, "symbol");
    PARSE_STRING(out.transaction_time, "transaction_time");
    PARSE_STRING(out.type, "type");
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, NonTradeActivity& out) {
    PARSE_STRING(out.activity_type, "activity_type");
    PARSE_STRING(out.date, "date");
    PARSE_STRING(out.id, "id");
    PARSE_STRING(out.net_amount, "net_amount");
    PARSE_STRING(out.per_share_amount, "per_share_amount");
    PARSE_STRING(out.qty, "qty");
    PARSE_STRING(out.symbol, "symbol");
    return Status();
}

}  // namespace json_detail

Status Account::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "account", *this);
}

Status AccountConfigurations::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "account configurations", *this);
}

Status TradeActivity::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "trade activity", *this);
}

Status NonTradeActivity::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "non-trade activity", *this);
}

}  // namespace alpaca::markets
