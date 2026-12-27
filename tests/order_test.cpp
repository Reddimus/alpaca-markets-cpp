#include <alpaca/markets/client.hpp>
#include <alpaca/markets/order.hpp>
#include <alpaca/markets/streaming.hpp>

#include <gtest/gtest.h>

#include <cstdlib>

using namespace alpaca::markets;

TEST(OrderTest, FromJSON) {
    const std::string json = R"({
        "asset_class": "us_equity",
        "asset_id": "asset-123",
        "canceled_at": null,
        "client_order_id": "client-456",
        "created_at": "2020-01-01T10:00:00Z",
        "expired_at": null,
        "extended_hours": false,
        "failed_at": null,
        "filled_at": "2020-01-01T10:00:01Z",
        "filled_avg_price": "150.00",
        "filled_qty": "10",
        "id": "order-789",
        "legs": false,
        "limit_price": null,
        "qty": "10",
        "side": "buy",
        "status": "filled",
        "stop_price": null,
        "submitted_at": "2020-01-01T09:59:59Z",
        "symbol": "AAPL",
        "time_in_force": "day",
        "type": "market",
        "updated_at": "2020-01-01T10:00:01Z"
    })";

    Order order;
    Status status = order.fromJSON(json);

    EXPECT_TRUE(status.ok());
    EXPECT_EQ(order.asset_class, "us_equity");
    EXPECT_EQ(order.client_order_id, "client-456");
    EXPECT_EQ(order.symbol, "AAPL");
    EXPECT_EQ(order.qty, "10");
    EXPECT_EQ(order.side, "buy");
    EXPECT_EQ(order.type, "market");
    EXPECT_EQ(order.status, "filled");
    EXPECT_FALSE(order.extended_hours);
}

TEST(OrderTest, FromJSONParseError) {
    Order order;
    Status status = order.fromJSON("invalid json");

    EXPECT_FALSE(status.ok());
}

TEST(OrderDirectionTest, ToStringConversion) {
    EXPECT_EQ(orderDirectionToString(OrderDirection::Ascending), "asc");
    EXPECT_EQ(orderDirectionToString(OrderDirection::Descending), "desc");
}

TEST(OrderSideTest, ToStringConversion) {
    EXPECT_EQ(orderSideToString(OrderSide::Buy), "buy");
    EXPECT_EQ(orderSideToString(OrderSide::Sell), "sell");
}

TEST(OrderTypeTest, ToStringConversion) {
    EXPECT_EQ(orderTypeToString(OrderType::Market), "market");
    EXPECT_EQ(orderTypeToString(OrderType::Limit), "limit");
    EXPECT_EQ(orderTypeToString(OrderType::Stop), "stop");
    EXPECT_EQ(orderTypeToString(OrderType::StopLimit), "stop_limit");
}

TEST(OrderTimeInForceTest, ToStringConversion) {
    EXPECT_EQ(orderTimeInForceToString(OrderTimeInForce::Day), "day");
    EXPECT_EQ(orderTimeInForceToString(OrderTimeInForce::GoodUntilCanceled), "gtc");
    EXPECT_EQ(orderTimeInForceToString(OrderTimeInForce::OPG), "opg");
    EXPECT_EQ(orderTimeInForceToString(OrderTimeInForce::CLS), "cls");
    EXPECT_EQ(orderTimeInForceToString(OrderTimeInForce::ImmediateOrCancel), "ioc");
    EXPECT_EQ(orderTimeInForceToString(OrderTimeInForce::FillOrKill), "fok");
}

TEST(OrderClassTest, ToStringConversion) {
    EXPECT_EQ(orderClassToString(OrderClass::Simple), "simple");
    EXPECT_EQ(orderClassToString(OrderClass::Bracket), "bracket");
    EXPECT_EQ(orderClassToString(OrderClass::OneCancelsOther), "oco");
    EXPECT_EQ(orderClassToString(OrderClass::OneTriggersOther), "oto");
    EXPECT_EQ(orderClassToString(OrderClass::MultiLeg), "mleg");
}

TEST(OrderTypeTest, TrailingStopConversion) {
    EXPECT_EQ(orderTypeToString(OrderType::TrailingStop), "trailing_stop");
}

TEST(PositionIntentTest, ToStringConversion) {
    EXPECT_EQ(positionIntentToString(PositionIntent::BuyToOpen), "buy_to_open");
    EXPECT_EQ(positionIntentToString(PositionIntent::BuyToClose), "buy_to_close");
    EXPECT_EQ(positionIntentToString(PositionIntent::SellToOpen), "sell_to_open");
    EXPECT_EQ(positionIntentToString(PositionIntent::SellToClose), "sell_to_close");
}

