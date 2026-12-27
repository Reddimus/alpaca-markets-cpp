#include <alpaca/markets/config.hpp>

#include <openssl/crypto.h>

#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace alpaca::markets {

namespace {

std::string extractHostname(const std::string& url) {
    std::string host = url;
    if (host.starts_with("https://")) {
        host = host.substr(8);
    } else if (host.starts_with("http://")) {
        host = host.substr(7);
    } else if (host.starts_with("wss://")) {
        host = host.substr(6);
    } else if (host.starts_with("ws://")) {
        host = host.substr(5);
    }
    if (const std::size_t sep = host.find_first_of("/?#"); sep != std::string::npos) {
        host = host.substr(0, sep);
    }
    if (!host.empty() && host.front() == '[') {
        if (const std::size_t close = host.find(']'); close != std::string::npos) {
            return host.substr(0, close + 1);
        }
        return host;
    }
    if (const std::size_t colon = host.find(':'); colon != std::string::npos) {
        host = host.substr(0, colon);
    }
    return host;
}

std::string ensureHttpsScheme(const std::string& url) {
    if (url.empty() || url.find("://") != std::string::npos) {
        return url;
    }
    return "https://" + url;
}

std::string deriveStreamURL(const std::string& base_url) {
    return "wss://" + extractHostname(base_url) + "/stream";
}

std::optional<std::string> readEnvVar(const char* name) {
    if (name == nullptr || *name == '\0') {
        return std::nullopt;
    }
#if defined(_WIN32)
    char* raw = nullptr;
    std::size_t len = 0;
    if (_dupenv_s(&raw, &len, name) != 0 || raw == nullptr) {
        return std::nullopt;
    }
    struct FreeDeleter {
        void operator()(char* ptr) const noexcept { std::free(ptr); }
    };
    std::unique_ptr<char, FreeDeleter> owned(raw);
    if (owned.get()[0] == '\0') {
        return std::nullopt;
    }
    return std::string(owned.get());
#else
    if (const char* value = std::getenv(name); value != nullptr && *value != '\0') {
        return std::string(value);
    }
    return std::nullopt;
#endif
}

std::optional<std::string> readEnv(const std::string& primary, const std::string& fallback) {
    if (std::optional<std::string> value = readEnvVar(primary.c_str()); value.has_value()) {
        return value;
    }
    return readEnvVar(fallback.c_str());
}

std::optional<std::string> resolveConfiguredEnv(const std::string& alpaca_name, const std::string& configured_name,
                                                std::string_view default_apca_name) {
    if (!configured_name.empty() && configured_name != default_apca_name) {
        return readEnv(configured_name, alpaca_name);
    }
    return readEnv(alpaca_name, configured_name);
}

void cleanseString(std::string& value) noexcept {
    if (!value.empty()) {
        OPENSSL_cleanse(value.data(), value.size());
        value.clear();
    }
}

}  // namespace

Environment::~Environment() noexcept {
    cleanseString(api_secret_key_);
}

Environment& Environment::operator=(const Environment& other) {
    if (this == &other) {
        return *this;
    }
    cleanseString(api_secret_key_);
    parsed_ = other.parsed_;
    trading_stream_url_explicit_ = other.trading_stream_url_explicit_;
    api_key_id_ = other.api_key_id_;
    api_secret_key_ = other.api_secret_key_;
    trading_base_url_ = other.trading_base_url_;
    data_base_url_ = other.data_base_url_;
    broker_base_url_ = other.broker_base_url_;
    trading_stream_url_ = other.trading_stream_url_;
    data_stream_url_ = other.data_stream_url_;
    api_key_id_env_var_ = other.api_key_id_env_var_;
    api_secret_key_env_var_ = other.api_secret_key_env_var_;
    trading_base_url_env_var_ = other.trading_base_url_env_var_;
    data_base_url_env_var_ = other.data_base_url_env_var_;
    trading_stream_url_env_var_ = other.trading_stream_url_env_var_;
    retry_config_ = other.retry_config_;
    timeout_config_ = other.timeout_config_;
    return *this;
}

Environment& Environment::operator=(Environment&& other) noexcept {
    if (this == &other) {
        return *this;
    }
    cleanseString(api_secret_key_);
    parsed_ = other.parsed_;
    trading_stream_url_explicit_ = other.trading_stream_url_explicit_;
    api_key_id_ = std::move(other.api_key_id_);
    api_secret_key_ = std::move(other.api_secret_key_);
    trading_base_url_ = std::move(other.trading_base_url_);
    data_base_url_ = std::move(other.data_base_url_);
    broker_base_url_ = std::move(other.broker_base_url_);
    trading_stream_url_ = std::move(other.trading_stream_url_);
    data_stream_url_ = std::move(other.data_stream_url_);
    api_key_id_env_var_ = std::move(other.api_key_id_env_var_);
    api_secret_key_env_var_ = std::move(other.api_secret_key_env_var_);
    trading_base_url_env_var_ = std::move(other.trading_base_url_env_var_);
    data_base_url_env_var_ = std::move(other.data_base_url_env_var_);
    trading_stream_url_env_var_ = std::move(other.trading_stream_url_env_var_);
    retry_config_ = other.retry_config_;
    timeout_config_ = other.timeout_config_;
    return *this;
}

