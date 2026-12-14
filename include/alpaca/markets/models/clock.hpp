#pragma once

#include <alpaca/markets/models/status.hpp>

#include <string>

namespace alpaca::markets {

/// Current US equity market open/closed clock from `/v2/clock`.
class Clock {
public:
    /// Deserialize a JSON object into this Clock.
    Status fromJSON(const std::string& json);

    bool is_open = false;    ///< Whether the market is currently open.
    std::string next_close;  ///< Next market close timestamp (RFC3339).
    std::string next_open;   ///< Next market open timestamp (RFC3339).
    std::string timestamp;   ///< Current server timestamp (RFC3339).
};

}  // namespace alpaca::markets
