#include <alpaca/markets/clock.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Clock& out) {
    PARSE_BOOL(out.is_open, "is_open");
    PARSE_STRING(out.next_close, "next_close");
    PARSE_STRING(out.next_open, "next_open");
    PARSE_STRING(out.timestamp, "timestamp");
    return Status();
}

}  // namespace json_detail

Status Clock::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "clock", *this);
}

}  // namespace alpaca::markets
