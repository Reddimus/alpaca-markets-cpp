#include <alpaca/markets/order.hpp>

#include <cctype>
#include <string>
#include <string_view>

#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace {

constexpr int kMaxOrderLegDepth = 4;

Status parseOrderObject(const glz::generic_u64::object_t& node, Order& out, int depth) {
    PARSE_STRING(out.asset_class, "asset_class");
    PARSE_STRING(out.asset_id, "asset_id");
    PARSE_STRING(out.canceled_at, "canceled_at");
    PARSE_STRING(out.client_order_id, "client_order_id");
    PARSE_STRING(out.created_at, "created_at");
    PARSE_STRING(out.expired_at, "expired_at");
    PARSE_BOOL(out.extended_hours, "extended_hours");
    PARSE_STRING(out.failed_at, "failed_at");
    PARSE_STRING(out.filled_at, "filled_at");
    PARSE_STRING(out.filled_avg_price, "filled_avg_price");
    PARSE_STRING(out.filled_qty, "filled_qty");
    PARSE_STRING(out.id, "id");
    PARSE_STRING(out.limit_price, "limit_price");
    PARSE_STRING(out.order_class, "order_class");
    PARSE_STRING(out.position_intent, "position_intent");
    PARSE_STRING(out.qty, "qty");
    PARSE_STRING(out.notional, "notional");
    PARSE_STRING(out.replaced_by, "replaced_by");
    PARSE_STRING(out.replaces, "replaces");
    PARSE_STRING(out.side, "side");
    PARSE_STRING(out.source, "source");
    PARSE_STRING(out.status, "status");
    PARSE_STRING(out.stop_price, "stop_price");
    PARSE_STRING(out.trail_price, "trail_price");
    PARSE_STRING(out.trail_percent, "trail_percent");
    PARSE_STRING(out.hwm, "hwm");
    PARSE_STRING(out.submitted_at, "submitted_at");
    PARSE_STRING(out.symbol, "symbol");
    PARSE_STRING(out.time_in_force, "time_in_force");
    PARSE_STRING(out.type, "type");
    PARSE_STRING(out.updated_at, "updated_at");

    const glz::generic_u64::object_t::const_iterator legs_it = node.find("legs");
    if (legs_it != node.end()) {
        if (legs_it->second.is_boolean()) {
            out.legs = legs_it->second.get<bool>();
        } else if (legs_it->second.is_array()) {
            if (depth >= kMaxOrderLegDepth) {
                return {1, "Order legs nesting exceeds maximum depth"};
            }
            const glz::generic_u64::array_t& arr = legs_it->second.get_array();
            out.leg_orders.reserve(arr.size());
            for (const glz::generic_u64& elem : arr) {
                if (!elem.is_object()) {
                    return {1, "Deserialized valid JSON but it wasn't a order object"};
                }
                Order leg;
                if (Status s = parseOrderObject(elem.get_object(), leg, depth + 1); !s.ok()) {
                    return s;
                }
                out.leg_orders.push_back(std::move(leg));
            }
            out.legs = !out.leg_orders.empty();
        }
    }
    return Status();
}

}  // namespace

std::string orderDirectionToString(OrderDirection direction) {
    switch (direction) {
        case OrderDirection::Ascending:
            return "asc";
        case OrderDirection::Descending:
        default:
            return "desc";
    }
}

std::string orderSideToString(OrderSide side) {
    switch (side) {
        case OrderSide::Buy:
            return "buy";
        case OrderSide::Sell:
            return "sell";
        default:
            return "buy";
    }
}

std::string orderTypeToString(OrderType type) {
    switch (type) {
        case OrderType::Market:
            return "market";
        case OrderType::Limit:
            return "limit";
        case OrderType::Stop:
            return "stop";
        case OrderType::StopLimit:
            return "stop_limit";
        case OrderType::TrailingStop:
            return "trailing_stop";
        default:
            return "market";
    }
}

std::string orderTimeInForceToString(OrderTimeInForce tif) {
    switch (tif) {
        case OrderTimeInForce::Day:
            return "day";
        case OrderTimeInForce::GoodUntilCanceled:
            return "gtc";
        case OrderTimeInForce::OPG:
            return "opg";
        case OrderTimeInForce::CLS:
            return "cls";
        case OrderTimeInForce::ImmediateOrCancel:
            return "ioc";
        case OrderTimeInForce::FillOrKill:
            return "fok";
        default:
            return "day";
    }
}

