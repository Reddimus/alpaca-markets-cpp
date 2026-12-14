#pragma once

#include <alpaca/markets/models/status.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace alpaca::markets {

/// Market Data v2 OHLCV bar record.
class Bar {
public:
    /// Deserialize a JSON object into this Bar.
    Status fromJSON(const std::string& json);

    std::string timestamp;     ///< RFC3339 bar timestamp (`"t"`).
    double open_price = 0.0;   ///< Opening price (`"o"`).
    double high_price = 0.0;   ///< High price (`"h"`).
    double low_price = 0.0;    ///< Low price (`"l"`).
    double close_price = 0.0;  ///< Closing price (`"c"`).
    double volume = 0.0;       ///< Bar volume (`"v"`), supporting fractional quantities.
    uint64_t trade_count = 0;  ///< Trade count (`"n"`).
    double vwap = 0.0;         ///< Volume-weighted average price (`"vw"`).
};

/// Multi-symbol paginated bars response.
class Bars {
public:
    /// Deserialize a JSON object into this Bars envelope.
    Status fromJSON(const std::string& json);

    std::map<std::string, std::vector<Bar>> bars;  ///< Bar series keyed by symbol.
    std::string next_page_token;                   ///< Continuation token for pagination.
};

}  // namespace alpaca::markets
