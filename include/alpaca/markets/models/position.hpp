#pragma once

#include <alpaca/markets/models/status.hpp>

#include <string>

namespace alpaca::markets {

/// Open position record from `/v2/positions`.
class Position {
public:
    /// Deserialize a JSON object into this Position.
    Status fromJSON(const std::string& json);

    std::string asset_class;               ///< Asset class (`us_equity`, `crypto`, etc.).
    std::string asset_id;                  ///< Underlying asset UUID.
    std::string avg_entry_price;           ///< Average entry cost per share/coin.
    std::string change_today;              ///< Intraday price change ratio.
    std::string cost_basis;                ///< Total position cost basis.
    std::string current_price;             ///< Current mark price.
    std::string exchange;                  ///< Primary listing exchange.
    std::string lastday_price;             ///< Prior trading day closing price.
    std::string market_value;              ///< Current position market value.
    std::string qty;                       ///< Position quantity decimal string.
    std::string side;                      ///< Position side (`"long"` or `"short"`).
    std::string symbol;                    ///< Instrument symbol.
    std::string unrealized_intraday_pl;    ///< Unrealized intraday P&L in dollars.
    std::string unrealized_intraday_plpc;  ///< Unrealized intraday P&L percentage.
    std::string unrealized_pl;             ///< Total unrealized P&L in dollars.
    std::string unrealized_plpc;           ///< Total unrealized P&L percentage.
};

}  // namespace alpaca::markets
