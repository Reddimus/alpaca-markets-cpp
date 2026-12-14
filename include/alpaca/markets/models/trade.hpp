#pragma once

#include <alpaca/markets/models/status.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace alpaca::markets {

/// Market Data v2 stock trade print.
class Trade {
public:
    /// Deserialize a JSON object into this Trade.
    Status fromJSON(const std::string& json);

    double price = 0.0;                   ///< Trade execution price (`"p"`).
    double size = 0.0;                    ///< Trade size (`"s"`), supporting fractional quantities.
    std::string exchange;                 ///< Reporting exchange code (`"x"`).
    uint64_t id = 0;                      ///< Full-width 64-bit trade ID (`"i"`).
    std::string timestamp;                ///< RFC3339 trade timestamp (`"t"`).
    std::vector<std::string> conditions;  ///< Trade condition codes (`"c"`).
    std::string tape;                     ///< SIP tape code (`"z"`, `"A"`, `"B"`, or `"C"`).
};

/// Single-symbol latest trade envelope from `/v2/stocks/{symbol}/trades/latest`.
class LatestTrade {
public:
    /// Deserialize a JSON object into this LatestTrade.
    Status fromJSON(const std::string& json);

    std::string symbol;  ///< Ticker symbol.
    Trade trade;         ///< Nested latest trade.
};

/// Legacy alias for LatestTrade.
using LastTrade = LatestTrade;

}  // namespace alpaca::markets
