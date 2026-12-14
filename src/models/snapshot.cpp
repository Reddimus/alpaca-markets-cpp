#include <alpaca/markets/snapshot.hpp>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Snapshot& out) {
    if (Status s = parseNestedObject(node, "latestTrade", "trade", out.latest_trade); !s.ok()) {
        return s;
    }
    if (Status s = parseNestedObject(node, "latestQuote", "quote", out.latest_quote); !s.ok()) {
        return s;
    }
    if (Status s = parseNestedObject(node, "minuteBar", "bar", out.minute_bar); !s.ok()) {
        return s;
    }
    if (Status s = parseNestedObject(node, "dailyBar", "bar", out.daily_bar); !s.ok()) {
        return s;
    }
    return parseNestedObject(node, "prevDailyBar", "bar", out.prev_daily_bar);
}

Status parseObject(const glz::generic_u64::object_t& node, Snapshots& out) {
    return parseObjectMap(node, "snapshots", "snapshot", out.snapshots);
}

}  // namespace json_detail

Status Snapshot::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "snapshot", *this);
}

Status Snapshots::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "snapshots", *this);
}

}  // namespace alpaca::markets
