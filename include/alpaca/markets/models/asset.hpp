#pragma once

#include <alpaca/markets/models/status.hpp>

#include <string>

namespace alpaca::markets {

/// Asset class filter values.
enum class AssetClass {
    USEquity,  ///< US equities (`us_equity`).
    Crypto,    ///< Cryptocurrencies (`crypto`).
};

/// Convert an AssetClass to its API query string.
std::string assetClassToString(AssetClass asset_class);

/// Tradable or reference security record from `/v2/assets`.
class Asset {
public:
    /// Deserialize a JSON object into this Asset.
    Status fromJSON(const std::string& json);

    std::string asset_class;                          ///< Asset class string (`"class"`).
    bool easy_to_borrow = false;                      ///< Whether easy to borrow for shorting.
    std::string exchange;                             ///< Primary listing exchange.
    std::string id;                                   ///< Asset UUID.
    bool marginable = false;                          ///< Whether marginable.
    bool shortable = false;                           ///< Whether shortable.
    std::string status;                               ///< Asset status (`active` or `inactive`).
    std::string symbol;                               ///< Ticker symbol or crypto pair.
    bool tradable = false;                            ///< Whether tradable on Alpaca.
    bool fractionable = false;                        ///< Whether fractional shares are supported.
    std::string name;                                 ///< Official security name.
    unsigned int maintenance_margin_requirement = 0;  ///< Maintenance margin percentage.
};

}  // namespace alpaca::markets
