#include <alpaca/markets/multi_quote.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, MultiQuotes& out) {
    if (Status s = parseSymbolVectorMap(node, "quotes", "quote", out.quotes); !s.ok()) {
        return s;
    }
    PARSE_STRING(out.next_page_token, "next_page_token");
    return Status();
}

}  // namespace json_detail

Status MultiQuotes::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "multi quotes", *this);
}

}  // namespace alpaca::markets