std::string orderClassToString(OrderClass order_class) {
    switch (order_class) {
        case OrderClass::Simple:
            return "simple";
        case OrderClass::Bracket:
            return "bracket";
        case OrderClass::OneCancelsOther:
            return "oco";
        case OrderClass::OneTriggersOther:
            return "oto";
        case OrderClass::MultiLeg:
            return "mleg";
        default:
            return "simple";
    }
}

std::string positionIntentToString(PositionIntent intent) {
    switch (intent) {
        case PositionIntent::BuyToOpen:
            return "buy_to_open";
        case PositionIntent::BuyToClose:
            return "buy_to_close";
        case PositionIntent::SellToOpen:
            return "sell_to_open";
        case PositionIntent::SellToClose:
            return "sell_to_close";
        default:
            return "buy_to_open";
    }
}

bool isValidPositiveDecimal(std::string_view text) noexcept {
    if (text.empty() || text.size() > 64) {
        return false;
    }
    bool seen_dot = false;
    bool seen_digit = false;
    bool seen_nonzero = false;
    for (const char ch : text) {
        if (ch == '.') {
            if (seen_dot) {
                return false;
            }
            seen_dot = true;
            continue;
        }
        if (ch < '0' || ch > '9') {
            return false;
        }
        seen_digit = true;
        if (ch != '0') {
            seen_nonzero = true;
        }
    }
    return seen_digit && seen_nonzero;
}

Status validateOrderRequest(const OrderRequest& request) {
    if (request.symbol.empty()) {
        return {1, "Order request requires a non-empty symbol"};
    }
    const bool has_qty = !request.qty.empty();
    const bool has_notional = !request.notional.empty();
    if (has_qty == has_notional) {
        return {1, "Order request must specify exactly one of qty or notional"};
    }
    if (has_qty && !isValidPositiveDecimal(request.qty)) {
        return {1, "Order request qty must be a positive decimal string"};
    }
    if (has_notional && !isValidPositiveDecimal(request.notional)) {
        return {1, "Order request notional must be a positive decimal string"};
    }
    if (!request.limit_price.empty() && !isValidPositiveDecimal(request.limit_price)) {
        return {1, "Order request limit_price must be a positive decimal string"};
    }
    if (!request.stop_price.empty() && !isValidPositiveDecimal(request.stop_price)) {
        return {1, "Order request stop_price must be a positive decimal string"};
    }
    if (!request.trail_price.empty() && !isValidPositiveDecimal(request.trail_price)) {
        return {1, "Order request trail_price must be a positive decimal string"};
    }
    if (!request.trail_percent.empty() && !isValidPositiveDecimal(request.trail_percent)) {
        return {1, "Order request trail_percent must be a positive decimal string"};
    }
    if (!request.trail_price.empty() && !request.trail_percent.empty()) {
        return {1, "Order request cannot set both trail_price and trail_percent"};
    }
    if (request.client_order_id.size() > 128) {
        return {1, "Order request client_order_id exceeds 128 characters"};
    }
    if (request.order_class == OrderClass::Bracket &&
        (!request.take_profit.has_value() || !request.stop_loss.has_value())) {
        return {1, "Bracket orders require both take_profit and stop_loss legs"};
    }
    if (request.take_profit.has_value() && !request.take_profit->limitPrice.empty() &&
        !isValidPositiveDecimal(request.take_profit->limitPrice)) {
        return {1, "Order request take_profit.limit_price must be a positive decimal string"};
    }
    if (request.stop_loss.has_value()) {
        if (!request.stop_loss->stopPrice.empty() && !isValidPositiveDecimal(request.stop_loss->stopPrice)) {
            return {1, "Order request stop_loss.stop_price must be a positive decimal string"};
        }
        if (!request.stop_loss->limitPrice.empty() && !isValidPositiveDecimal(request.stop_loss->limitPrice)) {
            return {1, "Order request stop_loss.limit_price must be a positive decimal string"};
        }
    }
    return Status();
}

