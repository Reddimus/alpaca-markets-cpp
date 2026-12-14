#include <alpaca/markets/config.hpp>

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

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
    if (const std::size_t slash = host.find('/'); slash != std::string::npos) {
        host = host.substr(0, slash);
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

const char* readEnv(const std::string& primary, const std::string& fallback) {
    if (!primary.empty()) {
        if (const char* value = std::getenv(primary.c_str()); value != nullptr) {
            return value;
        }
    }
    if (!fallback.empty()) {
        return std::getenv(fallback.c_str());
    }
    return nullptr;
}

}  // namespace

Status Environment::parse() {
    const char* error_suffix = " environment variable not set";

    if (const char* key = readEnv("ALPACA_MARKETS_KEY_ID", api_key_id_env_var_); key != nullptr) {
        api_key_id_ = std::string(key);
    } else {
        return {1, api_key_id_env_var_ + error_suffix};
    }

    if (const char* secret = readEnv("ALPACA_MARKETS_SECRET_KEY", api_secret_key_env_var_); secret != nullptr) {
        api_secret_key_ = std::string(secret);
    } else {
        return {1, api_secret_key_env_var_ + error_suffix};
    }

    if (const char* trading = readEnv("ALPACA_MARKETS_TRADING_URL", trading_base_url_env_var_); trading != nullptr) {
        trading_base_url_ = ensureHttpsScheme(std::string(trading));
    } else {
        std::cerr << "Warning: " << trading_base_url_env_var_ << " not set, defaulting to paper trading URL\n";
        trading_base_url_ = kTradingBaseURLPaper;
    }

    if (const char* data = readEnv("ALPACA_MARKETS_DATA_URL", data_base_url_env_var_); data != nullptr) {
        data_base_url_ = ensureHttpsScheme(std::string(data));
    } else {
        data_base_url_ = kDataBaseURL;
    }

    if (const char* broker = std::getenv("ALPACA_MARKETS_BROKER_URL"); broker != nullptr) {
        broker_base_url_ = ensureHttpsScheme(std::string(broker));
    } else {
        broker_base_url_ = kBrokerBaseURLSandbox;
    }

    if (const char* stream = readEnv(trading_stream_url_env_var_, "ALPACA_MARKETS_STREAM_URL"); stream != nullptr) {
        trading_stream_url_ = std::string(stream);
    } else {
        trading_stream_url_ = deriveStreamURL(trading_base_url_);
    }

    if (const char* data_stream = std::getenv("ALPACA_MARKETS_DATA_STREAM_URL"); data_stream != nullptr) {
        data_stream_url_ = std::string(data_stream);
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
    }
    if (data_stream_url_.empty()) {
        data_stream_url_ = kMarketDataStreamURLIEX;
    }
    parsed_ = true;
}

void Environment::setTradingBaseURL(const std::string& url) {
    trading_base_url_ = ensureHttpsScheme(url);
    if (trading_stream_url_.empty()) {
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
}

void Environment::setDataStreamURL(std::string url) {
    data_stream_url_ = std::move(url);
}

}  // namespace alpaca::markets
