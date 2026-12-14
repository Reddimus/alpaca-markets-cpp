#pragma once

#include <alpaca/markets/models/status.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace alpaca::markets {

/**
 * @brief Chronological sort direction when listing orders.
 */
enum class OrderDirection {
    /// Oldest orders first.
    Ascending,
    /// Newest orders first.
    Descending,
};

/// Convert an OrderDirection to its API query string (`asc` or `desc`).
std::string orderDirectionToString(OrderDirection direction);

/**
 * @brief Order side (buy or sell).
 */
enum class OrderSide {
    /// Buy order.
    Buy,
    /// Sell order.
    Sell,
};

/// Convert an OrderSide to its API string (`buy` or `sell`).
std::string orderSideToString(OrderSide side);

/**
 * @brief Supported Alpaca Trading v2 order types.
 */
enum class OrderType {
    /// Execute immediately at the current market price.
    Market,
    /// Execute at the specified limit price or better.
    Limit,
    /// Trigger a market order once the stop price is reached.
    Stop,
    /// Trigger a limit order once the stop price is reached.
    StopLimit,
    /// Dynamic stop price that trails the high/low water mark.
    TrailingStop,
};

/// Convert an OrderType to its API string.
std::string orderTypeToString(OrderType type);

/**
 * @brief Alpaca Time-In-Force designations.
 */
enum class OrderTimeInForce {
    /// Valid for the regular trading day.
    Day,
    /// Remains active until filled or canceled (required for crypto).
    GoodUntilCanceled,
    /// Market/limit on open.
    OPG,
    /// Market/limit on close.
    CLS,
    /// Fill immediately (partially or fully) and cancel the remainder.
    ImmediateOrCancel,
    /// Fill completely immediately or cancel entirely.
    FillOrKill,
};

/// Convert an OrderTimeInForce to its API string.
std::string orderTimeInForceToString(OrderTimeInForce tif);

/**
 * @brief Order class controlling single-leg vs multi-leg execution.
 */
enum class OrderClass {
    /// Single standalone order.
    Simple,
    /// Entry order with both take-profit and stop-loss exit legs.
    Bracket,
    /// Two exit legs where filling one cancels the other.
    OneCancelsOther,
    /// Entry order that triggers a single attached exit leg.
    OneTriggersOther,
    /// Multi-leg options order.
    MultiLeg,
};

/// Convert an OrderClass to its API string.
std::string orderClassToString(OrderClass order_class);

/**
 * @brief Position intent for options orders.
 */
enum class PositionIntent {
    /// Open a long position.
    BuyToOpen,
    /// Close an existing short position.
    BuyToClose,
    /// Open a short position.
    SellToOpen,
    /// Close an existing long position.
    SellToClose,
};

/// Convert a PositionIntent to its API string.
std::string positionIntentToString(PositionIntent intent);

/**
 * @brief Parameters for the take-profit leg of bracket, OTO, or OCO orders.
 */
struct TakeProfitParams {
    /// Limit price for taking profit.
    std::string limitPrice;
};

/**
 * @brief Parameters for the stop-loss leg of bracket, OTO, or OCO orders.
 */
struct StopLossParams {
    /// Trigger stop price.
    std::string stopPrice;
    /// Optional limit price turning the stop-loss leg into a stop-limit order.
    std::string limitPrice;
};

/**
 * @brief Structured Trading v2 order submission payload supporting whole, fractional,
 * notional (`$1.00`), crypto, trailing-stop, and bracket/OTO/OCO orders.
 */
