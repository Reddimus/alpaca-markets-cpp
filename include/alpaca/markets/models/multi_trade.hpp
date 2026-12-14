#pragma once

#include <alpaca/markets/models/trade.hpp>

#include <map>
#include <string>
#include <vector>

namespace alpaca::markets {

/// Multi-symbol paginated historical trades response.
class MultiTrades {
public:
    /// Deserialize a JSON object into this MultiTrades envelope.
    Status fromJSON(const std::string& json);

    std::map<std::string, std::vector<Trade>> trades;  ///< Trades keyed by symbol.
    std::string next_page_token;                       ///< Continuation token for pagination.
};

}  // namespace alpaca::markets
