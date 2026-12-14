#pragma once

#include <alpaca/markets/models/status.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <utility>

namespace alpaca::markets {

/// Base URL for the live Alpaca Trading API.
inline const std::string kTradingBaseURLLive =  // NOLINT(bugprone-throwing-static-initialization)
    "https://api.alpaca.markets";

/// Base URL for the paper Alpaca Trading API (default when unset).
inline const std::string kTradingBaseURLPaper =  // NOLINT(bugprone-throwing-static-initialization)
    "https://paper-api.alpaca.markets";

/// Base URL for the Alpaca Market Data API.
inline const std::string kDataBaseURL =  // NOLINT(bugprone-throwing-static-initialization)
    "https://data.alpaca.markets";

/// Base URL for the Alpaca Broker Sandbox API.
inline const std::string kBrokerBaseURLSandbox =  // NOLINT(bugprone-throwing-static-initialization)
    "https://broker-api.sandbox.alpaca.markets";

/// WebSocket URL for the live trading updates stream.
inline const std::string kTradingStreamURLLive =  // NOLINT(bugprone-throwing-static-initialization)
    "wss://api.alpaca.markets/stream";

/// WebSocket URL for the paper trading updates stream.
inline const std::string kTradingStreamURLPaper =  // NOLINT(bugprone-throwing-static-initialization)
    "wss://paper-api.alpaca.markets/stream";

/// WebSocket URL for the IEX Market Data v2 stream.
inline const std::string kMarketDataStreamURLIEX =  // NOLINT(bugprone-throwing-static-initialization)
    "wss://stream.data.alpaca.markets/v2/iex";

/// WebSocket URL for the SIP Market Data v2 stream.
inline const std::string kMarketDataStreamURLSIP =  // NOLINT(bugprone-throwing-static-initialization)
    "wss://stream.data.alpaca.markets/v2/sip";

/// WebSocket URL for the US Crypto Market Data v1beta3 stream.
inline const std::string kCryptoDataStreamURLUS =  // NOLINT(bugprone-throwing-static-initialization)
    "wss://stream.data.alpaca.markets/v1beta3/crypto/us";

/**
 * @brief Retry policy with bounded exponential backoff for idempotent GET requests.
 */
struct RetryConfig {
    /// Additional GET attempts, clamped to 0..100 (0 disables retries).
    int max_retries = 3;

    /// Initial backoff delay before the first retry.
    std::chrono::milliseconds initial_delay{100};

    /// Maximum backoff delay between retries.
    std::chrono::milliseconds max_delay{5000};

    /// Exponential multiplier applied per attempt (for example 2.0 doubles each delay).
    double backoff_multiplier = 2.0;

    /// Return true for HTTP 429 and 5xx status codes; writes are never retried.
    [[nodiscard]] bool shouldRetry(int status_code) const {
        return status_code == 429 || (status_code >= 500 && status_code < 600);
    }

    /**
     * @brief Compute the bounded nonnegative retry delay for a zero-based attempt.
     * @param attempt Zero-based retry attempt index.
     * @return Clamped delay duration in milliseconds.
     */
    [[nodiscard]] std::chrono::milliseconds getDelay(int attempt) const {
        using Milliseconds = std::chrono::milliseconds;
        const Milliseconds cap = std::clamp(max_delay, Milliseconds::zero(), Milliseconds{86400000});
        const Milliseconds initial = std::clamp(initial_delay, Milliseconds::zero(), cap);
        const double multiplier =
            std::isfinite(backoff_multiplier) && backoff_multiplier >= 0 ? backoff_multiplier : 1.0;
        if (attempt <= 0 || initial.count() == 0) {
            return initial;
        }
        const double value = static_cast<double>(initial.count()) * std::pow(multiplier, attempt);
        if (!std::isfinite(value) || value >= static_cast<double>(cap.count())) {
            return cap;
        }
        return Milliseconds{static_cast<Milliseconds::rep>(value)};
    }

    /// Build a retry policy that performs zero retries.
    [[nodiscard]] static RetryConfig noRetries() {
        RetryConfig config;
        config.max_retries = 0;
        return config;
    }

    /// Build the default retry policy (3 retries, 100 ms initial exponential backoff).
    [[nodiscard]] static RetryConfig defaultConfig() { return RetryConfig{}; }
};

/**
 * @brief Network timeout configuration for HTTP and WebSocket connections.
 */
struct TimeoutConfig {
    /// TCP/TLS connection timeout.
    std::chrono::seconds connection_timeout{10};

    /// Socket read timeout after connection establishment.
    std::chrono::seconds read_timeout{30};

    /// Socket write timeout.
    std::chrono::seconds write_timeout{30};

    /// Build the default timeout configuration (10 s connect, 30 s read/write).
    [[nodiscard]] static TimeoutConfig defaultConfig() { return TimeoutConfig{}; }