struct OrderRequest {
    /// Ticker symbol or crypto pair (for example `"AAPL"` or `"BTC/USD"`).
    std::string symbol;
    /// Share or coin quantity as a decimal string (mutually exclusive with `notional`).
    std::string qty;
    /// Dollar notional amount as a decimal string such as `"1.00"` (mutually exclusive with `qty`).
    std::string notional;
    /// Buy or sell side.
    OrderSide side = OrderSide::Buy;
    /// Market, limit, stop, stop-limit, or trailing-stop type.
    OrderType type = OrderType::Market;
    /// Time-in-force policy.
    OrderTimeInForce time_in_force = OrderTimeInForce::Day;
    /// Limit price for limit or stop-limit orders.
    std::string limit_price;
    /// Stop trigger price for stop or stop-limit orders.
    std::string stop_price;
    /// Dollar trail offset for trailing-stop orders.
    std::string trail_price;
    /// Percentage trail offset for trailing-stop orders.
    std::string trail_percent;
    /// Allow execution during pre-market and after-hours sessions.
    bool extended_hours = false;
    /// Optional caller-supplied idempotency identifier (max 128 characters).
    std::string client_order_id;
    /// Simple, bracket, OCO, OTO, or multi-leg order class.
    OrderClass order_class = OrderClass::Simple;
    /// Optional take-profit leg parameters.
    std::optional<TakeProfitParams> take_profit;
    /// Optional stop-loss leg parameters.
    std::optional<StopLossParams> stop_loss;
    /// Optional position intent for options orders.
    std::optional<PositionIntent> position_intent;

    /**
     * @brief Build a dollar-notional order (supports fractional `$1.00` equities and crypto).
     * @param sym Ticker symbol or crypto pair.
     * @param notional_usd Positive decimal dollar string (for example `"1.00"`).
     * @param order_side Buy or sell.
     * @param tif Time-in-force (use `GoodUntilCanceled` or `ImmediateOrCancel` for crypto).
     * @param client_id Optional caller-defined client order ID.
     */
    [[nodiscard]] static OrderRequest notionalOrder(std::string sym, std::string notional_usd,
                                                    OrderSide order_side = OrderSide::Buy,
                                                    OrderTimeInForce tif = OrderTimeInForce::Day,
                                                    std::string client_id = "") {
        OrderRequest req;
        req.symbol = std::move(sym);
        req.notional = std::move(notional_usd);
        req.side = order_side;
        req.type = OrderType::Market;
        req.time_in_force = tif;
        req.client_order_id = std::move(client_id);
        return req;
    }

    /**
     * @brief Build a fractional or whole quantity order (equities or crypto).
     * @param sym Ticker symbol or crypto pair.
     * @param quantity Positive decimal quantity string (for example `"0.25"` or `"10"`).
     * @param order_side Buy or sell.
     * @param order_type Order type.
     * @param tif Time-in-force.
     * @param limit Optional limit price.
     * @param client_id Optional caller-defined client order ID.
     */
    [[nodiscard]] static OrderRequest fractionalOrder(std::string sym, std::string quantity,
                                                      OrderSide order_side = OrderSide::Buy,
                                                      OrderType order_type = OrderType::Market,
                                                      OrderTimeInForce tif = OrderTimeInForce::Day,
                                                      std::string limit = "", std::string client_id = "") {
        OrderRequest req;
        req.symbol = std::move(sym);
        req.qty = std::move(quantity);
        req.side = order_side;
        req.type = order_type;
        req.time_in_force = tif;
        req.limit_price = std::move(limit);
        req.client_order_id = std::move(client_id);
        return req;
    }

    /**
     * @brief Build a GTC crypto notional order (for example `$10.00` of `"BTC/USD"`).
     * @param pair Crypto pair such as `"BTC/USD"`.
     * @param notional_usd Positive decimal dollar string.
     * @param order_side Buy or sell.
     * @param client_id Optional caller-defined client order ID.
     */
    [[nodiscard]] static OrderRequest cryptoNotionalOrder(std::string pair, std::string notional_usd,
                                                          OrderSide order_side = OrderSide::Buy,
                                                          std::string client_id = "") {
        return notionalOrder(std::move(pair), std::move(notional_usd), order_side, OrderTimeInForce::GoodUntilCanceled,
                             std::move(client_id));
    }
};

/**
 * @brief Parameters for replacing an existing open order (`PATCH /v2/orders/{id}`).
 */
struct ReplaceOrderRequest {
    /// Updated share or fractional quantity as a decimal string (optional).
    std::string qty;
    /// Optional updated time-in-force.
    std::optional<OrderTimeInForce> time_in_force;
    /// Optional updated limit price.
    std::string limit_price;
    /// Optional updated stop price.
    std::string stop_price;
    /// Optional updated trail price or percent (`trail` field in Trading v2).
    std::string trail;
    /// Optional replacement client order ID.
    std::string client_order_id;
};

