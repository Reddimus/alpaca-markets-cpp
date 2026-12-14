#include <alpaca/markets/news.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, News& out) {
    PARSE_UINT64(out.id, "id");
    PARSE_STRING(out.headline, "headline");
    PARSE_STRING(out.author, "author");
    PARSE_STRING(out.created_at, "created_at");
    PARSE_STRING(out.updated_at, "updated_at");
    PARSE_STRING(out.summary, "summary");
    PARSE_STRING(out.content, "content");
    PARSE_STRING(out.url, "url");
    PARSE_STRING(out.source, "source");
    PARSE_VECTOR_STRINGS(out.symbols, "symbols");

    const glz::generic_u64::object_t::const_iterator images_it = node.find("images");
    if (images_it != node.end() && images_it->second.is_array()) {
        const glz::generic_u64::array_t& arr = images_it->second.get_array();
        out.images.reserve(arr.size());
        for (const glz::generic_u64& item : arr) {
            if (!item.is_object()) {
                continue;
            }
            const glz::generic_u64::object_t& img_obj = item.get_object();
            NewsImage img;
            obj_get_string(img_obj, "size", img.size);
            obj_get_string(img_obj, "url", img.url);
            out.images.push_back(std::move(img));
        }
    }
    return Status();
}

Status parseObject(const glz::generic_u64::object_t& node, NewsArticles& out) {
    if (Status s = parseArrayField(node, "news", "news", out.news); !s.ok()) {
        return s;
    }
    PARSE_STRING(out.next_page_token, "next_page_token");
    return Status();
}

}  // namespace json_detail

Status News::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "news", *this);
}

Status NewsArticles::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "news articles", *this);
}

}  // namespace alpaca::markets
