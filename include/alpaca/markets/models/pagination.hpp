#pragma once

#include <alpaca/markets/models/status.hpp>

#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace alpaca::markets {

class Quote;
class Trade;

/**
 * @brief One page of items returned by a paginated API endpoint.
 * @tparam T Element type.
 */
template <typename T>
struct Page {
    std::vector<T> items;         ///< Items returned in this page.
    std::string next_page_token;  ///< Continuation token (empty on the last page).

    /// Return true when another page is available.
    [[nodiscard]] bool hasMore() const { return !next_page_token.empty(); }
};

/**
 * @brief Lazy iterator stepping across paginated Alpaca endpoints.
 * @tparam T Element type.
 */
template <typename T>
class PageIterator {
public:
    /// Callback type fetching one page given a continuation token.
    using FetchFunc = std::function<std::pair<Status, Page<T>>(const std::string& page_token)>;

    /**
     * @brief Construct a PageIterator backed by `fetch_func`.
     * @param fetch_func Page loader taking the current page token.
     */
    explicit PageIterator(FetchFunc fetch_func) : fetch_func_(std::move(fetch_func)), exhausted_(false) {}

    /// Fetch the next page of results.
    std::pair<Status, Page<T>> next() {
        if (exhausted_) {
            return std::make_pair(Status(1, "Iterator exhausted"), Page<T>{});
        }

        auto [status, page] = fetch_func_(current_page_token_);
        if (!status.ok()) {
            return std::make_pair(status, Page<T>{});
        }

        current_page_token_ = page.next_page_token;
        if (current_page_token_.empty()) {
            exhausted_ = true;
        }

        return std::make_pair(Status(), page);
    }

    /// Return true while additional pages remain.
    [[nodiscard]] bool hasMore() const { return !exhausted_; }

    /// Fetch and concatenate all remaining pages into one vector.
    std::pair<Status, std::vector<T>> collectAll() {
        std::vector<T> all_items;

        while (hasMore()) {
            auto [status, page] = next();
            if (!status.ok()) {
                return std::make_pair(status, all_items);
            }
            all_items.insert(all_items.end(), page.items.begin(), page.items.end());
        }

        return std::make_pair(Status(), all_items);
    }

private:
    FetchFunc fetch_func_;
    std::string current_page_token_;
    bool exhausted_;
};

/**
 * @brief Create a PageIterator over historical stock trades.
 * @tparam Client REST client type exposing `getTrades`.
 * @param client API client instance (must outlive the iterator).
 * @param symbol Ticker symbol.
 * @param start Start timestamp (RFC3339).
 * @param end End timestamp (RFC3339).
 * @param limit Maximum items per page.
 * @return PageIterator yielding Trade pages.
 */
template <typename Client>
PageIterator<Trade> makeTradesIterator(const Client& client, const std::string& symbol, const std::string& start,
                                       const std::string& end, unsigned int limit = 1000) {
    return PageIterator<Trade>([&client, symbol, start, end, limit](const std::string& page_token) {
        auto [status, result] = client.getTrades(symbol, start, end, limit, page_token);
        Page<Trade> page;
        page.items = result.first;
        page.next_page_token = result.second;
        return std::make_pair(status, page);
    });
}

/**
 * @brief Create a PageIterator over historical stock quotes.
 * @tparam Client REST client type exposing `getQuotes`.
 * @param client API client instance (must outlive the iterator).
 * @param symbol Ticker symbol.
 * @param start Start timestamp (RFC3339).
 * @param end End timestamp (RFC3339).
 * @param limit Maximum items per page.
 * @return PageIterator yielding Quote pages.
 */
template <typename Client>
PageIterator<Quote> makeQuotesIterator(const Client& client, const std::string& symbol, const std::string& start,
                                       const std::string& end, unsigned int limit = 1000) {
    return PageIterator<Quote>([&client, symbol, start, end, limit](const std::string& page_token) {
        auto [status, result] = client.getQuotes(symbol, start, end, limit, page_token);
        Page<Quote> page;
        page.items = result.first;
        page.next_page_token = result.second;
        return std::make_pair(status, page);
    });
}

}  // namespace alpaca::markets