/**
 * @brief Validate a positive unsigned decimal string (digits with at most one decimal point and value > 0).
 * @param text Decimal string to validate.
 * @return True if `text` is a syntactically valid strictly positive decimal number.
 */
[[nodiscard]] bool isValidPositiveDecimal(std::string_view text) noexcept;

/**
 * @brief Validate an OrderRequest before transmission.
 * @param request Order submission request.
 * @return `Status()` on success or an error describing the invalid field.
 */
[[nodiscard]] Status validateOrderRequest(const OrderRequest& request);

/**
 * @brief Validate and serialize an OrderRequest into a Trading v2 JSON body.
 * @param request Order submission request.
 * @return Serialized JSON body or a validation error Status.
 */
[[nodiscard]] Expected<std::string> serializeOrderRequest(const OrderRequest& request);

/**
 * @brief Validate and serialize a ReplaceOrderRequest into a Trading v2 PATCH JSON body.
 * @param request Order replacement parameters.
 * @return Serialized JSON body or a validation error Status.
 */
[[nodiscard]] Expected<std::string> serializeReplaceOrderRequest(const ReplaceOrderRequest& request);

/**
 * @brief A type representing an Alpaca order.
 */
class Order {
public:
    /**
     * @brief Deserialize JSON into this Order object.
     * @param json Complete JSON object string.
     * @return Status indicating success or parse failure.
     */
    Status fromJSON(const std::string& json);

    /// Asset class string (for example `"us_equity"` or `"crypto"`).
    std::string asset_class;
    /// Underlying asset UUID.
    std::string asset_id;
    /// Cancellation timestamp (RFC3339).
    std::string canceled_at;
    /// Caller-supplied or server-assigned client order ID.
    std::string client_order_id;
    /// Creation timestamp (RFC3339).
    std::string created_at;
    /// Expiration timestamp (RFC3339).
    std::string expired_at;
    /// Whether the order is eligible for extended-hours trading.
    bool extended_hours = false;
    /// Failure timestamp (RFC3339).
    std::string failed_at;
    /// Fill timestamp (RFC3339).
    std::string filled_at;
    /// Average fill price as a decimal string.
    std::string filled_avg_price;
    /// Filled quantity as a decimal string.
    std::string filled_qty;
    /// Alpaca order UUID.
    std::string id;
    /// Whether nested child legs are present (boolean in legacy fixtures or true when `leg_orders` is non-empty).
    bool legs = false;
    /// Nested child orders when requested with `nested=true`.
    std::vector<Order> leg_orders;
    /// Limit price as a decimal string.
    std::string limit_price;
    /// Order class string (`simple`, `bracket`, `oco`, `oto`, `mleg`).
    std::string order_class;
    /// Optional options position intent string.
    std::string position_intent;
    /// Requested quantity as a decimal string.
    std::string qty;
    /// Requested dollar notional as a decimal string.
    std::string notional;
    /// Replacement order ID if this order was replaced.
    std::string replaced_by;
    /// Original order ID if this order replaced an earlier one.
    std::string replaces;
    /// Order side (`buy` or `sell`).
    std::string side;
    /// Order origin source if reported by Alpaca.
    std::string source;
    /// Order lifecycle status (`new`, `filled`, `canceled`, etc.).
    std::string status;
    /// Stop trigger price as a decimal string.
    std::string stop_price;
    /// Dollar trail offset for trailing-stop orders.
    std::string trail_price;
    /// Percent trail offset for trailing-stop orders.
    std::string trail_percent;
    /// High-water mark recorded for trailing-stop orders.
    std::string hwm;
    /// Submission timestamp (RFC3339).
    std::string submitted_at;
    /// Ticker symbol or crypto pair.
    std::string symbol;
    /// Time-in-force string (`day`, `gtc`, `ioc`, `fok`, `opg`, `cls`).
    std::string time_in_force;
    /// Order type string (`market`, `limit`, `stop`, `stop_limit`, `trailing_stop`).
    std::string type;
    /// Last update timestamp (RFC3339).
    std::string updated_at;
};

}  // namespace alpaca::markets
