#include <alpaca/markets/markets.hpp>

#include <chrono>
#include <string>

int main(int argc, char** argv) {
    if (argc != 2) {
        return 2;
    }
    alpaca::markets::Environment environment;
    if (!environment.parse().ok()) {
        return 3;
    }
    alpaca::markets::RetryConfig retry;
    retry.max_retries = 2;
    retry.initial_delay = std::chrono::milliseconds{0};
    environment.setRetryConfig(retry);
    alpaca::markets::TimeoutConfig timeout;
    timeout.read_timeout = std::chrono::seconds{1};
    environment.setTimeoutConfig(timeout);
    alpaca::markets::Client client(environment);
    const std::string mode = argv[1];
    if (mode == "retry") {
        return client.v2().getAccount().has_value() ? 0 : 1;
    }
    if (mode == "query") {
        if (!client.getOrderByClientOrderID("a&nested=true").first.ok()) {
            return 1;
        }
        if (!client.getPosition("BTC/USD?x=1").first.ok()) {
            return 1;
        }
        if (!client.getCalendar("2026-10-25", "2026-10-26").first.ok()) {
            return 1;
        }
        return 0;
    }
    if (mode == "write") {
        return client.cancelOrder("fixture").first.ok() ? 1 : 0;
    }
    if (mode == "timeout") {
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        const bool ok = client.getAccount().first.ok();
        return !ok && std::chrono::steady_clock::now() - start < std::chrono::seconds{3} ? 0 : 1;
    }
    if (mode == "keepalive") {
        for (int i = 0; i < 3; ++i) {
            alpaca::markets::Expected<alpaca::markets::Account> acct = client.v2().getAccount();
            if (!acct.has_value() || acct->id != "acct-1") {
                return 1;
            }
            alpaca::markets::Expected<alpaca::markets::Clock> clk = client.v2().getClock();
            if (!clk.has_value() || !clk->is_open) {
                return 1;
            }
        }
        return 0;
    }
    if (mode == "order_and_v2") {
        const alpaca::markets::OrderRequest eq_req =
            alpaca::markets::OrderRequest::notionalOrder("AAPL", "1.00", alpaca::markets::OrderSide::Buy);
        alpaca::markets::Expected<alpaca::markets::Order> eq_order = client.v2().submitOrder(eq_req);
        if (!eq_order.has_value() || eq_order->notional != "1.00") {
            return 1;
        }
        const alpaca::markets::OrderRequest crypto_req =
            alpaca::markets::OrderRequest::cryptoNotionalOrder("BTC/USD", "1.00", alpaca::markets::OrderSide::Buy);
        alpaca::markets::Expected<alpaca::markets::Order> crypto_order = client.v2().submitOrder(crypto_req);
        if (!crypto_order.has_value() || crypto_order->symbol != "BTC/USD") {
            return 1;
        }
        alpaca::markets::Expected<alpaca::markets::CryptoOrderbook> book =
            client.v2().getLatestCryptoOrderbook("BTC/USD");
        if (!book.has_value() || book->bids.size() != 1 || book->asks.size() != 1) {
            return 1;
        }
        return 0;
    }
    if (mode == "non_object_json") {
        if (client.getSnapshots({"AAPL"}).first.ok()) {
            return 1;
        }
        if (client.getLatestBars({"AAPL"}).first.ok()) {
            return 1;
        }
        if (client.getTrades("AAPL", "", "", 1, "").first.ok()) {
            return 1;
        }
        if (client.getQuotes("AAPL", "", "", 1, "").first.ok()) {
            return 1;
        }
        if (!client.exerciseOptionPosition("AAPL").ok()) {
            return 1;
        }
        return 0;
    }
    if (mode == "reused_timeout") {
        if (!client.v2().getClock().has_value()) {
            return 1;
        }
        const std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
        const bool ok = client.v2().getAccount().has_value();
        return !ok && std::chrono::steady_clock::now() - start < std::chrono::seconds{3} ? 0 : 1;
    }
    if (mode == "stale_keepalive") {
        if (!client.v2().getClock().has_value()) {
            return 1;
        }
        const alpaca::markets::Expected<alpaca::markets::Account> acct = client.v2().getAccount();
        return acct.has_value() && acct->id == "acct-1" ? 0 : 1;
    }
    return 2;
}
