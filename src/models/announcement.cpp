#include <alpaca/markets/announcement.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

std::string announcementTypeToString(AnnouncementType type) {
    switch (type) {
        case AnnouncementType::Dividend:
            return "dividend";
        case AnnouncementType::Merger:
            return "merger";
        case AnnouncementType::Spinoff:
            return "spinoff";
        case AnnouncementType::Split:
            return "split";
        default:
            return "dividend";
    }
}

std::string announcementDateTypeToString(AnnouncementDateType type) {
    switch (type) {
        case AnnouncementDateType::DeclarationDate:
            return "declaration_date";
        case AnnouncementDateType::RecordDate:
            return "record_date";
        case AnnouncementDateType::ExDate:
            return "ex_date";
        case AnnouncementDateType::PayableDate:
            return "payable_date";
        default:
            return "declaration_date";
    }
}

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Announcement& out) {
    PARSE_STRING(out.id, "id");
    PARSE_STRING(out.corporate_actions_id, "corporate_actions_id");
    PARSE_STRING(out.ca_type, "ca_type");
    PARSE_STRING(out.ca_sub_type, "ca_sub_type");
    PARSE_STRING(out.initiating_symbol, "initiating_symbol");
    PARSE_STRING(out.initiating_original_cusip, "initiating_original_cusip");
    PARSE_STRING(out.target_symbol, "target_symbol");
    PARSE_STRING(out.target_original_cusip, "target_original_cusip");
    PARSE_STRING(out.declaration_date, "declaration_date");
    PARSE_STRING(out.expiration_date, "expiration_date");
    PARSE_STRING(out.record_date, "record_date");
    PARSE_STRING(out.payable_date, "payable_date");
    PARSE_STRING(out.cash, "cash");
    PARSE_STRING(out.old_rate, "old_rate");
    PARSE_STRING(out.new_rate, "new_rate");
    return Status();
}

}  // namespace json_detail

Status Announcement::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "announcement", *this);
}

}  // namespace alpaca::markets
