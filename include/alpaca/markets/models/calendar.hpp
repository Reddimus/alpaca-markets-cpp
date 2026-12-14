#pragma once

#include <alpaca/markets/models/status.hpp>

#include <string>

namespace alpaca::markets {

/// Single market calendar trading day from `/v2/calendar`.
class Date {
public:
    /// Deserialize a JSON object into this Date.
    Status fromJSON(const std::string& json);

    std::string close;  ///< Market close time (`HH:MM`).
    std::string date;   ///< Calendar date (`YYYY-MM-DD`).
    std::string open;   ///< Market open time (`HH:MM`).
};

}  // namespace alpaca::markets
