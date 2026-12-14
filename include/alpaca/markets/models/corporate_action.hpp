#pragma once

#include <alpaca/markets/models/status.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace alpaca::markets {

/// Market Data v1beta1 corporate action event (splits, dividends, mergers, name changes).
class CorporateAction {
public:
    /// Deserialize a JSON object into this CorporateAction.
    Status fromJSON(const std::string& json);

    std::string id;                     ///< Corporate action UUID.
    std::string corporate_action_type;  ///< Corporate action type (`"ca_type"`).
    std::string symbol;                 ///< Affected ticker symbol.
    std::string new_symbol;             ///< Replacement symbol for symbol changes.
    std::string description;            ///< Human-readable description.
    std::string process_date;           ///< Processing date (`YYYY-MM-DD`).
    std::string ex_date;                ///< Ex-date (`YYYY-MM-DD`).
    std::string record_date;            ///< Record date (`YYYY-MM-DD`).
    std::string payable_date;           ///< Payable date (`YYYY-MM-DD`).
    double old_rate = 0.0;              ///< Pre-split share factor.
    double new_rate = 0.0;              ///< Post-split share factor.
    double rate = 0.0;                  ///< Dividend or split ratio.
    double cash = 0.0;                  ///< Cash payout amount.
    std::string created_at;             ///< Creation timestamp (RFC3339).
    std::string updated_at;             ///< Last update timestamp (RFC3339).
};

/// Paginated Market Data v1beta1 corporate actions envelope.
class CorporateActions {
public:
    /// Deserialize a JSON object into this CorporateActions envelope.
    Status fromJSON(const std::string& json);

    std::vector<CorporateAction> corporate_actions;  ///< Corporate action records.
    std::string next_page_token;                     ///< Continuation token for pagination.
};

}  // namespace alpaca::markets