TEST(OrderTest, FromJSONWithTrailingStop) {
    const std::string json = R"({
        "asset_class": "us_equity",
        "asset_id": "asset-123",
        "id": "order-789",
        "symbol": "AAPL",
        "qty": "10",
        "side": "sell",
        "type": "trailing_stop",
        "trail_price": "5.00",
        "trail_percent": null,
        "hwm": "155.00",
        "status": "new"
    })";

    Order order;
    Status status = order.fromJSON(json);

    EXPECT_TRUE(status.ok());
    EXPECT_EQ(order.type, "trailing_stop");
    EXPECT_EQ(order.trail_price, "5.00");
    EXPECT_EQ(order.hwm, "155.00");
}

TEST(OrderTest, FromJSONWithNotional) {
    const std::string json = R"({
        "asset_class": "us_equity",
        "asset_id": "asset-123",
        "id": "order-789",
        "symbol": "AAPL",
        "notional": "1000.00",
        "side": "buy",
        "type": "market",
        "status": "new"
    })";

    Order order;
    Status status = order.fromJSON(json);

    EXPECT_TRUE(status.ok());
    EXPECT_EQ(order.notional, "1000.00");
}

TEST(OrderTest, FromJSONWithNestedLegsArray) {
    const std::string json = R"({
        "id": "parent-1",
        "symbol": "AAPL",
        "order_class": "bracket",
        "qty": "10",
        "side": "buy",
        "type": "market",
        "status": "new",
        "legs": [
            {"id": "tp-1", "symbol": "AAPL", "side": "sell", "type": "limit", "limit_price": "210.00", "status": "held"},
            {"id": "sl-1", "symbol": "AAPL", "side": "sell", "type": "stop", "stop_price": "190.00", "status": "held"}
        ]
    })";

    Order order;
    ASSERT_TRUE(order.fromJSON(json).ok());
    EXPECT_TRUE(order.legs);
    EXPECT_EQ(order.order_class, "bracket");
    ASSERT_EQ(order.leg_orders.size(), 2U);
    EXPECT_EQ(order.leg_orders[0].id, "tp-1");
    EXPECT_EQ(order.leg_orders[1].stop_price, "190.00");
}

TEST(OrderRequestTest, FractionalNotionalCryptoAndBracketSerialization) {
    const OrderRequest eq = OrderRequest::notionalOrder("AAPL", "1.00", OrderSide::Buy, OrderTimeInForce::Day, "eq-1");
    Expected<std::string> eq_json = serializeOrderRequest(eq);
    ASSERT_TRUE(eq_json.has_value());
    EXPECT_NE(eq_json->find(R"("notional":"1.00")"), std::string::npos);

    const OrderRequest crypto = OrderRequest::cryptoNotionalOrder("BTC/USD", "1.00", OrderSide::Buy, "btc-1");
    Expected<std::string> crypto_json = serializeOrderRequest(crypto);
    ASSERT_TRUE(crypto_json.has_value());
    EXPECT_NE(crypto_json->find(R"("time_in_force":"gtc")"), std::string::npos);

    OrderRequest bracket = OrderRequest::fractionalOrder("AAPL", "1.5", OrderSide::Buy, OrderType::Limit,
                                                         OrderTimeInForce::Day, "200.00", "brk-1");
    bracket.order_class = OrderClass::Bracket;
    bracket.take_profit = TakeProfitParams{"220.00"};
    bracket.stop_loss = StopLossParams{"190.00", "189.50"};
    Expected<std::string> brk_json = serializeOrderRequest(bracket);
    ASSERT_TRUE(brk_json.has_value());
    EXPECT_NE(brk_json->find(R"("order_class":"bracket")"), std::string::npos);
    EXPECT_NE(brk_json->find(R"("take_profit")"), std::string::npos);
    EXPECT_NE(brk_json->find(R"("stop_loss")"), std::string::npos);

    ReplaceOrderRequest rep;
    rep.qty = "2.25";
    rep.limit_price = "201.00";
    Expected<std::string> rep_json = serializeReplaceOrderRequest(rep);
    ASSERT_TRUE(rep_json.has_value());
    EXPECT_NE(rep_json->find(R"("qty":"2.25")"), std::string::npos);

    OrderRequest empty_tp = eq;
    empty_tp.take_profit = TakeProfitParams{""};
    EXPECT_FALSE(serializeOrderRequest(empty_tp).has_value());

    OrderRequest empty_sl = eq;
    empty_sl.stop_loss = StopLossParams{"", "100.00"};
    EXPECT_FALSE(serializeOrderRequest(empty_sl).has_value());
}