Expected<std::string> serializeOrderRequest(const OrderRequest& request) {
    if (Status validation = validateOrderRequest(request); !validation.ok()) {
        return std::unexpected<Status>(std::move(validation));
    }
    glz::generic_u64 body_obj = glz::generic_u64::object_t{};
    glz::generic_u64::object_t& obj = body_obj.get_object();
    obj["symbol"] = request.symbol;
    if (!request.qty.empty()) {
        obj["qty"] = request.qty;
    } else {
        obj["notional"] = request.notional;
    }
    obj["side"] = orderSideToString(request.side);
    obj["type"] = orderTypeToString(request.type);
    obj["time_in_force"] = orderTimeInForceToString(request.time_in_force);

    if (!request.limit_price.empty()) {
        obj["limit_price"] = request.limit_price;
    }
    if (!request.stop_price.empty()) {
        obj["stop_price"] = request.stop_price;
    }
    if (!request.trail_price.empty()) {
        obj["trail_price"] = request.trail_price;
    }
    if (!request.trail_percent.empty()) {
        obj["trail_percent"] = request.trail_percent;
    }
    if (request.extended_hours) {
        obj["extended_hours"] = true;
    }
    if (!request.client_order_id.empty()) {
        obj["client_order_id"] = request.client_order_id;
    }
    if (request.order_class != OrderClass::Simple) {
        obj["order_class"] = orderClassToString(request.order_class);
    }
    if (request.position_intent.has_value()) {
        obj["position_intent"] = positionIntentToString(*request.position_intent);
    }
    if (request.take_profit.has_value()) {
        glz::generic_u64 tp = glz::generic_u64::object_t{};
        if (!request.take_profit->limitPrice.empty()) {
            tp.get_object()["limit_price"] = request.take_profit->limitPrice;
        }
        obj["take_profit"] = std::move(tp);
    }
    if (request.stop_loss.has_value()) {
        glz::generic_u64 sl = glz::generic_u64::object_t{};
        glz::generic_u64::object_t& sl_obj = sl.get_object();
        if (!request.stop_loss->limitPrice.empty()) {
            sl_obj["limit_price"] = request.stop_loss->limitPrice;
        }
        if (!request.stop_loss->stopPrice.empty()) {
            sl_obj["stop_price"] = request.stop_loss->stopPrice;
        }
        obj["stop_loss"] = std::move(sl);
    }

    std::string body;
    if (glz::error_ctx ec = glz::write_json(body_obj, body); ec) {
        return std::unexpected<Status>(Status(1, "Failed to serialize order request"));
    }
    return body;
}

Expected<std::string> serializeReplaceOrderRequest(const ReplaceOrderRequest& request) {
    glz::generic_u64 body_obj = glz::generic_u64::object_t{};
    glz::generic_u64::object_t& obj = body_obj.get_object();
    if (!request.qty.empty()) {
        if (!isValidPositiveDecimal(request.qty)) {
            return std::unexpected<Status>(Status(1, "Replace order qty must be a positive decimal string"));
        }
        obj["qty"] = request.qty;
    }
    if (request.time_in_force.has_value()) {
        obj["time_in_force"] = orderTimeInForceToString(*request.time_in_force);
    }
    if (!request.limit_price.empty()) {
        if (!isValidPositiveDecimal(request.limit_price)) {
            return std::unexpected<Status>(Status(1, "Replace order limit_price must be a positive decimal string"));
        }
        obj["limit_price"] = request.limit_price;
    }
    if (!request.stop_price.empty()) {
        if (!isValidPositiveDecimal(request.stop_price)) {
            return std::unexpected<Status>(Status(1, "Replace order stop_price must be a positive decimal string"));
        }
        obj["stop_price"] = request.stop_price;
    }
    if (!request.trail.empty()) {
        if (!isValidPositiveDecimal(request.trail)) {
            return std::unexpected<Status>(Status(1, "Replace order trail must be a positive decimal string"));
        }
        obj["trail"] = request.trail;
    }
    if (!request.client_order_id.empty()) {
        if (request.client_order_id.size() > 128) {
            return std::unexpected<Status>(Status(1, "Replace order client_order_id exceeds 128 characters"));
        }
        obj["client_order_id"] = request.client_order_id;
    }
    if (obj.empty()) {
        return std::unexpected<Status>(Status(1, "Replace order request must specify at least one field"));
    }
    std::string body;
    if (glz::error_ctx ec = glz::write_json(body_obj, body); ec) {
        return std::unexpected<Status>(Status(1, "Failed to serialize replace order request"));
    }
    return body;
}

namespace json_detail {

Status parseObject(const glz::generic_u64::object_t& node, Order& out) {
    return parseOrderObject(node, out, 0);
}

}  // namespace json_detail

Status Order::fromJSON(const std::string& json) {
    return json_detail::parseJsonString(json, "order", *this);
}

}  // namespace alpaca::markets
