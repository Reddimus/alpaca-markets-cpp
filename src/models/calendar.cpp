#include <alpaca/markets/calendar.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Date& out) {
    PARSE_STRING(out.close, "close");
    PARSE_STRING(out.date, "date");
    PARSE_STRING(out.open, "open");
    return Status();
}

}  // namespace json_detail

Status Date::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "calendar date", *this);
}

}  // namespace alpaca::markets
