#pragma once

#include <alpaca/markets/models/status.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace alpaca::markets {

/// Single opening or closing auction print.
class Auction {
public:
    /// Deserialize a JSON object into this Auction.
    Status fromJSON(const std::string& json);

    std::string timestamp;  ///< RFC3339 timestamp (`"t"`).
    double price = 0.0;     ///< Auction clearing price (`"p"`).
    uint64_t size = 0;      ///< Auction share volume (`"s"`).
    std::string exchange;   ///< Exchange code (`"x"`).
    std::string condition;  ///< Auction condition code (`"c"`).
};

/// Daily auction entries for one symbol.
class SymbolAuctions {
public:
    /// Deserialize a JSON object into this SymbolAuctions.
    Status fromJSON(const std::string& json);

    std::vector<Auction> daily_auctions;  ///< Daily auction prints (`"d"`).
};

/// Multi-symbol paginated auction response.
class Auctions {
public:
    /// Deserialize a JSON object into this Auctions envelope.
    Status fromJSON(const std::string& json);

    std::map<std::string, SymbolAuctions> auctions;  ///< Auctions keyed by symbol.
    std::string next_page_token;                     ///< Continuation token for pagination.
};

}  // namespace alpaca::markets
