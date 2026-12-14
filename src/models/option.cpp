#include <alpaca/markets/option.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

std::string optionTypeToString(OptionType type) {
    switch (type) {
        case OptionType::Call:
            return "call";
        case OptionType::Put:
            return "put";
        default:
            return "call";
    }
}

OptionType stringToOptionType(const std::string& s) {
    if (s == "put") {
        return OptionType::Put;
    }
    return OptionType::Call;
}

std::string optionStyleToString(OptionStyle style) {
    switch (style) {
        case OptionStyle::American:
            return "american";
        case OptionStyle::European:
            return "european";
        default:
            return "american";
    }
}

OptionStyle stringToOptionStyle(const std::string& s) {
    if (s == "european") {
        return OptionStyle::European;
    }
    return OptionStyle::American;
}

std::string optionStatusToString(OptionStatus status) {
    switch (status) {
        case OptionStatus::Active:
            return "active";
        case OptionStatus::Inactive:
            return "inactive";
        default:
            return "active";
    }
}

OptionStatus stringToOptionStatus(const std::string& s) {
    if (s == "inactive") {
        return OptionStatus::Inactive;
    }
    return OptionStatus::Active;
}

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, OptionContract& out) {
    PARSE_STRING(out.id, "id");
    PARSE_STRING(out.symbol, "symbol");
    PARSE_STRING(out.name, "name");
    PARSE_BOOL(out.tradable, "tradable");
    PARSE_STRING(out.underlying_symbol, "underlying_symbol");
    PARSE_STRING(out.underlying_asset_id, "underlying_asset_id");
    PARSE_STRING(out.strike_price, "strike_price");
    PARSE_STRING(out.size, "size");
    PARSE_STRING(out.expiration_date, "expiration_date");
    PARSE_STRING(out.open_interest, "open_interest");
    PARSE_STRING(out.open_interest_date, "open_interest_date");
    PARSE_STRING(out.close_price, "close_price");
    PARSE_STRING(out.close_price_date, "close_price_date");

    std::string field;
    if (obj_get_string(node, "status", field)) {
        out.status = stringToOptionStatus(field);
    }
    if (obj_get_string(node, "type", field)) {
        out.type = stringToOptionType(field);
    }
    if (obj_get_string(node, "style", field)) {
        out.style = stringToOptionStyle(field);
    }

    const glz::generic_u64::object_t::const_iterator del_it = node.find("deliverables");
    if (del_it != node.end() && del_it->second.is_array()) {
        const glz::generic_u64::array_t& arr = del_it->second.get_array();
        out.deliverables.reserve(arr.size());
        for (const glz::generic_u64& item : arr) {
            if (!item.is_object()) {
                continue;
            }
            const glz::generic_u64::object_t& item_obj = item.get_object();
            Deliverable del;
            obj_get_string(item_obj, "type", del.type);
            obj_get_string(item_obj, "symbol", del.symbol);
            obj_get_string(item_obj, "asset_id", del.asset_id);
            obj_get_string(item_obj, "amount", del.amount);
            obj_get_string(item_obj, "allocation_percentage", del.allocation_percentage);
            obj_get_string(item_obj, "settlement_type", del.settlement_type);
            obj_get_string(item_obj, "settlement_method", del.settlement_method);
            obj_get_bool(item_obj, "delayed_settlement", del.delayed_settlement);
            out.deliverables.push_back(std::move(del));
        }
    }
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, OptionContracts& out) {
    if (Status s = parseArrayField(node, "option_contracts", "option contract", out.option_contracts); !s.ok()) {
        return s;
    }
    PARSE_STRING(out.next_page_token, "next_page_token");
    return Status();
}

}  // namespace json_detail

Status OptionContract::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "option contract", *this);
}

Status OptionContracts::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "option contracts", *this);
}

}  // namespace alpaca::markets
