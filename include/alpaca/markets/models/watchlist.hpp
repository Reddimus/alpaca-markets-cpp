#pragma once

#include <alpaca/markets/models/asset.hpp>
#include <alpaca/markets/models/status.hpp>

#include <string>
#include <vector>

namespace alpaca::markets {

/// User-defined symbol watchlist from `/v2/watchlists`.
class Watchlist {
public:
    /// Deserialize a JSON object into this Watchlist.
    Status fromJSON(const std::string& json);

    std::string account_id;     ///< Owning account UUID.
    std::vector<Asset> assets;  ///< Assets included in this watchlist.
    std::string created_at;     ///< Creation timestamp (RFC3339).
    std::string id;             ///< Watchlist UUID.
    std::string name;           ///< Watchlist display name.
    std::string updated_at;     ///< Last update timestamp (RFC3339).
};

}  // namespace alpaca::markets
