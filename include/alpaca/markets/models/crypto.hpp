#pragma once

#include <alpaca/markets/models/status.hpp>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace alpaca::markets {

/**
 * @brief Crypto feed type for selecting the Market Data v1beta3 data source.
 */
enum class CryptoFeed {
    /// US crypto feed (default).
    US,
    /// Global crypto feed.
    Global,
};

/**
 * @brief A single crypto trade record.
 */
class CryptoTrade {
public:
    /// Deserialize a JSON object into this CryptoTrade.
    Status fromJSON(const std::string& json);

    /// Trade price (`"p"`).
    double price = 0.0;
    /// Trade size (`"s"`), supporting fractional quantities.
    double size = 0.0;
    /// RFC3339 timestamp (`"t"`).
    std::string timestamp;
    /// Full-width 64-bit trade ID (`"i"`).
    uint64_t id = 0;
    /// Taker side indicator (`"tks"`, `"B"` or `"S"`).
    std::string taker_side;
};

/**
 * @brief A single crypto top-of-book quote.
 */
class CryptoQuote {
public:
    /// Deserialize a JSON object into this CryptoQuote.
    Status fromJSON(const std::string& json);

    /// Best ask price (`"ap"`).
    double ask_price = 0.0;
    /// Best ask size (`"as"`).
    double ask_size = 0.0;
    /// Best bid price (`"bp"`).
    double bid_price = 0.0;
    /// Best bid size (`"bs"`).
    double bid_size = 0.0;
    /// RFC3339 timestamp (`"t"`).
    std::string timestamp;
};

/**
 * @brief A single crypto OHLCV bar.
 */
class CryptoBar {
public:
    /// Deserialize a JSON object into this CryptoBar.
    Status fromJSON(const std::string& json);

    /// RFC3339 bar timestamp (`"t"`).
    std::string timestamp;
    /// Opening price (`"o"`).
    double open_price = 0.0;
    /// High price (`"h"`).
    double high_price = 0.0;
    /// Low price (`"l"`).
    double low_price = 0.0;
    /// Closing price (`"c"`).
    double close_price = 0.0;
    /// Fractional bar volume (`"v"`).
    double volume = 0.0;
    /// Trade count (`"n"`).
    uint64_t trade_count = 0;
    /// Volume-weighted average price (`"vw"`).
    double vwap = 0.0;
};

/**
 * @brief One price level in a crypto order book (`p` and `s`).
 */
struct CryptoOrderbookEntry {
    /// Price level (`"p"`).
    double price = 0.0;
    /// Quantity available at this level (`"s"`).
    double size = 0.0;
};

/**
 * @brief Latest L2 order book snapshot for a crypto pair (`/v1beta3/crypto/{loc}/latest/orderbooks`).
 */
class CryptoOrderbook {
public:
    /// Deserialize a JSON object into this CryptoOrderbook.
    Status fromJSON(const std::string& json);

    /// RFC3339 timestamp (`"t"`).
    std::string timestamp;
    /// Bid levels (`"b"`).
    std::vector<CryptoOrderbookEntry> bids;
    /// Ask levels (`"a"`).
    std::vector<CryptoOrderbookEntry> asks;
};

/**
 * @brief Crypto snapshot combining latest trade, latest quote, and OHLCV bars.
 */
class CryptoSnapshot {
public:
    /// Deserialize a JSON object into this CryptoSnapshot.
    Status fromJSON(const std::string& json);

    /// Latest trade (`"latestTrade"`).
    CryptoTrade latest_trade;
    /// Latest quote (`"latestQuote"`).
    CryptoQuote latest_quote;
    /// Latest minute bar (`"minuteBar"`).
    CryptoBar minute_bar;
    /// Current daily bar (`"dailyBar"`).
    CryptoBar daily_bar;
    /// Previous daily bar (`"prevDailyBar"`).
    CryptoBar prev_daily_bar;
};

/**
 * @brief Paginated historical crypto trades keyed by symbol.
 */
class CryptoTrades {
public:
    /// Deserialize a JSON object into this CryptoTrades envelope.
    Status fromJSON(const std::string& json);

    /// Trades grouped by crypto symbol.
    std::map<std::string, std::vector<CryptoTrade>> trades;
    /// Continuation token for fetching the next page.
    std::string next_page_token;
};

/**
 * @brief Paginated historical crypto quotes keyed by symbol.
 */
class CryptoQuotes {
public:
    /// Deserialize a JSON object into this CryptoQuotes envelope.
    Status fromJSON(const std::string& json);

    /// Quotes grouped by crypto symbol.
    std::map<std::string, std::vector<CryptoQuote>> quotes;
    /// Continuation token for fetching the next page.
    std::string next_page_token;
};

/**
 * @brief Paginated historical crypto bars keyed by symbol.
 */
class CryptoBars {
public:
    /// Deserialize a JSON object into this CryptoBars envelope.
    Status fromJSON(const std::string& json);

    /// Bars grouped by crypto symbol.
    std::map<std::string, std::vector<CryptoBar>> bars;
    /// Continuation token for fetching the next page.
    std::string next_page_token;
};

/// Convert a CryptoFeed enum to its URL segment (`"us"` or `"global"`).
std::string cryptoFeedToString(CryptoFeed feed);
/// Parse a feed string (`"us"` or `"global"`) into a CryptoFeed enum.
CryptoFeed stringToCryptoFeed(const std::string& s);

}  // namespace alpaca::markets
