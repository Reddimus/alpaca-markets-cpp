#pragma once

#include <alpaca/markets/models/account.hpp>
#include <alpaca/markets/models/announcement.hpp>
#include <alpaca/markets/models/asset.hpp>
#include <alpaca/markets/models/auction.hpp>
#include <alpaca/markets/models/bars.hpp>
#include <alpaca/markets/models/calendar.hpp>
#include <alpaca/markets/models/clock.hpp>
#include <alpaca/markets/models/corporate_action.hpp>
#include <alpaca/markets/models/crypto.hpp>
#include <alpaca/markets/models/multi_quote.hpp>
#include <alpaca/markets/models/multi_trade.hpp>
#include <alpaca/markets/models/news.hpp>
#include <alpaca/markets/models/option.hpp>
#include <alpaca/markets/models/order.hpp>
#include <alpaca/markets/models/portfolio.hpp>
#include <alpaca/markets/models/position.hpp>
#include <alpaca/markets/models/quote.hpp>
#include <alpaca/markets/models/snapshot.hpp>
#include <alpaca/markets/models/status.hpp>
#include <alpaca/markets/models/trade.hpp>
#include <alpaca/markets/models/watchlist.hpp>
#include <alpaca/markets/rest/config.hpp>

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace alpaca::markets {

/**
 * @brief Thread-safe REST API client for Alpaca Trading v2, Market Data v2, and Crypto v1beta3.
 *
 * Maintains persistent keep-alive connection pools separated by host (Trading, Data, Broker/Sandbox)
 * with TLS verification enabled. Both legacy `std::pair<Status, T>` methods and modern C++23
 * `Expected<T>` (`client.v2()`) methods share the same transport pool.
 */
class Client {
public:
    /**
     * @brief Non-owning C++23 `Expected<T>` view over a Client instance (`client.v2()`).
     */
    class V2 {
    public:
        /// Construct a view bound to an existing Client.
        explicit V2(const Client& client) noexcept : client_(client) {}

        /// Fetch account details.
        [[nodiscard]] Expected<Account> getAccount() const { return toExpected(client_.getAccount()); }
        /// Fetch account configurations.
        [[nodiscard]] Expected<AccountConfigurations> getAccountConfigurations() const {
            return toExpected(client_.getAccountConfigurations());
        }
        /// Fetch account activities filtered by optional activity types.
        [[nodiscard]] Expected<std::vector<std::variant<TradeActivity, NonTradeActivity>>> getAccountActivity(
            const std::vector<std::string>& activity_types = {}) const {
            return toExpected(client_.getAccountActivity(activity_types));
        }
        /// Update account configuration flags.
        [[nodiscard]] Expected<AccountConfigurations> updateAccountConfigurations(
            bool no_shorting, const std::string& dtbp_check, const std::string& trade_confirm_email,
            bool suspend_trade) const {
            return toExpected(
                client_.updateAccountConfigurations(no_shorting, dtbp_check, trade_confirm_email, suspend_trade));
        }

        /// List orders matching the filter parameters.
        [[nodiscard]] Expected<std::vector<Order>> getOrders(ActionStatus status = ActionStatus::Open, int limit = 50,
                                                             const std::string& after = "",
                                                             const std::string& until = "",
                                                             OrderDirection direction = OrderDirection::Descending,
                                                             bool nested = false) const {
            return toExpected(client_.getOrders(status, limit, after, until, direction, nested));
        }
        /// Fetch a single order by ID.
        [[nodiscard]] Expected<Order> getOrder(const std::string& id, bool nested = false) const {
            return toExpected(client_.getOrder(id, nested));
        }
        /// Fetch a single order by client order ID.
        [[nodiscard]] Expected<Order> getOrderByClientOrderID(const std::string& client_order_id) const {
            return toExpected(client_.getOrderByClientOrderID(client_order_id));
        }
        /// Submit an order using a structured OrderRequest (whole, fractional, `$1.00` notional, crypto, bracket).
        [[nodiscard]] Expected<Order> submitOrder(const OrderRequest& request) const {
            return toExpected(client_.submitOrder(request));
        }
        /// Submit a dollar-notional order.
        [[nodiscard]] Expected<Order> submitNotionalOrder(const std::string& symbol, const std::string& notional,
                                                          OrderSide side, OrderType type, OrderTimeInForce tif,
                                                          const std::string& limit_price = "",
                                                          bool extended_hours = false,
                                                          const std::string& client_order_id = "") const {
            return toExpected(client_.submitNotionalOrder(symbol, notional, side, type, tif, limit_price,
                                                          extended_hours, client_order_id));
        }
        /// Replace an existing order using a structured ReplaceOrderRequest.
        [[nodiscard]] Expected<Order> replaceOrder(const std::string& id, const ReplaceOrderRequest& request) const {
            return toExpected(client_.replaceOrder(id, request));
        }
        /// Cancel all open orders.
        [[nodiscard]] Expected<std::vector<Order>> cancelOrders() const { return toExpected(client_.cancelOrders()); }
        /// Cancel a specific order by ID.
        [[nodiscard]] Expected<Order> cancelOrder(const std::string& id) const {
            return toExpected(client_.cancelOrder(id));
        }

        /// Fetch all open positions.
        [[nodiscard]] Expected<std::vector<Position>> getPositions() const {
            return toExpected(client_.getPositions());
        }
        /// Fetch an open position by symbol or asset ID.
        [[nodiscard]] Expected<Position> getPosition(const std::string& symbol) const {
            return toExpected(client_.getPosition(symbol));
        }
        /// Liquidate all open positions.
        [[nodiscard]] Expected<std::vector<Position>> closePositions() const {
            return toExpected(client_.closePositions());
        }
        /// Liquidate a single position by symbol (optionally partial by qty or percentage).
        [[nodiscard]] Expected<Position> closePosition(const std::string& symbol, const std::string& qty = "",
                                                       const std::string& percentage = "") const {
            return toExpected(qty.empty() && percentage.empty() ? client_.closePosition(symbol)
                                                                : client_.closePosition(symbol, qty, percentage));
        }
        /// Exercise a held option contract position.
        [[nodiscard]] Expected<void> exerciseOptionPosition(const std::string& symbol_or_contract_id) const {
            return toExpectedStatus(client_.exerciseOptionPosition(symbol_or_contract_id));
        }

        /// Fetch assets by status and asset class.
        [[nodiscard]] Expected<std::vector<Asset>> getAssets(ActionStatus asset_status = ActionStatus::Active,
                                                             AssetClass asset_class = AssetClass::USEquity) const {
            return toExpected(client_.getAssets(asset_status, asset_class));
        }
        /// Fetch a single asset by symbol or asset ID.
        [[nodiscard]] Expected<Asset> getAsset(const std::string& symbol) const {
            return toExpected(client_.getAsset(symbol));
        }
        /// Fetch the market clock.
        [[nodiscard]] Expected<Clock> getClock() const { return toExpected(client_.getClock()); }
        /// Fetch the trading calendar between start and end dates (`YYYY-MM-DD`).
        [[nodiscard]] Expected<std::vector<Date>> getCalendar(const std::string& start, const std::string& end) const {
            return toExpected(client_.getCalendar(start, end));
        }

        /// Fetch all watchlists.
        [[nodiscard]] Expected<std::vector<Watchlist>> getWatchlists() const {
            return toExpected(client_.getWatchlists());
        }
        /// Fetch a watchlist by ID.
        [[nodiscard]] Expected<Watchlist> getWatchlist(const std::string& id) const {
            return toExpected(client_.getWatchlist(id));
        }
        /// Create a watchlist.
        [[nodiscard]] Expected<Watchlist> createWatchlist(const std::string& name,
                                                          const std::vector<std::string>& symbols) const {
            return toExpected(client_.createWatchlist(name, symbols));
        }
        /// Update an existing watchlist.
        [[nodiscard]] Expected<Watchlist> updateWatchlist(const std::string& id, const std::string& name,
                                                          const std::vector<std::string>& symbols) const {
            return toExpected(client_.updateWatchlist(id, name, symbols));
        }
        /// Delete a watchlist by ID.
        [[nodiscard]] Expected<void> deleteWatchlist(const std::string& id) const {
            return toExpectedStatus(client_.deleteWatchlist(id));
        }
        /// Append a symbol to a watchlist.
        [[nodiscard]] Expected<Watchlist> addSymbolToWatchlist(const std::string& id, const std::string& symbol) const {
            return toExpected(client_.addSymbolToWatchlist(id, symbol));
        }
        /// Remove a symbol from a watchlist.
        [[nodiscard]] Expected<Watchlist> removeSymbolFromWatchlist(const std::string& id,
                                                                    const std::string& symbol) const {
            return toExpected(client_.removeSymbolFromWatchlist(id, symbol));
        }

        /// Fetch portfolio equity and P&L history.
        [[nodiscard]] Expected<PortfolioHistory> getPortfolioHistory(const std::string& period = "",
                                                                     const std::string& timeframe = "",
                                                                     const std::string& date_end = "",
                                                                     bool extended_hours = false) const {
            return toExpected(client_.getPortfolioHistory(period, timeframe, date_end, extended_hours));
        }

        /// Fetch historical stock bars (Market Data v2).
        [[nodiscard]] Expected<Bars> getBars(const std::vector<std::string>& symbols, const std::string& start,
                                             const std::string& end, const std::string& timeframe = "1Day",
                                             unsigned int limit = 1000, const std::string& page_token = "") const {
            return toExpected(client_.getBars(symbols, start, end, timeframe, limit, page_token));
        }
        /// Fetch the latest stock trade for a single symbol.
        [[nodiscard]] Expected<LatestTrade> getLatestTrade(const std::string& symbol) const {
            return toExpected(client_.getLatestTrade(symbol));
        }
        /// Fetch the latest stock quote for a single symbol.
        [[nodiscard]] Expected<LatestQuote> getLatestQuote(const std::string& symbol) const {
            return toExpected(client_.getLatestQuote(symbol));
        }
        /// Fetch latest stock trades for multiple symbols.
        [[nodiscard]] Expected<std::map<std::string, Trade>> getLatestTrades(
            const std::vector<std::string>& symbols) const {
            return toExpected(client_.getLatestTrades(symbols));
        }
        /// Fetch latest stock quotes for multiple symbols.
        [[nodiscard]] Expected<std::map<std::string, Quote>> getLatestQuotes(
            const std::vector<std::string>& symbols) const {
            return toExpected(client_.getLatestQuotes(symbols));
        }
        /// Fetch corporate action announcements (Trading v2).
        [[nodiscard]] Expected<std::vector<Announcement>> getAnnouncements(
            const std::vector<std::string>& ca_types = {}, const std::string& since = "", const std::string& until = "",
            const std::string& symbol = "", const std::string& cusip = "", const std::string& date_type = "") const {
            return toExpected(client_.getAnnouncements(ca_types, since, until, symbol, cusip, date_type));
        }
        /// Fetch a single corporate action announcement by ID.
        [[nodiscard]] Expected<Announcement> getAnnouncement(const std::string& id) const {
            return toExpected(client_.getAnnouncement(id));
        }
        /// Fetch option contracts matching filter parameters.
        [[nodiscard]] Expected<OptionContracts> getOptionContracts(
            const std::string& underlying_symbols = "", const std::string& status = "",
            const std::string& expiration_date = "", const std::string& expiration_date_gte = "",
            const std::string& expiration_date_lte = "", const std::string& root_symbol = "",
            const std::string& type = "", const std::string& style = "", const std::string& strike_price_gte = "",
            const std::string& strike_price_lte = "", unsigned int limit = 100,
            const std::string& page_token = "") const {
            return toExpected(client_.getOptionContracts(underlying_symbols, status, expiration_date,
                                                         expiration_date_gte, expiration_date_lte, root_symbol, type,
                                                         style, strike_price_gte, strike_price_lte, limit, page_token));
        }
        /// Fetch a single option contract by symbol or ID.
        [[nodiscard]] Expected<OptionContract> getOptionContract(const std::string& symbol_or_id) const {
            return toExpected(client_.getOptionContract(symbol_or_id));
        }
        /// Fetch a market snapshot for one stock symbol.
        [[nodiscard]] Expected<Snapshot> getSnapshot(const std::string& symbol) const {
            return toExpected(client_.getSnapshot(symbol));
        }
        /// Fetch market snapshots for multiple stock symbols.
        [[nodiscard]] Expected<std::map<std::string, Snapshot>> getSnapshots(
            const std::vector<std::string>& symbols) const {
            return toExpected(client_.getSnapshots(symbols));
        }
        /// Fetch the latest stock bar for one symbol.
        [[nodiscard]] Expected<Bar> getLatestBar(const std::string& symbol) const {
            return toExpected(client_.getLatestBar(symbol));
        }
        /// Fetch latest stock bars for multiple symbols.
        [[nodiscard]] Expected<std::map<std::string, Bar>> getLatestBars(
            const std::vector<std::string>& symbols) const {
            return toExpected(client_.getLatestBars(symbols));
        }
        /// Fetch paginated historical trades for one stock symbol.
        [[nodiscard]] Expected<std::pair<std::vector<Trade>, std::string>> getTrades(
            const std::string& symbol, const std::string& start = "", const std::string& end = "",
            unsigned int limit = 1000, const std::string& page_token = "") const {
            return toExpected(client_.getTrades(symbol, start, end, limit, page_token));
        }
        /// Fetch paginated historical quotes for one stock symbol.
        [[nodiscard]] Expected<std::pair<std::vector<Quote>, std::string>> getQuotes(
            const std::string& symbol, const std::string& start = "", const std::string& end = "",
            unsigned int limit = 1000, const std::string& page_token = "") const {
            return toExpected(client_.getQuotes(symbol, start, end, limit, page_token));
        }
        /// Fetch paginated historical trades for multiple stock symbols.
        [[nodiscard]] Expected<MultiTrades> getMultiTrades(const std::vector<std::string>& symbols,
                                                           const std::string& start = "", const std::string& end = "",
                                                           unsigned int limit = 1000,
                                                           const std::string& page_token = "") const {
            return toExpected(client_.getMultiTrades(symbols, start, end, limit, page_token));
        }
        /// Fetch paginated historical quotes for multiple stock symbols.
        [[nodiscard]] Expected<MultiQuotes> getMultiQuotes(const std::vector<std::string>& symbols,
                                                           const std::string& start = "", const std::string& end = "",
                                                           unsigned int limit = 1000,
                                                           const std::string& page_token = "") const {
            return toExpected(client_.getMultiQuotes(symbols, start, end, limit, page_token));
        }
        /// Fetch auctions for one stock symbol.
        [[nodiscard]] Expected<Auctions> getAuctions(const std::string& symbol, const std::string& start = "",
                                                     const std::string& end = "", unsigned int limit = 1000,
                                                     const std::string& page_token = "") const {
            return toExpected(client_.getAuctions(symbol, start, end, limit, page_token));
        }
        /// Fetch auctions for multiple stock symbols.
        [[nodiscard]] Expected<Auctions> getMultiAuctions(const std::vector<std::string>& symbols,
                                                          const std::string& start = "", const std::string& end = "",
                                                          unsigned int limit = 1000,
                                                          const std::string& page_token = "") const {
            return toExpected(client_.getMultiAuctions(symbols, start, end, limit, page_token));
        }
        /// Fetch market data corporate actions (v1beta1).
        [[nodiscard]] Expected<CorporateActions> getCorporateActions(const std::vector<std::string>& symbols = {},
                                                                     const std::vector<std::string>& types = {},
                                                                     const std::string& start = "",
                                                                     const std::string& end = "",
                                                                     unsigned int limit = 1000,
                                                                     const std::string& page_token = "") const {
            return toExpected(client_.getCorporateActions(symbols, types, start, end, limit, page_token));
        }
        /// Fetch news articles (v1beta1).
        [[nodiscard]] Expected<NewsArticles> getNews(const std::vector<std::string>& symbols = {},
                                                     const std::string& start = "", const std::string& end = "",
                                                     unsigned int limit = 50, const std::string& page_token = "",
                                                     bool include_content = false,
                                                     bool exclude_contentless = false) const {
            return toExpected(
                client_.getNews(symbols, start, end, limit, page_token, include_content, exclude_contentless));
        }
        /// Fetch the latest crypto trade for one pair.
        [[nodiscard]] Expected<CryptoTrade> getLatestCryptoTrade(const std::string& symbol,
                                                                 CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getLatestCryptoTrade(symbol, feed));
        }
        /// Fetch latest crypto trades for multiple pairs.
        [[nodiscard]] Expected<std::map<std::string, CryptoTrade>> getLatestCryptoTrades(
            const std::vector<std::string>& symbols, CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getLatestCryptoTrades(symbols, feed));
        }
        /// Fetch the latest crypto quote for one pair.
        [[nodiscard]] Expected<CryptoQuote> getLatestCryptoQuote(const std::string& symbol,
                                                                 CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getLatestCryptoQuote(symbol, feed));
        }
        /// Fetch latest crypto quotes for multiple pairs.
        [[nodiscard]] Expected<std::map<std::string, CryptoQuote>> getLatestCryptoQuotes(
            const std::vector<std::string>& symbols, CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getLatestCryptoQuotes(symbols, feed));
        }
        /// Fetch the latest crypto bar for one pair.
        [[nodiscard]] Expected<CryptoBar> getLatestCryptoBar(const std::string& symbol,
                                                             CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getLatestCryptoBar(symbol, feed));
        }
        /// Fetch latest crypto bars for multiple pairs.
        [[nodiscard]] Expected<std::map<std::string, CryptoBar>> getLatestCryptoBars(
            const std::vector<std::string>& symbols, CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getLatestCryptoBars(symbols, feed));
        }
        /// Fetch the latest L2 crypto orderbook for one pair.
        [[nodiscard]] Expected<CryptoOrderbook> getLatestCryptoOrderbook(const std::string& symbol,
                                                                         CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getLatestCryptoOrderbook(symbol, feed));
        }
        /// Fetch latest L2 crypto orderbooks for multiple pairs.
        [[nodiscard]] Expected<std::map<std::string, CryptoOrderbook>> getLatestCryptoOrderbooks(
            const std::vector<std::string>& symbols, CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getLatestCryptoOrderbooks(symbols, feed));
        }
        /// Fetch a crypto snapshot for one pair.
        [[nodiscard]] Expected<CryptoSnapshot> getCryptoSnapshot(const std::string& symbol,
                                                                 CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getCryptoSnapshot(symbol, feed));
        }
        /// Fetch crypto snapshots for multiple pairs.
        [[nodiscard]] Expected<std::map<std::string, CryptoSnapshot>> getCryptoSnapshots(
            const std::vector<std::string>& symbols, CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getCryptoSnapshots(symbols, feed));
        }
        /// Fetch historical crypto bars.
        [[nodiscard]] Expected<CryptoBars> getCryptoBars(const std::vector<std::string>& symbols,
                                                         const std::string& start = "", const std::string& end = "",
                                                         const std::string& timeframe = "1Day",
                                                         unsigned int limit = 1000, const std::string& page_token = "",
                                                         CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getCryptoBars(symbols, start, end, timeframe, limit, page_token, feed));
        }
        /// Fetch historical crypto trades.
        [[nodiscard]] Expected<CryptoTrades> getCryptoTrades(const std::vector<std::string>& symbols,
                                                             const std::string& start = "", const std::string& end = "",
                                                             unsigned int limit = 1000,
                                                             const std::string& page_token = "",
                                                             CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getCryptoTrades(symbols, start, end, limit, page_token, feed));
        }
        /// Fetch historical crypto quotes.
        [[nodiscard]] Expected<CryptoQuotes> getCryptoQuotes(const std::vector<std::string>& symbols,
                                                             const std::string& start = "", const std::string& end = "",
                                                             unsigned int limit = 1000,
                                                             const std::string& page_token = "",
                                                             CryptoFeed feed = CryptoFeed::US) const {
            return toExpected(client_.getCryptoQuotes(symbols, start, end, limit, page_token, feed));
        }

    private:
        const Client& client_;
    };

    /**
     * @brief Construct a Client, parsing `environment` first if needed.
     * @param environment Environment providing credentials, base URLs, retry, and timeout settings.
     */
    explicit Client(Environment& environment);

    /**
     * @brief Construct a Client from an already-configured const Environment.
     * @param environment Configured Environment instance.
     */
    explicit Client(const Environment& environment);

    /// Default construction is disabled because credentials and endpoints are required.
    Client() = delete;

    /// Return the idiomatic C++23 `Expected<T>` API view sharing this client's connection pool.
    [[nodiscard]] V2 v2() const noexcept { return V2(*this); }

    // ==================== Account ====================

    /// Fetch Alpaca account information.
    std::pair<Status, Account> getAccount() const;

    /// Fetch Alpaca account configuration flags.
    std::pair<Status, AccountConfigurations> getAccountConfigurations() const;

    /// Fetch Alpaca account activity records.
    std::pair<Status, std::vector<std::variant<TradeActivity, NonTradeActivity>>> getAccountActivity(
        const std::vector<std::string>& activity_types = {}) const;

    /// Update Alpaca account configuration flags.
    std::pair<Status, AccountConfigurations> updateAccountConfigurations(bool no_shorting,
                                                                         const std::string& dtbp_check,
                                                                         const std::string& trade_confirm_email,
                                                                         bool suspend_trade) const;

    // ==================== Orders ====================

    /// Fetch submitted Alpaca orders matching the provided filters.
    std::pair<Status, std::vector<Order>> getOrders(ActionStatus status = ActionStatus::Open, int limit = 50,
                                                    const std::string& after = "", const std::string& until = "",
                                                    OrderDirection direction = OrderDirection::Descending,
                                                    bool nested = false) const;

    /// Fetch a specific Alpaca order by ID.
    std::pair<Status, Order> getOrder(const std::string& id, bool nested = false) const;

    /// Fetch a specific Alpaca order by client order ID.
    std::pair<Status, Order> getOrderByClientOrderID(const std::string& client_order_id) const;

    /// Submit a Trading v2 order from a validated OrderRequest (fractional qty, `$1.00` notional, crypto, bracket).
    std::pair<Status, Order> submitOrder(const OrderRequest& request) const;

    /// Submit an integer-quantity Alpaca order (legacy positional overload).
    std::pair<Status, Order> submitOrder(
        const std::string& symbol, int quantity, OrderSide side, OrderType type, OrderTimeInForce tif,
        const std::string& limit_price = "", const std::string& stop_price = "", bool extended_hours = false,
        const std::string& client_order_id = "", OrderClass order_class = OrderClass::Simple,
        TakeProfitParams* take_profit_params = nullptr, StopLossParams* stop_loss_params = nullptr,
        const std::string& trail_price = "", const std::string& trail_percent = "") const;

    /// Submit a dollar-notional order (for example `"1.00"` for fractional equities or crypto).
    std::pair<Status, Order> submitNotionalOrder(const std::string& symbol, const std::string& notional, OrderSide side,
                                                 OrderType type, OrderTimeInForce tif,
                                                 const std::string& limit_price = "", bool extended_hours = false,
                                                 const std::string& client_order_id = "") const;

    /// Replace an open order using a structured ReplaceOrderRequest (supports fractional quantities).
    std::pair<Status, Order> replaceOrder(const std::string& id, const ReplaceOrderRequest& request) const;

    /// Replace an open order (legacy integer-quantity overload).
    std::pair<Status, Order> replaceOrder(const std::string& id, int quantity, OrderTimeInForce tif,
                                          const std::string& limit_price = "", const std::string& stop_price = "",
                                          const std::string& client_order_id = "") const;

    /// Cancel all open Alpaca orders.
    std::pair<Status, std::vector<Order>> cancelOrders() const;

    /// Cancel a specific Alpaca order by ID.
    std::pair<Status, Order> cancelOrder(const std::string& id) const;

    // ==================== Positions ====================

    /// Fetch all open Alpaca positions.
    std::pair<Status, std::vector<Position>> getPositions() const;

    /// Fetch an open position for a given symbol.
    std::pair<Status, Position> getPosition(const std::string& symbol) const;

    /// Close (liquidate) all open Alpaca positions.
    std::pair<Status, std::vector<Position>> closePositions() const;

    /// Close (liquidate) the full position for a given symbol.
    std::pair<Status, Position> closePosition(const std::string& symbol) const;

    /// Partially or fully close a position by quantity or percentage string.
    std::pair<Status, Position> closePosition(const std::string& symbol, const std::string& qty,
                                              const std::string& percentage = "") const;

    /// Exercise a held option contract position (`POST /v2/positions/{symbol_or_contract_id}/exercise`).
    Status exerciseOptionPosition(const std::string& symbol_or_contract_id) const;

    // ==================== Assets ====================

    /// Fetch Alpaca assets filtered by status and asset class.
    std::pair<Status, std::vector<Asset>> getAssets(ActionStatus asset_status = ActionStatus::Active,
                                                    AssetClass asset_class = AssetClass::USEquity) const;

    /// Fetch a single asset by symbol or ID.
    std::pair<Status, Asset> getAsset(const std::string& symbol) const;

    // ==================== Clock & Calendar ====================

    /// Fetch the market clock.
    std::pair<Status, Clock> getClock() const;

    /// Fetch trading calendar dates between `start` and `end`.
    std::pair<Status, std::vector<Date>> getCalendar(const std::string& start, const std::string& end) const;

    // ==================== Watchlists ====================

    /// Fetch all watchlists.
    std::pair<Status, std::vector<Watchlist>> getWatchlists() const;

    /// Fetch a watchlist by ID.
    std::pair<Status, Watchlist> getWatchlist(const std::string& id) const;

    /// Create a watchlist with the given name and symbols.
    std::pair<Status, Watchlist> createWatchlist(const std::string& name,
                                                 const std::vector<std::string>& symbols) const;

    /// Update a watchlist's name and symbol list.
    std::pair<Status, Watchlist> updateWatchlist(const std::string& id, const std::string& name,
                                                 const std::vector<std::string>& symbols) const;

    /// Delete a watchlist by ID.
    Status deleteWatchlist(const std::string& id) const;

    /// Add a symbol to an existing watchlist.
    std::pair<Status, Watchlist> addSymbolToWatchlist(const std::string& id, const std::string& symbol) const;

    /// Remove a symbol from an existing watchlist.
    std::pair<Status, Watchlist> removeSymbolFromWatchlist(const std::string& id, const std::string& symbol) const;

    // ==================== Portfolio ====================

    /// Fetch portfolio history data.
    std::pair<Status, PortfolioHistory> getPortfolioHistory(const std::string& period = "",
                                                            const std::string& timeframe = "",
                                                            const std::string& date_end = "",
                                                            bool extended_hours = false) const;

    // ==================== Market Data (v2) ====================

    /// Fetch historical stock bars (Market Data API v2).
    std::pair<Status, Bars> getBars(const std::vector<std::string>& symbols, const std::string& start,
                                    const std::string& end, const std::string& timeframe = "1Day",
                                    unsigned int limit = 1000, const std::string& page_token = "") const;

    /// Fetch latest trade details for one stock symbol.
    std::pair<Status, LatestTrade> getLatestTrade(const std::string& symbol) const;

    /// Fetch latest quote details for one stock symbol.
    std::pair<Status, LatestQuote> getLatestQuote(const std::string& symbol) const;

    /// Fetch latest trades for multiple stock symbols.
    std::pair<Status, std::map<std::string, Trade>> getLatestTrades(const std::vector<std::string>& symbols) const;

    /// Fetch latest quotes for multiple stock symbols.
    std::pair<Status, std::map<std::string, Quote>> getLatestQuotes(const std::vector<std::string>& symbols) const;

    // ==================== Corporate Actions ====================

    /// Fetch Trading v2 corporate action announcements.
    std::pair<Status, std::vector<Announcement>> getAnnouncements(
        const std::vector<std::string>& ca_types = {}, const std::string& since = "", const std::string& until = "",
        const std::string& symbol = "", const std::string& cusip = "", const std::string& date_type = "") const;

    /// Fetch a specific corporate action announcement by ID.
    std::pair<Status, Announcement> getAnnouncement(const std::string& id) const;

    // ==================== Options ====================

    /// Fetch option contracts matching filter parameters.
    std::pair<Status, OptionContracts> getOptionContracts(
        const std::string& underlying_symbols = "", const std::string& status = "",
        const std::string& expiration_date = "", const std::string& expiration_date_gte = "",
        const std::string& expiration_date_lte = "", const std::string& root_symbol = "", const std::string& type = "",
        const std::string& style = "", const std::string& strike_price_gte = "",
        const std::string& strike_price_lte = "", unsigned int limit = 100, const std::string& page_token = "") const;

    /// Fetch a specific option contract by symbol or ID.
    std::pair<Status, OptionContract> getOptionContract(const std::string& symbol_or_id) const;

    // ==================== Market Data - Snapshots & Latest Bars ====================

    /// Fetch market snapshot for one stock symbol.
    std::pair<Status, Snapshot> getSnapshot(const std::string& symbol) const;

    /// Fetch market snapshots for multiple stock symbols.
    std::pair<Status, std::map<std::string, Snapshot>> getSnapshots(const std::vector<std::string>& symbols) const;

    /// Fetch the latest bar for one stock symbol.
    std::pair<Status, Bar> getLatestBar(const std::string& symbol) const;

    /// Fetch latest bars for multiple stock symbols.
    std::pair<Status, std::map<std::string, Bar>> getLatestBars(const std::vector<std::string>& symbols) const;

    // ==================== Market Data - Historical Trades/Quotes & Auctions ====================

    /// Fetch paginated historical trades for one stock symbol.
    std::pair<Status, std::pair<std::vector<Trade>, std::string>> getTrades(const std::string& symbol,
                                                                            const std::string& start = "",
                                                                            const std::string& end = "",
                                                                            unsigned int limit = 1000,
                                                                            const std::string& page_token = "") const;

    /// Fetch paginated historical quotes for one stock symbol.
    std::pair<Status, std::pair<std::vector<Quote>, std::string>> getQuotes(const std::string& symbol,
                                                                            const std::string& start = "",
                                                                            const std::string& end = "",
                                                                            unsigned int limit = 1000,
                                                                            const std::string& page_token = "") const;

    /// Fetch historical trades for multiple stock symbols.
    std::pair<Status, MultiTrades> getMultiTrades(const std::vector<std::string>& symbols,
                                                  const std::string& start = "", const std::string& end = "",
                                                  unsigned int limit = 1000, const std::string& page_token = "") const;

    /// Fetch historical quotes for multiple stock symbols.
    std::pair<Status, MultiQuotes> getMultiQuotes(const std::vector<std::string>& symbols,
                                                  const std::string& start = "", const std::string& end = "",
                                                  unsigned int limit = 1000, const std::string& page_token = "") const;

    /// Fetch auction data for one stock symbol.
    std::pair<Status, Auctions> getAuctions(const std::string& symbol, const std::string& start = "",
                                            const std::string& end = "", unsigned int limit = 1000,
                                            const std::string& page_token = "") const;

    /// Fetch auction data for multiple stock symbols.
    std::pair<Status, Auctions> getMultiAuctions(const std::vector<std::string>& symbols, const std::string& start = "",
                                                 const std::string& end = "", unsigned int limit = 1000,
                                                 const std::string& page_token = "") const;

    // ==================== Market Data - Corporate Actions & News ====================

    /// Fetch Market Data v1beta1 corporate actions.
    std::pair<Status, CorporateActions> getCorporateActions(const std::vector<std::string>& symbols = {},
                                                            const std::vector<std::string>& types = {},
                                                            const std::string& start = "", const std::string& end = "",
                                                            unsigned int limit = 1000,
                                                            const std::string& page_token = "") const;

    /// Fetch Market Data v1beta1 news articles.
    std::pair<Status, NewsArticles> getNews(const std::vector<std::string>& symbols = {}, const std::string& start = "",
                                            const std::string& end = "", unsigned int limit = 50,
                                            const std::string& page_token = "", bool include_content = false,
                                            bool exclude_contentless = false) const;

    // ==================== Crypto Market Data (v1beta3) ====================

    /// Fetch latest crypto trade for one pair.
    std::pair<Status, CryptoTrade> getLatestCryptoTrade(const std::string& symbol,
                                                        CryptoFeed feed = CryptoFeed::US) const;

    /// Fetch latest crypto trades for multiple pairs.
    std::pair<Status, std::map<std::string, CryptoTrade>> getLatestCryptoTrades(const std::vector<std::string>& symbols,
                                                                                CryptoFeed feed = CryptoFeed::US) const;

    /// Fetch latest crypto quote for one pair.
    std::pair<Status, CryptoQuote> getLatestCryptoQuote(const std::string& symbol,
                                                        CryptoFeed feed = CryptoFeed::US) const;

    /// Fetch latest crypto quotes for multiple pairs.
    std::pair<Status, std::map<std::string, CryptoQuote>> getLatestCryptoQuotes(const std::vector<std::string>& symbols,
                                                                                CryptoFeed feed = CryptoFeed::US) const;

    /// Fetch latest crypto bar for one pair.
    std::pair<Status, CryptoBar> getLatestCryptoBar(const std::string& symbol, CryptoFeed feed = CryptoFeed::US) const;

    /// Fetch latest crypto bars for multiple pairs.
    std::pair<Status, std::map<std::string, CryptoBar>> getLatestCryptoBars(const std::vector<std::string>& symbols,
                                                                            CryptoFeed feed = CryptoFeed::US) const;

    /// Fetch latest L2 crypto orderbook for one pair.
    std::pair<Status, CryptoOrderbook> getLatestCryptoOrderbook(const std::string& symbol,
                                                                CryptoFeed feed = CryptoFeed::US) const;

    /// Fetch latest L2 crypto orderbooks for multiple pairs.
    std::pair<Status, std::map<std::string, CryptoOrderbook>> getLatestCryptoOrderbooks(
        const std::vector<std::string>& symbols, CryptoFeed feed = CryptoFeed::US) const;

    /// Fetch crypto snapshot for one pair.
    std::pair<Status, CryptoSnapshot> getCryptoSnapshot(const std::string& symbol,
                                                        CryptoFeed feed = CryptoFeed::US) const;

    /// Fetch crypto snapshots for multiple pairs.
    std::pair<Status, std::map<std::string, CryptoSnapshot>> getCryptoSnapshots(const std::vector<std::string>& symbols,
                                                                                CryptoFeed feed = CryptoFeed::US) const;

    /// Fetch historical crypto bars.
    std::pair<Status, CryptoBars> getCryptoBars(const std::vector<std::string>& symbols, const std::string& start = "",
                                                const std::string& end = "", const std::string& timeframe = "1Day",
                                                unsigned int limit = 1000, const std::string& page_token = "",
                                                CryptoFeed feed = CryptoFeed::US) const;

    /// Fetch historical crypto trades.
    std::pair<Status, CryptoTrades> getCryptoTrades(const std::vector<std::string>& symbols,
                                                    const std::string& start = "", const std::string& end = "",
                                                    unsigned int limit = 1000, const std::string& page_token = "",
                                                    CryptoFeed feed = CryptoFeed::US) const;

    /// Fetch historical crypto quotes.
    std::pair<Status, CryptoQuotes> getCryptoQuotes(const std::vector<std::string>& symbols,
                                                    const std::string& start = "", const std::string& end = "",
                                                    unsigned int limit = 1000, const std::string& page_token = "",
                                                    CryptoFeed feed = CryptoFeed::US) const;

    /// Legacy alias for getLatestTrade().
    std::pair<Status, LatestTrade> getLastTrade(const std::string& symbol) const { return getLatestTrade(symbol); }
    /// Legacy alias for getLatestQuote().
    std::pair<Status, LatestQuote> getLastQuote(const std::string& symbol) const { return getLatestQuote(symbol); }

private:
    struct TransportPool;

    Environment environment_;
    std::shared_ptr<TransportPool> pool_;
};

}  // namespace alpaca::markets
