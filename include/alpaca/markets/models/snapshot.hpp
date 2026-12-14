#pragma once

#include <alpaca/markets/models/bars.hpp>
#include <alpaca/markets/models/quote.hpp>
#include <alpaca/markets/models/status.hpp>
#include <alpaca/markets/models/trade.hpp>

#include <map>
#include <string>

namespace alpaca::markets {

/// Stock market snapshot combining latest trade, quote, and OHLCV bars.
class Snapshot {
public:
    /// Deserialize a JSON object into this Snapshot.
    Status fromJSON(const std::string& json);

    Trade latest_trade;  ///< Latest trade (`"latestTrade"`).
    Quote latest_quote;  ///< Latest quote (`"latestQuote"`).
    Bar minute_bar;      ///< Latest minute bar (`"minuteBar"`).
    Bar daily_bar;       ///< Current daily bar (`"dailyBar"`).
    Bar prev_daily_bar;  ///< Previous daily bar (`"prevDailyBar"`).
};

/// Multi-symbol snapshots envelope.
class Snapshots {
public:
    /// Deserialize a JSON object into this Snapshots envelope.
    Status fromJSON(const std::string& json);

    std::map<std::string, Snapshot> snapshots;  ///< Snapshots keyed by symbol.
};

}  // namespace alpaca::markets