TEST(ClientValidationTest, RejectsEmptyIdsAndInvalidClosePositionArgsBeforeNetwork) {
    Environment env;
    env.setCredentials("k", "s");
    env.setTradingBaseURL("https://127.0.0.1:1");
    env.setDataBaseURL("https://127.0.0.1:1");
    const Client client(env);

    ReplaceOrderRequest rep;
    rep.qty = "1";
    EXPECT_TRUE(client.replaceOrder("", rep).first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.cancelOrder("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.closePosition("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.closePosition("AAPL", "1", "50").first.getMessage().starts_with("closePosition "));
    EXPECT_TRUE(client.closePosition("AAPL", "0", "").first.getMessage().starts_with("closePosition "));
    EXPECT_TRUE(client.closePosition("AAPL", "", "0").first.getMessage().starts_with("closePosition "));
    EXPECT_TRUE(client.closePosition("AAPL", "", "100.5").first.getMessage().starts_with("closePosition "));
    EXPECT_TRUE(client.exerciseOptionPosition("").getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getOrder("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getOrderByClientOrderID("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getPosition("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getAsset("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getWatchlist("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.updateWatchlist("", "w", {"AAPL"}).first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.deleteWatchlist("").getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.addSymbolToWatchlist("", "AAPL").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.addSymbolToWatchlist("wl-1", "").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.removeSymbolFromWatchlist("", "AAPL").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.removeSymbolFromWatchlist("wl-1", "").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getAnnouncement("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getOptionContract("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getLatestTrade("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getLatestQuote("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getSnapshot("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getLatestBar("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getTrades("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getQuotes("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getAuctions("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getLatestCryptoTrade("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getLatestCryptoQuote("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getLatestCryptoBar("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getLatestCryptoOrderbook("").first.getMessage().ends_with("must be non-empty"));
    EXPECT_TRUE(client.getCryptoSnapshot("").first.getMessage().ends_with("must be non-empty"));
}

TEST(ConfigAndUrlTest, CustomEnvNamesTakePrecedenceAndIpv6HostsPreserveBrackets) {
    struct ScopedEnv {
        const char* name;
        explicit ScopedEnv(const char* n, const char* v) : name(n) { set(v); }
        ~ScopedEnv() { unset(); }
        void set(const char* v) const {
#if defined(_WIN32)
            (void)_putenv_s(name, v);
#else
            (void)setenv(name, v, 1);
#endif
        }
        void unset() const {
#if defined(_WIN32)
            (void)_putenv_s(name, "");
#else
            (void)unsetenv(name);
#endif
        }
    };

    const ScopedEnv kStdKey("ALPACA_MARKETS_KEY_ID", "std-key");
    const ScopedEnv kStdSec("ALPACA_MARKETS_SECRET_KEY", "std-sec");
    const ScopedEnv kCustKey("CUSTOM_UNIT_KEY", "custom-key");
    const ScopedEnv kCustSec("CUSTOM_UNIT_SEC", "custom-sec");
    const ScopedEnv kCustTrade("CUSTOM_UNIT_TRADE", "https://[::1]:8443");

    Environment custom("CUSTOM_UNIT_KEY", "CUSTOM_UNIT_SEC", "CUSTOM_UNIT_TRADE");
    ASSERT_TRUE(custom.parse().ok());
    EXPECT_EQ(custom.getAPIKeyID(), "custom-key");
    EXPECT_EQ(custom.getAPISecretKey(), "custom-sec");
    EXPECT_EQ(custom.getTradingHost(), "[::1]");
    EXPECT_EQ(custom.getTradingStreamURL(), "wss://[::1]/stream");

    const Expected<stream::ParsedWebSocketUrl> ipv6 = stream::parseWebSocketUrl("wss://[::1]:8443?feed=iex");
    ASSERT_TRUE(ipv6.has_value());
    EXPECT_EQ(ipv6->host, "::1");
    EXPECT_EQ(ipv6->port, 8443U);
    EXPECT_EQ(ipv6->path, "/?feed=iex");

    EXPECT_FALSE(stream::parseWebSocketUrl("wss://example.com/stream name").has_value());
    EXPECT_FALSE(stream::parseWebSocketUrl("wss://example.com/stream#frag").has_value());
}
