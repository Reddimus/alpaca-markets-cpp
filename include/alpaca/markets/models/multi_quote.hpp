#pragma once

#include <alpaca/markets/models/quote.hpp>

#include <map>
#include <string>
#include <vector>

namespace alpaca::markets {

/// Multi-symbol paginated historical quotes response.
class MultiQuotes {
public:
    /// Deserialize a JSON object into this MultiQuotes envelope.
    Status fromJSON(const std::string& json);

    std::map<std::string, std::vector<Quote>> quotes;  ///< Quotes keyed by symbol.
    std::string next_page_token;                       ///< Continuation token for pagination.
};

}  // namespace alpaca::markets
