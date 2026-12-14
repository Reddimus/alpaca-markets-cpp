#pragma once

#include <alpaca/markets/models/status.hpp>

#include <string>
#include <vector>

namespace alpaca::markets {

/// Option contract right (call or put).
enum class OptionType {
    Call,  ///< Call option.
    Put,   ///< Put option.
};

/// Option exercise style.
enum class OptionStyle {
    American,  ///< Exercisable any time through expiration.
    European,  ///< Exercisable only at expiration.
};

/// Option contract lifecycle status.
enum class OptionStatus {
    Active,    ///< Active contract.
    Inactive,  ///< Expired or inactive contract.
};

/// Underlying deliverable specification for an option contract.
struct Deliverable {
    std::string type;                   ///< Deliverable type (`"cash"` or `"equity"`).
    std::string symbol;                 ///< Underlying ticker symbol.
    std::string asset_id;               ///< Underlying asset UUID.
    std::string amount;                 ///< Deliverable quantity or cash amount.
    std::string allocation_percentage;  ///< Allocation percentage string.
    std::string settlement_type;        ///< Settlement timing (`T+1`, `T+2`, etc.).
    std::string settlement_method;      ///< Settlement method (`BTOB`, `CADF`, etc.).
    bool delayed_settlement = false;    ///< Whether settlement is delayed.
};

/// Option contract metadata from `/v2/options/contracts`.
class OptionContract {
public:
    /// Deserialize a JSON object into this OptionContract.
    Status fromJSON(const std::string& json);

    std::string id;                              ///< Contract UUID.
    std::string symbol;                          ///< OCC contract symbol.
    std::string name;                            ///< Human-readable contract description.
    OptionStatus status = OptionStatus::Active;  ///< Active or inactive status.
    bool tradable = false;                       ///< Whether tradable on Alpaca.
    std::string underlying_symbol;               ///< Underlying ticker symbol.
    std::string underlying_asset_id;             ///< Underlying asset UUID.
    OptionType type = OptionType::Call;          ///< Call or put right.
    OptionStyle style = OptionStyle::American;   ///< American or European exercise style.
    std::string strike_price;                    ///< Strike price decimal string.
    std::string size;                            ///< Contract multiplier (typically `"100"`).
    std::string expiration_date;                 ///< Expiration date (`YYYY-MM-DD`).
    std::string open_interest;                   ///< Reported open interest string.
    std::string open_interest_date;              ///< Date of open interest snapshot.
    std::string close_price;                     ///< Prior close price string.
    std::string close_price_date;                ///< Date of prior close price.
    std::vector<Deliverable> deliverables;       ///< Contract deliverables list.
};

/// Paginated option contracts envelope.
class OptionContracts {
public:
    /// Deserialize a JSON object into this OptionContracts envelope.
    Status fromJSON(const std::string& json);

    std::vector<OptionContract> option_contracts;  ///< Contracts in this page.
    std::string next_page_token;                   ///< Continuation token for pagination.
};

/// Convert an OptionType enum to `"call"` or `"put"`.
std::string optionTypeToString(OptionType type);
/// Parse `"call"` or `"put"` into an OptionType enum.
OptionType stringToOptionType(const std::string& s);
/// Convert an OptionStyle enum to `"american"` or `"european"`.
std::string optionStyleToString(OptionStyle style);
/// Parse `"american"` or `"european"` into an OptionStyle enum.
OptionStyle stringToOptionStyle(const std::string& s);
/// Convert an OptionStatus enum to `"active"` or `"inactive"`.
std::string optionStatusToString(OptionStatus status);
/// Parse `"active"` or `"inactive"` into an OptionStatus enum.
OptionStatus stringToOptionStatus(const std::string& s);

}  // namespace alpaca::markets
