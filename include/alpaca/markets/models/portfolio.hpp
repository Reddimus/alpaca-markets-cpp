#pragma once

#include <alpaca/markets/models/status.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace alpaca::markets {

/// Portfolio equity and profit/loss time series from `/v2/account/portfolio/history`.
class PortfolioHistory {
public:
    /// Deserialize a JSON object into this PortfolioHistory.
    Status fromJSON(const std::string& json);

    double base_value = 0.0;              ///< Baseline equity value for the period.
    std::vector<double> equity;           ///< Equity values aligned with `timestamp` (NaN for JSON nulls).
    std::vector<double> profit_loss;      ///< Dollar P&L aligned with `timestamp`.
    std::vector<double> profit_loss_pct;  ///< Percentage P&L aligned with `timestamp`.
    std::string timeframe;                ///< Resolution string (`1Min`, `1H`, `1D`, etc.).
    std::vector<uint64_t> timestamp;      ///< UNIX epoch timestamps in seconds.
};

}  // namespace alpaca::markets
