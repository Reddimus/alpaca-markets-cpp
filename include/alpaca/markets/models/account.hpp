#pragma once

#include <alpaca/markets/models/status.hpp>

#include <string>

namespace alpaca::markets {

/// Alpaca trading account snapshot.
class Account {
public:
    /// Deserialize a JSON object into this Account.
    Status fromJSON(const std::string& json);

    bool account_blocked = false;          ///< Whether account activity is blocked.
    std::string account_number;            ///< Human-readable account number.
    std::string buying_power;              ///< Available buying power.
    std::string cash;                      ///< Cash balance.
    std::string created_at;                ///< Account creation timestamp (RFC3339).
    std::string currency;                  ///< Base currency code (for example `"USD"`).
    int daytrade_count = 0;                ///< Rolling 5-day day-trade count.
    std::string daytrading_buying_power;   ///< Day-trading buying power.
    std::string equity;                    ///< Total account equity.
    std::string id;                        ///< Account UUID.
    std::string initial_margin;            ///< Initial margin requirement.
    std::string last_equity;               ///< Equity at previous market close.
    std::string last_maintenance_margin;   ///< Previous day's maintenance margin.
    std::string long_market_value;         ///< Market value of long positions.
    std::string maintenance_margin;        ///< Current maintenance margin requirement.
    std::string multiplier;                ///< Buying power multiplier string.
    bool pattern_day_trader = false;       ///< Whether flagged as a pattern day trader.
    std::string portfolio_value;           ///< Total portfolio value.
    std::string regt_buying_power;         ///< Reg-T buying power.
    std::string short_market_value;        ///< Market value of short positions.
    bool shorting_enabled = false;         ///< Whether short selling is permitted.
    std::string sma;                       ///< Special memorandum account value.
    std::string status;                    ///< Account status (for example `"ACTIVE"`).
    bool trade_suspended_by_user = false;  ///< Whether trading was paused by the user.
    bool trading_blocked = false;          ///< Whether trading is blocked.
    bool transfers_blocked = false;        ///< Whether transfers are blocked.
};

/// Account-level trading configuration flags.
class AccountConfigurations {
public:
    /// Deserialize a JSON object into this AccountConfigurations.
    Status fromJSON(const std::string& json);

    std::string dtbp_check;           ///< Day-trade buying power check policy (`both`, `entry`, `exit`).
    bool no_shorting = false;         ///< Whether shorting is disabled.
    bool suspend_trade = false;       ///< Whether new orders are suspended.
    std::string trade_confirm_email;  ///< Trade confirmation email setting (`all` or `none`).
};

/// Trade fill activity record (`activity_type == "FILL"`).
class TradeActivity {
public:
    /// Deserialize a JSON object into this TradeActivity.
    Status fromJSON(const std::string& json);

    std::string activity_type;     ///< Activity discriminator (`"FILL"`).
    std::string cum_qty;           ///< Cumulative filled quantity.
    std::string id;                ///< Activity ID.
    std::string leaves_qty;        ///< Remaining unfilled quantity.
    std::string order_id;          ///< Associated order UUID.
    std::string price;             ///< Execution price.
    std::string qty;               ///< Fill quantity.
    std::string side;              ///< Side (`"buy"` or `"sell"`).
    std::string symbol;            ///< Instrument symbol.
    std::string transaction_time;  ///< Fill timestamp (RFC3339).
    std::string type;              ///< Fill type (`"fill"` or `"partial_fill"`).
};

/// Non-trade account activity record (dividends, interest, journals, transfers).
class NonTradeActivity {
public:
    /// Deserialize a JSON object into this NonTradeActivity.
    Status fromJSON(const std::string& json);

    std::string activity_type;     ///< Activity discriminator (for example `"DIV"`, `"INT"`).
    std::string date;              ///< Effective date (`YYYY-MM-DD`).
    std::string id;                ///< Activity ID.
    std::string net_amount;        ///< Net dollar amount.
    std::string per_share_amount;  ///< Per-share payout when applicable.
    std::string qty;               ///< Associated quantity.
    std::string symbol;            ///< Associated symbol when applicable.
};

}  // namespace alpaca::markets