Status Environment::parse() {
    const char* error_suffix = " environment variable not set";

    if (std::optional<std::string> key =
            resolveConfiguredEnv("ALPACA_MARKETS_KEY_ID", api_key_id_env_var_, "APCA_API_KEY_ID");
        key.has_value()) {
        api_key_id_ = std::move(*key);
    } else {
        const std::string& missing =
            api_key_id_env_var_.empty() ? std::string("ALPACA_MARKETS_KEY_ID") : api_key_id_env_var_;
        return {1, missing + error_suffix};
    }

    if (std::optional<std::string> secret =
            resolveConfiguredEnv("ALPACA_MARKETS_SECRET_KEY", api_secret_key_env_var_, "APCA_API_SECRET_KEY");
        secret.has_value()) {
        cleanseString(api_secret_key_);
        api_secret_key_ = std::move(*secret);
    } else {
        const std::string& missing =
            api_secret_key_env_var_.empty() ? std::string("ALPACA_MARKETS_SECRET_KEY") : api_secret_key_env_var_;
        return {1, missing + error_suffix};
    }

    if (std::optional<std::string> trading =
            resolveConfiguredEnv("ALPACA_MARKETS_TRADING_URL", trading_base_url_env_var_, "APCA_API_BASE_URL");
        trading.has_value()) {
        trading_base_url_ = ensureHttpsScheme(*trading);
    } else {
        const std::string_view missing = trading_base_url_env_var_.empty()
                                             ? std::string_view("ALPACA_MARKETS_TRADING_URL")
                                             : std::string_view(trading_base_url_env_var_);
        std::cerr << "Warning: " << missing << " not set, defaulting to paper trading URL\n";
        trading_base_url_ = kTradingBaseURLPaper;
    }

    if (std::optional<std::string> data =
            resolveConfiguredEnv("ALPACA_MARKETS_DATA_URL", data_base_url_env_var_, "APCA_API_DATA_URL");
        data.has_value()) {
        data_base_url_ = ensureHttpsScheme(*data);
    } else {
        data_base_url_ = kDataBaseURL;
    }

    if (std::optional<std::string> broker = readEnvVar("ALPACA_MARKETS_BROKER_URL"); broker.has_value()) {
        broker_base_url_ = ensureHttpsScheme(*broker);
    } else {
        broker_base_url_ = kBrokerBaseURLSandbox;
    }

    if (std::optional<std::string> stream = readEnv(trading_stream_url_env_var_, "ALPACA_MARKETS_STREAM_URL");
        stream.has_value()) {
        trading_stream_url_ = std::move(*stream);
        trading_stream_url_explicit_ = true;
    } else {
        trading_stream_url_ = deriveStreamURL(trading_base_url_);
        trading_stream_url_explicit_ = false;
    }

    if (std::optional<std::string> data_stream = readEnvVar("ALPACA_MARKETS_DATA_STREAM_URL");
        data_stream.has_value()) {
        data_stream_url_ = std::move(*data_stream);
    } else {
        data_stream_url_ = kMarketDataStreamURLIEX;
    }

    parsed_ = true;
    return Status();
}

bool Environment::hasBeenParsed() const {
    return parsed_;
}

std::string Environment::getAPIKeyID() const {
    return api_key_id_;
}

std::string Environment::getAPISecretKey() const {
    return api_secret_key_;
}

std::string Environment::getTradingBaseURL() const {
    return trading_base_url_;
}

std::string Environment::getDataBaseURL() const {
    return data_base_url_;
}

std::string Environment::getBrokerBaseURL() const {
    return broker_base_url_.empty() ? kBrokerBaseURLSandbox : broker_base_url_;
}

std::string Environment::getTradingStreamURL() const {
    return trading_stream_url_;
}

std::string Environment::getDataStreamURL() const {
    return data_stream_url_.empty() ? kMarketDataStreamURLIEX : data_stream_url_;
}

std::string Environment::getTradingHost() const {
    return extractHostname(trading_base_url_);
}

std::string Environment::getDataHost() const {
    return extractHostname(data_base_url_);
}

std::string Environment::getBrokerHost() const {
    return extractHostname(getBrokerBaseURL());
}

void Environment::setCredentials(std::string key_id, std::string secret_key) {
    api_key_id_ = std::move(key_id);
    cleanseString(api_secret_key_);
    api_secret_key_ = std::move(secret_key);
    if (trading_base_url_.empty()) {
        trading_base_url_ = kTradingBaseURLPaper;
    }
    if (data_base_url_.empty()) {
        data_base_url_ = kDataBaseURL;
    }
    if (broker_base_url_.empty()) {
        broker_base_url_ = kBrokerBaseURLSandbox;
    }
    if (trading_stream_url_.empty()) {
        trading_stream_url_ = deriveStreamURL(trading_base_url_);
        trading_stream_url_explicit_ = false;
    }
    if (data_stream_url_.empty()) {
        data_stream_url_ = kMarketDataStreamURLIEX;
    }
    parsed_ = true;
}

void Environment::setTradingBaseURL(const std::string& url) {
    trading_base_url_ = ensureHttpsScheme(url);
    if (!trading_stream_url_explicit_ || trading_stream_url_.empty()) {
        trading_stream_url_ = deriveStreamURL(trading_base_url_);
    }
}

void Environment::setDataBaseURL(const std::string& url) {
    data_base_url_ = ensureHttpsScheme(url);
}

void Environment::setBrokerBaseURL(const std::string& url) {
    broker_base_url_ = ensureHttpsScheme(url);
}

void Environment::setTradingStreamURL(std::string url) {
    trading_stream_url_ = std::move(url);
    trading_stream_url_explicit_ = !trading_stream_url_.empty();
}

void Environment::setDataStreamURL(std::string url) {
    data_stream_url_ = std::move(url);
}

}  // namespace alpaca::markets
