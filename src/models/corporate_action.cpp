#include <alpaca/markets/corporate_action.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, CorporateAction& out) {
    PARSE_STRING(out.id, "id");
    PARSE_STRING(out.corporate_action_type, "ca_type");
    PARSE_STRING(out.symbol, "symbol");
    PARSE_STRING(out.new_symbol, "new_symbol");
    PARSE_STRING(out.description, "description");
    PARSE_STRING(out.process_date, "process_date");
    PARSE_STRING(out.ex_date, "ex_date");
    PARSE_STRING(out.record_date, "record_date");
    PARSE_STRING(out.payable_date, "payable_date");
    PARSE_DOUBLE(out.old_rate, "old_rate");
    PARSE_DOUBLE(out.new_rate, "new_rate");
    PARSE_DOUBLE(out.rate, "rate");
    PARSE_DOUBLE(out.cash, "cash");
    PARSE_STRING(out.created_at, "created_at");
    PARSE_STRING(out.updated_at, "updated_at");
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, CorporateActions& out) {
    if (Status s = parseArrayField(node, "corporate_actions", "corporate action", out.corporate_actions); !s.ok()) {
        return s;
    }
    PARSE_STRING(out.next_page_token, "next_page_token");
    return Status();
}

}  // namespace json_detail

Status CorporateAction::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "corporate action", *this);
}

Status CorporateActions::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "corporate actions", *this);
}

}  // namespace alpaca::markets
