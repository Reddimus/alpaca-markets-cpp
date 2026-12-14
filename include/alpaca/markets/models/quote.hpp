#pragma once

#include <alpaca/markets/models/status.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace alpaca::markets {

/// Market Data v2 NBBO stock quote record.
class Quote {
public:
    /// Deserialize a JSON object into this Quote.
    Status fromJSON(const std::string& json);

    double ask_price = 0.0;               ///< Best ask price (`"ap"`).
    double ask_size = 0.0;                ///< Best ask size (`"as"`).
    std::string ask_exchange;             ///< Ask exchange code (`"ax"`).
    double bid_price = 0.0;               ///< Best bid price (`"bp"`).
    double bid_size = 0.0;                ///< Best bid size (`"bs"`).
    std::string bid_exchange;             ///< Bid exchange code (`"bx"`).
    std::string timestamp;                ///< RFC3339 quote timestamp (`"t"`).
    std::vector<std::string> conditions;  ///< Quote condition codes (`"c"`).
};

/// Single-symbol latest quote envelope from `/v2/stocks/{symbol}/quotes/latest`.
class LatestQuote {
public:
    /// Deserialize a JSON object into this LatestQuote.
    Status fromJSON(const std::string& json);

    std::string symbol;  ///< Ticker symbol.
    Quote quote;         ///< Nested latest quote.
};

/// Legacy alias for LatestQuote.
using LastQuote = LatestQuote;

}  // namespace alpaca::markets