    /// Build a relaxed timeout configuration for slow networks (30 s connect, 60 s read/write).
    [[nodiscard]] static TimeoutConfig longTimeouts() {
        TimeoutConfig config;
        config.connection_timeout = std::chrono::seconds{30};
        config.read_timeout = std::chrono::seconds{60};
        config.write_timeout = std::chrono::seconds{60};
        return config;
    }
};

/**
 * @brief Runtime credentials, endpoint URLs, and resiliency policies for REST and streaming clients.
 *
 * Accepts both `ALPACA_MARKETS_*` (preferred) and legacy `APCA_*` environment variables.
 */
class Environment {
public:
    /// Default constructor using standard `ALPACA_MARKETS_*` / `APCA_*` variable names.
    Environment() = default;

    /**
     * @brief Construct an Environment reading credentials and URLs from custom variable names.
     * @param api_key_id_env_var Environment variable name for the API key ID.
     * @param api_secret_key_env_var Environment variable name for the API secret key.
     * @param trading_base_url_env_var Optional environment variable for the trading base URL.
     * @param data_base_url_env_var Optional environment variable for the market data base URL.
     * @param trading_stream_url_env_var Optional environment variable for the trading stream URL.
     */
    explicit Environment(std::string api_key_id_env_var, std::string api_secret_key_env_var,
                         std::string trading_base_url_env_var = "", std::string data_base_url_env_var = "",
                         std::string trading_stream_url_env_var = "")
        : api_key_id_env_var_(std::move(api_key_id_env_var)),
          api_secret_key_env_var_(std::move(api_secret_key_env_var)),
          trading_base_url_env_var_(std::move(trading_base_url_env_var)),
          data_base_url_env_var_(std::move(data_base_url_env_var)),
          trading_stream_url_env_var_(std::move(trading_stream_url_env_var)) {}

    /// Parse configured environment variables into this Environment instance.
    Status parse();

    /// Return true once parse() or setCredentials() has populated credentials.
    [[nodiscard]] bool hasBeenParsed() const;

    /// Return the configured API key ID.
    [[nodiscard]] std::string getAPIKeyID() const;

    /// Return the configured API secret key.
    [[nodiscard]] std::string getAPISecretKey() const;

    /// Return the Trading REST base URL including scheme (defaults to paper trading).
    [[nodiscard]] std::string getTradingBaseURL() const;

    /// Return the Market Data REST base URL including scheme.
    [[nodiscard]] std::string getDataBaseURL() const;

    /// Return the Broker/Sandbox REST base URL including scheme.
    [[nodiscard]] std::string getBrokerBaseURL() const;

    /// Return the Trading updates WebSocket URL.
    [[nodiscard]] std::string getTradingStreamURL() const;

    /// Return the Market Data WebSocket URL (defaults to IEX v2).
    [[nodiscard]] std::string getDataStreamURL() const;

    /// Return the hostname component of the Trading base URL.
    [[nodiscard]] std::string getTradingHost() const;

    /// Return the hostname component of the Market Data base URL.
    [[nodiscard]] std::string getDataHost() const;

    /// Return the hostname component of the Broker/Sandbox base URL.
    [[nodiscard]] std::string getBrokerHost() const;

    /// Programmatically set API credentials and populate default URLs if empty.
    void setCredentials(std::string key_id, std::string secret_key);

    /// Override the Trading REST base URL (adds `https://` when scheme is omitted).
    void setTradingBaseURL(const std::string& url);

    /// Override the Market Data REST base URL (adds `https://` when scheme is omitted).
    void setDataBaseURL(const std::string& url);

    /// Override the Broker/Sandbox REST base URL (adds `https://` when scheme is omitted).
    void setBrokerBaseURL(const std::string& url);

    /// Override the Trading updates WebSocket URL.
    void setTradingStreamURL(std::string url);

    /// Override the Market Data WebSocket URL.
    void setDataStreamURL(std::string url);

    /// Return the active GET retry configuration.
    [[nodiscard]] const RetryConfig& getRetryConfig() const { return retry_config_; }

    /// Set the GET retry configuration.
    void setRetryConfig(const RetryConfig& config) { retry_config_ = config; }

    /// Return the active timeout configuration.
    [[nodiscard]] const TimeoutConfig& getTimeoutConfig() const { return timeout_config_; }

    /// Set the timeout configuration.
    void setTimeoutConfig(const TimeoutConfig& config) { timeout_config_ = config; }

private:
    bool parsed_ = false;

    std::string api_key_id_;
    std::string api_secret_key_;
    std::string trading_base_url_;
    std::string data_base_url_;
    std::string broker_base_url_;
    std::string trading_stream_url_;
    std::string data_stream_url_;

    std::string api_key_id_env_var_ = "APCA_API_KEY_ID";
    std::string api_secret_key_env_var_ = "APCA_API_SECRET_KEY";
    std::string trading_base_url_env_var_ = "APCA_API_BASE_URL";
    std::string data_base_url_env_var_ = "APCA_API_DATA_URL";
    std::string trading_stream_url_env_var_ = "ALPACA_MARKETS_STREAM_URL";

    RetryConfig retry_config_;
    TimeoutConfig timeout_config_;
};

}  // namespace alpaca::markets
