#include <alpaca/markets/watchlist.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Watchlist& out) {
    PARSE_STRING(out.account_id, "account_id");
    PARSE_STRING(out.created_at, "created_at");
    PARSE_STRING(out.id, "id");
    PARSE_STRING(out.name, "name");
    PARSE_STRING(out.updated_at, "updated_at");
    return parseArrayField(node, "assets", "asset", out.assets);
}

}  // namespace json_detail

Status Watchlist::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "watchlist", *this);
}

}  // namespace alpaca::markets
