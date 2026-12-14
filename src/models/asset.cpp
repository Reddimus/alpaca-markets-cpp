#include <alpaca/markets/asset.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

std::string assetClassToString(AssetClass asset_class) {
    switch (asset_class) {
        case AssetClass::USEquity:
            return "us_equity";
        case AssetClass::Crypto:
            return "crypto";
        default:
            return "us_equity";
    }
}

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Asset& out) {
    PARSE_STRING(out.asset_class, "class");
    PARSE_BOOL(out.easy_to_borrow, "easy_to_borrow");
    PARSE_STRING(out.exchange, "exchange");
    PARSE_STRING(out.id, "id");
    PARSE_BOOL(out.marginable, "marginable");
    PARSE_BOOL(out.shortable, "shortable");
    PARSE_STRING(out.status, "status");
    PARSE_STRING(out.symbol, "symbol");
    PARSE_BOOL(out.tradable, "tradable");
    PARSE_BOOL(out.fractionable, "fractionable");
    PARSE_STRING(out.name, "name");
    PARSE_UINT(out.maintenance_margin_requirement, "maintenance_margin_requirement");
    return Status();
}

}  // namespace json_detail

Status Asset::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "asset", *this);
}

}  // namespace alpaca::markets
