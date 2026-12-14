#include <alpaca/markets/markets.hpp>

int main() {
    if (alpaca::markets::version() != "0.3.0") {
        return 1;
    }
    alpaca::markets::Trade trade;
    if (!trade.fromJSON(R"({"i":18446744073709551615,"s":0.5})").ok()) {
        return 1;
    }
    const alpaca::markets::OrderRequest req =
        alpaca::markets::OrderRequest::notionalOrder("AAPL", "1.00", alpaca::markets::OrderSide::Buy);
    if (!alpaca::markets::serializeOrderRequest(req).has_value()) {
        return 1;
    }
    return trade.id == 18446744073709551615ULL && trade.size == 0.5 ? 0 : 1;
}
