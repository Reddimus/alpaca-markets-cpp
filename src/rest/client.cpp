#include <alpaca/markets/client.hpp>

#include <glaze/glaze.hpp>
#include <glaze/json/generic.hpp>
#include <httplib.h>
#include <openssl/crypto.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "../detail/decimal_validate.hpp"
#include "../detail/model_parse.hpp"

namespace alpaca::markets {

namespace {

constexpr const char* kJSONContentType = "application/json";
constexpr std::size_t kMaxIdleClientsPerHost = 8;
constexpr std::chrono::seconds kIdleClientTtl{45};

enum class HostKind {
    Trading,
    Data,
    Broker,
};

enum class HttpMethod {
    Get,
    Post,
    Put,
    Patch,
    Delete,
};

class ConfiguredClient : public httplib::Client {
public:
    ConfiguredClient(const std::string& base_url, const Environment& environment)
        : httplib::Client(base_url),
          read_timeout_(boundedTimeout(environment.getTimeoutConfig().read_timeout, std::chrono::seconds{30})) {
        const TimeoutConfig& timeout = environment.getTimeoutConfig();
        set_connection_timeout(boundedTimeout(timeout.connection_timeout, std::chrono::seconds{10}));
        set_read_timeout(read_timeout_);
        set_write_timeout(boundedTimeout(timeout.write_timeout, std::chrono::seconds{30}));
        set_payload_max_length(std::size_t{64} * 1024U * 1024U);
        set_follow_location(false);
        set_keep_alive(true);
        enable_server_certificate_verification(true);
        // cpp-httplib can retry after TLS closes without a response, even for an
        // order that was already received. It buffers headers before writing to
        // the socket, so reject a second write within the same SDK attempt.
        set_header_writer([this](httplib::Stream& stream, httplib::Headers& headers) {
            return std::exchange(headers_written_, true) ? -1 : httplib::detail::write_headers(stream, headers);
        });
    }

    void beginAttempt() noexcept { headers_written_ = false; }
    [[nodiscard]] std::chrono::seconds readTimeout() const noexcept { return read_timeout_; }

private:
    static std::chrono::seconds boundedTimeout(std::chrono::seconds value, std::chrono::seconds fallback) {
        return value <= std::chrono::seconds::zero() ? fallback : std::min(value, std::chrono::seconds{86400});
    }

    std::chrono::seconds read_timeout_;
    bool headers_written_ = false;
};

bool isStaleKeepAliveError(httplib::Error err, std::chrono::steady_clock::duration elapsed,
                           std::chrono::seconds read_timeout) noexcept {
    switch (err) {
        case httplib::Error::Connection:
        case httplib::Error::ConnectionClosed:
        case httplib::Error::Write:
        case httplib::Error::SSLConnection:
            return true;
        case httplib::Error::Read: {
            // cpp-httplib reports both immediate peer-closed EOF and read timeouts as Error::Read;
            // only treat fast read failures well below read_timeout as stale keep-alive sockets.
            const std::chrono::milliseconds timeout_ms =
                std::chrono::duration_cast<std::chrono::milliseconds>(read_timeout);
            const std::chrono::milliseconds margin = std::min(timeout_ms / 4, std::chrono::milliseconds{250});
            return elapsed < (timeout_ms - margin);
        }
        default:
            return false;
    }
}

std::string encodeComponent(std::string_view value) {
    constexpr char kHex[] = "0123456789ABCDEF";
    std::string encoded;
    encoded.reserve(value.size());
    for (const unsigned char c : value) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' ||
            c == '.' || c == '~') {
            encoded.push_back(static_cast<char>(c));
        } else {
            encoded.push_back('%');
            encoded.push_back(kHex[c >> 4U]);
            encoded.push_back(kHex[c & 15U]);
        }
    }
    return encoded;
}

std::string joinCSV(const std::vector<std::string>& items) {
    std::string joined;
    for (std::size_t i = 0; i < items.size(); ++i) {
        if (i > 0) {
            joined.push_back(',');
        }
        joined += items[i];
    }
    return joined;
}

std::string appendQuery(const std::string& base_path, const httplib::Params& params) {
    if (params.empty()) {
        return base_path;
    }
    return base_path + "?" + httplib::detail::params_to_query_str(params);
}

httplib::Params buildTimeRangeParams(const std::string& start, const std::string& end, unsigned int limit,
                                     const std::string& page_token) {
    httplib::Params params;
    if (!start.empty()) {
        params.insert({"start", start});
    }
    if (!end.empty()) {
        params.insert({"end", end});
    }
    if (limit > 0) {
        params.insert({"limit", std::to_string(limit)});
    }
    if (!page_token.empty()) {
        params.insert({"page_token", page_token});
    }
    return params;
}

bool hasInvalidHeaderChars(std::string_view value) noexcept {
    for (const unsigned char c : value) {
        if (c == '\r' || c == '\n' || c == '\0' || (c < 0x20U && c != '\t') || c == 0x7FU) {
            return true;
        }
    }
    return false;
}

httplib::Headers makeHeaders(const Environment& environment) {
    return {
        {"APCA-API-KEY-ID", environment.getAPIKeyID()},
        {"APCA-API-SECRET-KEY", environment.getAPISecretKey()},
    };
}

APIError parseAPIError(int status_code, const std::string& body) {
    int api_code = 0;
    std::string message = body;

    glz::generic_u64 root{};
    if (glz::error_ctx ec = glz::read<json_detail::kReadOptions>(root, body); !ec && root.is_object()) {
        const glz::generic_u64::object_t& obj = root.get_object();
        int parsed_code = 0;
        if (json_detail::obj_get_int(obj, "code", parsed_code)) {
            api_code = parsed_code;
        }
        std::string parsed_msg;
        if (json_detail::obj_get_string(obj, "message", parsed_msg)) {
            message = std::move(parsed_msg);
        }
    }

    return {status_code, api_code, std::move(message), body};
}

Status makeErrorStatus(const std::string& endpoint, int status_code, const std::string& body) {
    const APIError err = parseAPIError(status_code, body);
    return {1, "Call to " + endpoint + " failed: " + err.what()};
}

std::string makeCryptoUrl(const std::string& path, CryptoFeed feed) {
    return "/v1beta3/crypto/" + cryptoFeedToString(feed) + path;
}

std::string makeWatchlistBody(const std::string& name, const std::vector<std::string>& symbols) {
    glz::generic_u64 body_obj = glz::generic_u64::object_t{};
    glz::generic_u64::object_t& obj = body_obj.get_object();
    obj["name"] = name;
    glz::generic_u64 arr = glz::generic_u64::array_t{};
    glz::generic_u64::array_t& items = arr.get_array();
    items.reserve(symbols.size());
    for (const std::string& symbol : symbols) {
        items.emplace_back(symbol);
    }
    obj["symbols"] = std::move(arr);
    std::string out;
    (void)glz::write_json(body_obj, out);
    return out;
}

}  // namespace

struct Client::TransportPool {
    struct IdleClient {
        std::unique_ptr<ConfiguredClient> client;
        std::chrono::steady_clock::time_point last_used;
    };

    struct HostPool {
        std::string base_url;
        std::mutex mutex;
        std::vector<IdleClient> idle;
    };

    class ScopedLease {
    public:
        ScopedLease(HostPool& pool, std::unique_ptr<ConfiguredClient> client)
            : pool_(pool), client_(std::move(client)) {}

        ~ScopedLease() noexcept {
            if (client_ == nullptr) {
                return;
            }
            try {
                const std::lock_guard<std::mutex> lock(pool_.mutex);
                if (pool_.idle.size() < kMaxIdleClientsPerHost) {
                    pool_.idle.push_back(IdleClient{std::move(client_), std::chrono::steady_clock::now()});
                }
            } catch (...) {
                client_.reset();
            }
        }

        ScopedLease(const ScopedLease&) = delete;
        ScopedLease& operator=(const ScopedLease&) = delete;

        ConfiguredClient& get() { return *client_; }
        void replace(std::unique_ptr<ConfiguredClient> fresh) noexcept { client_ = std::move(fresh); }
        void discard() { client_.reset(); }

    private:
        HostPool& pool_;
        std::unique_ptr<ConfiguredClient> client_;
    };

    explicit TransportPool(const Environment& env)
        : environment(env),
          invalid_credentials(hasInvalidHeaderChars(env.getAPIKeyID()) || hasInvalidHeaderChars(env.getAPISecretKey())),
          headers(invalid_credentials ? httplib::Headers{} : makeHeaders(env)) {
        trading.base_url = env.getTradingBaseURL();
        trading.idle.reserve(kMaxIdleClientsPerHost);
        data.base_url = env.getDataBaseURL();
        data.idle.reserve(kMaxIdleClientsPerHost);
        broker.base_url = env.getBrokerBaseURL();
        broker.idle.reserve(kMaxIdleClientsPerHost);
    }

    ~TransportPool() noexcept {
        for (httplib::Headers::value_type& entry : headers) {
            if (entry.first == "APCA-API-SECRET-KEY" && !entry.second.empty()) {
                OPENSSL_cleanse(entry.second.data(), entry.second.size());
                entry.second.clear();
            }
        }
    }

    TransportPool(const TransportPool&) = delete;
    TransportPool& operator=(const TransportPool&) = delete;
    TransportPool(TransportPool&&) = delete;
    TransportPool& operator=(TransportPool&&) = delete;

    HostPool& poolFor(HostKind host) {
        switch (host) {
            case HostKind::Trading:
                return trading;
            case HostKind::Data:
                return data;
            case HostKind::Broker:
                return broker;
        }
        return trading;
    }

    ScopedLease acquire(HostKind host) {
        HostPool& pool = poolFor(host);
        std::unique_ptr<ConfiguredClient> client;
        const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
        {
            const std::lock_guard<std::mutex> lock(pool.mutex);
            std::erase_if(pool.idle,
                          [now](const IdleClient& entry) { return (now - entry.last_used) > kIdleClientTtl; });
            if (!pool.idle.empty()) {
                client = std::move(pool.idle.back().client);
                pool.idle.pop_back();
            }
        }
        if (client == nullptr) {
            client = std::make_unique<ConfiguredClient>(pool.base_url, environment);
        }
        return {pool, std::move(client)};
    }

    Expected<httplib::Response> sendGet(HostKind host, const std::string& path) {
        if (invalid_credentials) {
            return std::unexpected<Status>(Status(1, "Invalid API credentials: control characters are not allowed"));
        }
        ScopedLease lease = acquire(host);
        const RetryConfig& retry = environment.getRetryConfig();
        const int retries = std::clamp(retry.max_retries, 0, 100);
        bool reconnected = false;
        for (int attempt = 0;; ++attempt) {
            // A retryable response can leave even a brand-new lease with an open socket.
            const bool can_reconnect = attempt < retries && !reconnected && lease.get().is_socket_open() != 0;
            lease.get().beginAttempt();
            const std::chrono::steady_clock::time_point attempt_start = std::chrono::steady_clock::now();
            httplib::Result resp = lease.get().Get(path, headers);
            const std::chrono::steady_clock::duration elapsed = std::chrono::steady_clock::now() - attempt_start;
            if (!resp && can_reconnect && isStaleKeepAliveError(resp.error(), elapsed, lease.get().readTimeout())) {
                HostPool& pool = poolFor(host);
                lease.replace(std::make_unique<ConfiguredClient>(pool.base_url, environment));
                reconnected = true;
                continue;
            }
            if (!resp) {
                lease.discard();
                return std::unexpected<Status>(Status(1, "Call to " + path + " returned an empty response"));
            }
            if (!retry.shouldRetry(resp->status) || attempt >= retries) {
                return std::move(resp.value());
            }
            const std::string retry_after = resp->get_header_value("Retry-After");
            std::uint64_t seed =
                static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()) ^
                (static_cast<std::uint64_t>(attempt) + 1ULL);
            if (seed == 0ULL) {
                seed = 1ULL;
            }
            std::this_thread::sleep_for(retry.getDelayWithRetryAfter(attempt, retry_after, seed));
        }
    }

    Expected<httplib::Response> send(HostKind host, HttpMethod method, const std::string& path,
                                     const std::string& body = "") {
        if (method == HttpMethod::Get) {
            return sendGet(host, path);
        }
        if (invalid_credentials) {
            return std::unexpected<Status>(Status(1, "Invalid API credentials: control characters are not allowed"));
        }
        ScopedLease lease = acquire(host);
        lease.get().beginAttempt();
        httplib::Result resp;
        switch (method) {
            case HttpMethod::Post:
                resp = lease.get().Post(path, headers, body, kJSONContentType);
                break;
            case HttpMethod::Put:
                resp = lease.get().Put(path, headers, body, kJSONContentType);
                break;
            case HttpMethod::Patch:
                resp = lease.get().Patch(path, headers, body, kJSONContentType);
                break;
            case HttpMethod::Delete:
                resp = lease.get().Delete(path, headers);
                break;
            case HttpMethod::Get:
                break;
        }
        if (!resp) {
            lease.discard();
            return std::unexpected<Status>(Status(1, "Call to " + path + " returned an empty response"));
        }
        return std::move(resp.value());
    }

    Expected<std::string> sendExpectStatus(HostKind host, HttpMethod method, const std::string& path,
                                           const std::string& body = "", int alt_ok_status = 200) {
        Expected<httplib::Response> resp = send(host, method, path, body);
        if (!resp.has_value()) {
            return std::unexpected<Status>(std::move(resp.error()));
        }
        if (resp->status != 200 && resp->status != alt_ok_status) {
            return std::unexpected<Status>(makeErrorStatus(path, resp->status, resp->body));
        }
        return std::move(resp->body);
    }

    template <class T>
    std::pair<Status, T> fetchModel(HostKind host, HttpMethod method, const std::string& path,
                                    const std::string& body = "") {
        T model;
        Expected<std::string> payload = sendExpectStatus(host, method, path, body);
        if (!payload.has_value()) {
            return std::make_pair(std::move(payload.error()), std::move(model));
        }
        Status status = model.fromJSON(*payload);
        return std::make_pair(std::move(status), std::move(model));
    }

    template <class T>
    std::pair<Status, std::vector<T>> fetchRootArray(HostKind host, HttpMethod method, const std::string& path,
                                                     const char* label, const char* item_tag, int alt_ok_status = 200) {
        std::vector<T> items;
        Expected<std::string> payload = sendExpectStatus(host, method, path, "", alt_ok_status);
        if (!payload.has_value()) {
            return std::make_pair(std::move(payload.error()), std::move(items));
        }
        glz::generic_u64 root{};
        if (Status parse_status = json_detail::parseJsonRoot(*payload, label, root); !parse_status.ok()) {
            return std::make_pair(std::move(parse_status), std::move(items));
        }
        Status walk_status = json_detail::parseRootArray(root, item_tag, items);
        return std::make_pair(std::move(walk_status), std::move(items));
    }

    template <class T>
    std::pair<Status, std::map<std::string, T>> fetchObjectMap(HostKind host, const std::string& path,
                                                               std::string_view key, const char* label,
                                                               const char* item_tag) {
        std::map<std::string, T> items;
        Expected<std::string> payload = sendExpectStatus(host, HttpMethod::Get, path);
        if (!payload.has_value()) {
            return std::make_pair(std::move(payload.error()), std::move(items));
        }
        glz::generic_u64 root{};
        if (Status parse_status = json_detail::parseJsonRoot(*payload, label, root); !parse_status.ok()) {
            return std::make_pair(std::move(parse_status), std::move(items));
        }
        if (!root.is_object()) {
            return std::make_pair(Status(1, std::string("Expected JSON object for ") + label), std::move(items));
        }
        Status walk_status = json_detail::parseObjectMap(root.get_object(), key, item_tag, items);
        if (!walk_status.ok()) {
            return std::make_pair(std::move(walk_status), std::move(items));
        }
        return std::make_pair(Status(), std::move(items));
    }

    template <class T>
    std::pair<Status, T> fetchCryptoSingle(const std::string& endpoint, const std::string& outer_key,
                                           const std::string& symbol, const char* item_tag,
                                           const std::string& not_found_msg, CryptoFeed feed) {
        T model;
        if (symbol.empty()) {
            return std::make_pair(Status(1, "Symbol must be non-empty"), std::move(model));
        }
        const std::string url = makeCryptoUrl(endpoint + "?symbols=" + encodeComponent(symbol), feed);
        Expected<std::string> payload = sendExpectStatus(HostKind::Data, HttpMethod::Get, url);
        if (!payload.has_value()) {
            return std::make_pair(std::move(payload.error()), std::move(model));
        }
        Status status =
            json_detail::parseSymbolFromObjectMap(*payload, outer_key, symbol, item_tag, model, not_found_msg);
        return std::make_pair(std::move(status), std::move(model));
    }

    template <class T>
    std::pair<Status, std::map<std::string, T>> fetchCryptoMulti(const std::string& endpoint,
                                                                 const std::string& outer_key,
                                                                 const std::vector<std::string>& symbols,
                                                                 const char* label, const char* item_tag,
                                                                 CryptoFeed feed) {
        const std::string url =
            makeCryptoUrl(endpoint + "?" + httplib::detail::params_to_query_str({{"symbols", joinCSV(symbols)}}), feed);
        return fetchObjectMap<T>(HostKind::Data, url, outer_key, label, item_tag);
    }

    Environment environment;
    bool invalid_credentials = false;
    httplib::Headers headers;
    HostPool trading;
    HostPool data;
    HostPool broker;
};

Client::Client(Environment& environment) {
    if (!environment.hasBeenParsed()) {
        if (Status s = environment.parse(); !s.ok()) {
            std::cerr << "Error parsing the environment: " << s.getMessage() << '\n';
        }
    }
    environment_ = environment;
    pool_ = std::make_shared<TransportPool>(environment_);
}

Client::Client(const Environment& environment)  // NOLINT(modernize-pass-by-value)
    : environment_(environment), pool_(std::make_shared<TransportPool>(environment_)) {}

// ==================== Account ====================

std::pair<Status, Account> Client::getAccount() const {
    return pool_->fetchModel<Account>(HostKind::Trading, HttpMethod::Get, "/v2/account");
}

std::pair<Status, AccountConfigurations> Client::getAccountConfigurations() const {
    return pool_->fetchModel<AccountConfigurations>(HostKind::Trading, HttpMethod::Get, "/v2/account/configurations");
}

std::pair<Status, AccountConfigurations> Client::updateAccountConfigurations(bool no_shorting,
                                                                             const std::string& dtbp_check,
                                                                             const std::string& trade_confirm_email,
                                                                             bool suspend_trade) const {
    glz::generic_u64 body_obj = glz::generic_u64::object_t{};
    glz::generic_u64::object_t& obj = body_obj.get_object();
    obj["no_shorting"] = no_shorting;
    obj["dtbp_check"] = dtbp_check;
    obj["trade_confirm_email"] = trade_confirm_email;
    obj["suspend_trade"] = suspend_trade;
    std::string body;
    (void)glz::write_json(body_obj, body);
    return pool_->fetchModel<AccountConfigurations>(HostKind::Trading, HttpMethod::Patch, "/v2/account/configurations",
                                                    body);
}

std::pair<Status, std::vector<std::variant<TradeActivity, NonTradeActivity>>> Client::getAccountActivity(
    const std::vector<std::string>& activity_types) const {
    std::vector<std::variant<TradeActivity, NonTradeActivity>> activities;

    std::string url = "/v2/account/activities";
    if (!activity_types.empty()) {
        url += "?activity_types=" + encodeComponent(joinCSV(activity_types));
    }

    Expected<std::string> payload = pool_->sendExpectStatus(HostKind::Trading, HttpMethod::Get, url);
    if (!payload.has_value()) {
        return std::make_pair(std::move(payload.error()), std::move(activities));
    }

    glz::generic_u64 root{};
    if (Status s = json_detail::parseJsonRoot(*payload, "activities", root); !s.ok()) {
        return std::make_pair(std::move(s), std::move(activities));
    }
    if (!root.is_array()) {
        return std::make_pair(Status(1, "Expected array of activities"), std::move(activities));
    }

    const glz::generic_u64::array_t& arr = root.get_array();
    activities.reserve(arr.size());
    for (const glz::generic_u64& elem : arr) {
        if (!elem.is_object()) {
            return std::make_pair(Status(1, "Activity entry wasn't an object"), std::move(activities));
        }
        const glz::generic_u64::object_t& obj = elem.get_object();
        std::string activity_type;
        if (!json_detail::obj_get_string(obj, "activity_type", activity_type)) {
            return std::make_pair(Status(1, "Activity didn't have activity_type attribute"), std::move(activities));
        }
        if (activity_type == "FILL") {
            TradeActivity activity;
            if (Status s = json_detail::parseObject(obj, activity); !s.ok()) {
                return std::make_pair(std::move(s), std::move(activities));
            }
            activities.emplace_back(std::move(activity));
        } else {
            NonTradeActivity activity;
            if (Status s = json_detail::parseObject(obj, activity); !s.ok()) {
                return std::make_pair(std::move(s), std::move(activities));
            }
            activities.emplace_back(std::move(activity));
        }
    }
    return std::make_pair(Status(), std::move(activities));
}

// ==================== Orders ====================

std::pair<Status, Order> Client::getOrder(const std::string& id, bool nested) const {
    if (id.empty()) {
        return std::make_pair(Status(1, "Order ID must be non-empty"), Order{});
    }
    std::string url = "/v2/orders/" + encodeComponent(id);
    if (nested) {
        url += "?nested=true";
    }
    return pool_->fetchModel<Order>(HostKind::Trading, HttpMethod::Get, url);
}

std::pair<Status, Order> Client::getOrderByClientOrderID(const std::string& client_order_id) const {
    if (client_order_id.empty()) {
        return std::make_pair(Status(1, "Client order ID must be non-empty"), Order{});
    }
    const std::string url = "/v2/orders:by_client_order_id?client_order_id=" + encodeComponent(client_order_id);
    return pool_->fetchModel<Order>(HostKind::Trading, HttpMethod::Get, url);
}

std::pair<Status, std::vector<Order>> Client::getOrders(ActionStatus status, int limit, const std::string& after,
                                                        const std::string& until, OrderDirection direction,
                                                        bool nested) const {
    httplib::Params params{
        {"status", actionStatusToString(status)},
        {"limit", std::to_string(limit)},
        {"direction", orderDirectionToString(direction)},
    };
    if (!after.empty()) {
        params.insert({"after", after});
    }
    if (!until.empty()) {
        params.insert({"until", until});
    }
    if (nested) {
        params.insert({"nested", "true"});
    }
    return pool_->fetchRootArray<Order>(HostKind::Trading, HttpMethod::Get, appendQuery("/v2/orders", params), "orders",
                                        "order");
}

std::pair<Status, Order> Client::submitOrder(const OrderRequest& request) const {
    Expected<std::string> body = serializeOrderRequest(request);
    if (!body.has_value()) {
        return std::make_pair(std::move(body.error()), Order{});
    }
    return pool_->fetchModel<Order>(HostKind::Trading, HttpMethod::Post, "/v2/orders", *body);
}

std::pair<Status, Order> Client::submitOrder(const std::string& symbol, int quantity, OrderSide side, OrderType type,
                                             OrderTimeInForce tif, const std::string& limit_price,
                                             const std::string& stop_price, bool extended_hours,
                                             const std::string& client_order_id, OrderClass order_class,
                                             TakeProfitParams* take_profit_params, StopLossParams* stop_loss_params,
                                             const std::string& trail_price, const std::string& trail_percent) const {
    OrderRequest req;
    req.symbol = symbol;
    req.qty = std::to_string(quantity);
    req.side = side;
    req.type = type;
    req.time_in_force = tif;
    req.limit_price = limit_price;
    req.stop_price = stop_price;
    req.extended_hours = extended_hours;
    req.client_order_id = client_order_id;
    req.order_class = order_class;
    req.trail_price = trail_price;
    req.trail_percent = trail_percent;
    if (take_profit_params != nullptr) {
        req.take_profit = *take_profit_params;
    }
    if (stop_loss_params != nullptr) {
        req.stop_loss = *stop_loss_params;
    }
    return submitOrder(req);
}

std::pair<Status, Order> Client::submitNotionalOrder(const std::string& symbol, const std::string& notional,
                                                     OrderSide side, OrderType type, OrderTimeInForce tif,
                                                     const std::string& limit_price, bool extended_hours,
                                                     const std::string& client_order_id) const {
    OrderRequest req;
    req.symbol = symbol;
    req.notional = notional;
    req.side = side;
    req.type = type;
    req.time_in_force = tif;
    req.limit_price = limit_price;
    req.extended_hours = extended_hours;
    req.client_order_id = client_order_id;
    return submitOrder(req);
}

std::pair<Status, Order> Client::replaceOrder(const std::string& id, const ReplaceOrderRequest& request) const {
    if (id.empty()) {
        return std::make_pair(Status(1, "Order ID must be non-empty"), Order{});
    }
    Expected<std::string> body = serializeReplaceOrderRequest(request);
    if (!body.has_value()) {
        return std::make_pair(std::move(body.error()), Order{});
    }
    return pool_->fetchModel<Order>(HostKind::Trading, HttpMethod::Patch, "/v2/orders/" + encodeComponent(id), *body);
}

std::pair<Status, Order> Client::replaceOrder(const std::string& id, int quantity, OrderTimeInForce tif,
                                              const std::string& limit_price, const std::string& stop_price,
                                              const std::string& client_order_id) const {
    ReplaceOrderRequest req;
    req.qty = std::to_string(quantity);
    req.time_in_force = tif;
    req.limit_price = limit_price;
    req.stop_price = stop_price;
    req.client_order_id = client_order_id;
    return replaceOrder(id, req);
}

std::pair<Status, std::vector<Order>> Client::cancelOrders() const {
    return pool_->fetchRootArray<Order>(HostKind::Trading, HttpMethod::Delete, "/v2/orders", "orders", "order", 207);
}

std::pair<Status, Order> Client::cancelOrder(const std::string& id) const {
    if (id.empty()) {
        return std::make_pair(Status(1, "Order ID must be non-empty"), Order{});
    }
    const std::string url = "/v2/orders/" + encodeComponent(id);
    Expected<httplib::Response> resp = pool_->send(HostKind::Trading, HttpMethod::Delete, url);
    if (!resp.has_value()) {
        return std::make_pair(std::move(resp.error()), Order{});
    }
    if (resp->status == 204) {
        return getOrder(id);
    }
    if (resp->status != 200) {
        return std::make_pair(makeErrorStatus(url, resp->status, resp->body), Order{});
    }
    Order order;
    Status status = order.fromJSON(resp->body);
    return std::make_pair(std::move(status), std::move(order));
}

// ==================== Positions ====================

std::pair<Status, std::vector<Position>> Client::getPositions() const {
    return pool_->fetchRootArray<Position>(HostKind::Trading, HttpMethod::Get, "/v2/positions", "positions",
                                           "position");
}

std::pair<Status, Position> Client::getPosition(const std::string& symbol) const {
    if (symbol.empty()) {
        return std::make_pair(Status(1, "Position symbol must be non-empty"), Position{});
    }
    return pool_->fetchModel<Position>(HostKind::Trading, HttpMethod::Get, "/v2/positions/" + encodeComponent(symbol));
}

std::pair<Status, std::vector<Position>> Client::closePositions() const {
    return pool_->fetchRootArray<Position>(HostKind::Trading, HttpMethod::Delete, "/v2/positions", "positions",
                                           "position", 207);
}

std::pair<Status, Position> Client::closePosition(const std::string& symbol) const {
    return closePosition(symbol, "", "");
}

std::pair<Status, Position> Client::closePosition(const std::string& symbol, const std::string& qty,
                                                  const std::string& percentage) const {
    if (symbol.empty()) {
        return std::make_pair(Status(1, "Position symbol must be non-empty"), Position{});
    }
    if (!qty.empty() && !percentage.empty()) {
        return std::make_pair(Status(1, "closePosition cannot specify both qty and percentage"), Position{});
    }
    if (!qty.empty() && !detail::isValidPositiveDecimal(qty)) {
        return std::make_pair(Status(1, "closePosition qty must be a positive decimal string"), Position{});
    }
    if (!percentage.empty() && !detail::isValidPercentage(percentage)) {
        return std::make_pair(Status(1, "closePosition percentage must be a positive percentage <= 100"), Position{});
    }
    httplib::Params params;
    if (!qty.empty()) {
        params.insert({"qty", qty});
    }
    if (!percentage.empty()) {
        params.insert({"percentage", percentage});
    }
    const std::string url = appendQuery("/v2/positions/" + encodeComponent(symbol), params);
    Expected<httplib::Response> resp = pool_->send(HostKind::Trading, HttpMethod::Delete, url);
    if (!resp.has_value()) {
        return std::make_pair(std::move(resp.error()), Position{});
    }
    if (resp->status == 204) {
        return getPosition(symbol);
    }
    if (resp->status != 200) {
        return std::make_pair(makeErrorStatus(url, resp->status, resp->body), Position{});
    }
    Position position;
    Status status = position.fromJSON(resp->body);
    return std::make_pair(std::move(status), std::move(position));
}

Status Client::exerciseOptionPosition(const std::string& symbol_or_contract_id) const {
    if (symbol_or_contract_id.empty()) {
        return {1, "Option symbol or contract ID must be non-empty"};
    }
    const std::string url = "/v2/positions/" + encodeComponent(symbol_or_contract_id) + "/exercise";
    Expected<std::string> payload = pool_->sendExpectStatus(HostKind::Trading, HttpMethod::Post, url, "", 204);
    if (!payload.has_value()) {
        return std::move(payload.error());
    }
    return Status();
}

// ==================== Assets ====================

std::pair<Status, std::vector<Asset>> Client::getAssets(ActionStatus asset_status, AssetClass asset_class) const {
    const httplib::Params params{
        {"status", actionStatusToString(asset_status)},
        {"asset_class", assetClassToString(asset_class)},
    };
    return pool_->fetchRootArray<Asset>(HostKind::Trading, HttpMethod::Get, appendQuery("/v2/assets", params), "assets",
                                        "asset");
}

std::pair<Status, Asset> Client::getAsset(const std::string& symbol) const {
    if (symbol.empty()) {
        return std::make_pair(Status(1, "Asset symbol must be non-empty"), Asset{});
    }
    return pool_->fetchModel<Asset>(HostKind::Trading, HttpMethod::Get, "/v2/assets/" + encodeComponent(symbol));
}

// ==================== Clock & Calendar ====================

std::pair<Status, Clock> Client::getClock() const {
    return pool_->fetchModel<Clock>(HostKind::Trading, HttpMethod::Get, "/v2/clock");
}

std::pair<Status, std::vector<Date>> Client::getCalendar(const std::string& start, const std::string& end) const {
    const std::string url = "/v2/calendar?start=" + encodeComponent(start) + "&end=" + encodeComponent(end);
    return pool_->fetchRootArray<Date>(HostKind::Trading, HttpMethod::Get, url, "calendar", "calendar date");
}

// ==================== Watchlists ====================

std::pair<Status, std::vector<Watchlist>> Client::getWatchlists() const {
    return pool_->fetchRootArray<Watchlist>(HostKind::Trading, HttpMethod::Get, "/v2/watchlists", "watchlists",
                                            "watchlist");
}

std::pair<Status, Watchlist> Client::getWatchlist(const std::string& id) const {
    if (id.empty()) {
        return std::make_pair(Status(1, "Watchlist ID must be non-empty"), Watchlist{});
    }
    return pool_->fetchModel<Watchlist>(HostKind::Trading, HttpMethod::Get, "/v2/watchlists/" + encodeComponent(id));
}

std::pair<Status, Watchlist> Client::createWatchlist(const std::string& name,
                                                     const std::vector<std::string>& symbols) const {
    return pool_->fetchModel<Watchlist>(HostKind::Trading, HttpMethod::Post, "/v2/watchlists",
                                        makeWatchlistBody(name, symbols));
}

std::pair<Status, Watchlist> Client::updateWatchlist(const std::string& id, const std::string& name,
                                                     const std::vector<std::string>& symbols) const {
    if (id.empty()) {
        return std::make_pair(Status(1, "Watchlist ID must be non-empty"), Watchlist{});
    }
    return pool_->fetchModel<Watchlist>(HostKind::Trading, HttpMethod::Put, "/v2/watchlists/" + encodeComponent(id),
                                        makeWatchlistBody(name, symbols));
}

Status Client::deleteWatchlist(const std::string& id) const {
    if (id.empty()) {
        return {1, "Watchlist ID must be non-empty"};
    }
    const std::string url = "/v2/watchlists/" + encodeComponent(id);
    Expected<std::string> payload = pool_->sendExpectStatus(HostKind::Trading, HttpMethod::Delete, url, "", 204);
    if (!payload.has_value()) {
        return std::move(payload.error());
    }
    return Status();
}

std::pair<Status, Watchlist> Client::addSymbolToWatchlist(const std::string& id, const std::string& symbol) const {
    if (id.empty()) {
        return std::make_pair(Status(1, "Watchlist ID must be non-empty"), Watchlist{});
    }
    if (symbol.empty()) {
        return std::make_pair(Status(1, "Watchlist symbol must be non-empty"), Watchlist{});
    }
    glz::generic_u64 body_obj = glz::generic_u64::object_t{};
    body_obj.get_object()["symbol"] = symbol;
    std::string body;
    (void)glz::write_json(body_obj, body);
    return pool_->fetchModel<Watchlist>(HostKind::Trading, HttpMethod::Post, "/v2/watchlists/" + encodeComponent(id),
                                        body);
}

std::pair<Status, Watchlist> Client::removeSymbolFromWatchlist(const std::string& id, const std::string& symbol) const {
    if (id.empty()) {
        return std::make_pair(Status(1, "Watchlist ID must be non-empty"), Watchlist{});
    }
    if (symbol.empty()) {
        return std::make_pair(Status(1, "Watchlist symbol must be non-empty"), Watchlist{});
    }
    const std::string url = "/v2/watchlists/" + encodeComponent(id) + "/" + encodeComponent(symbol);
    return pool_->fetchModel<Watchlist>(HostKind::Trading, HttpMethod::Delete, url);
}

// ==================== Portfolio ====================

std::pair<Status, PortfolioHistory> Client::getPortfolioHistory(const std::string& period, const std::string& timeframe,
                                                                const std::string& date_end,
                                                                bool extended_hours) const {
    httplib::Params params;
    if (!period.empty()) {
        params.insert({"period", period});
    }
    if (!timeframe.empty()) {
        params.insert({"timeframe", timeframe});
    }
    if (!date_end.empty()) {
        params.insert({"date_end", date_end});
    }
    if (extended_hours) {
        params.insert({"extended_hours", "true"});
    }
    return pool_->fetchModel<PortfolioHistory>(HostKind::Trading, HttpMethod::Get,
                                               appendQuery("/v2/account/portfolio/history", params));
}

// ==================== Market Data (v2) ====================

std::pair<Status, Bars> Client::getBars(const std::vector<std::string>& symbols, const std::string& start,
                                        const std::string& end, const std::string& timeframe, unsigned int limit,
                                        const std::string& page_token) const {
    httplib::Params params = buildTimeRangeParams(start, end, limit, page_token);
    params.insert({"symbols", joinCSV(symbols)});
    params.insert({"timeframe", timeframe});
    return pool_->fetchModel<Bars>(HostKind::Data, HttpMethod::Get, appendQuery("/v2/stocks/bars", params));
}

std::pair<Status, LatestTrade> Client::getLatestTrade(const std::string& symbol) const {
    if (symbol.empty()) {
        return std::make_pair(Status(1, "Symbol must be non-empty"), LatestTrade{});
    }
    return pool_->fetchModel<LatestTrade>(HostKind::Data, HttpMethod::Get,
                                          "/v2/stocks/" + encodeComponent(symbol) + "/trades/latest");
}

std::pair<Status, LatestQuote> Client::getLatestQuote(const std::string& symbol) const {
    if (symbol.empty()) {
        return std::make_pair(Status(1, "Symbol must be non-empty"), LatestQuote{});
    }
    return pool_->fetchModel<LatestQuote>(HostKind::Data, HttpMethod::Get,
                                          "/v2/stocks/" + encodeComponent(symbol) + "/quotes/latest");
}

std::pair<Status, std::map<std::string, Trade>> Client::getLatestTrades(const std::vector<std::string>& symbols) const {
    const std::string url = appendQuery("/v2/stocks/trades/latest", {{"symbols", joinCSV(symbols)}});
    return pool_->fetchObjectMap<Trade>(HostKind::Data, url, "trades", "latest trades", "trade");
}

std::pair<Status, std::map<std::string, Quote>> Client::getLatestQuotes(const std::vector<std::string>& symbols) const {
    const std::string url = appendQuery("/v2/stocks/quotes/latest", {{"symbols", joinCSV(symbols)}});
    return pool_->fetchObjectMap<Quote>(HostKind::Data, url, "quotes", "latest quotes", "quote");
}

// ==================== Corporate Actions ====================

std::pair<Status, std::vector<Announcement>> Client::getAnnouncements(
    const std::vector<std::string>& ca_types, const std::string& since, const std::string& until,
    const std::string& symbol, const std::string& cusip, const std::string& date_type) const {
    httplib::Params params;
    if (!ca_types.empty()) {
        params.insert({"ca_types", joinCSV(ca_types)});
    }
    if (!since.empty()) {
        params.insert({"since", since});
    }
    if (!until.empty()) {
        params.insert({"until", until});
    }
    if (!symbol.empty()) {
        params.insert({"symbol", symbol});
    }
    if (!cusip.empty()) {
        params.insert({"cusip", cusip});
    }
    if (!date_type.empty()) {
        params.insert({"date_type", date_type});
    }
    return pool_->fetchRootArray<Announcement>(HostKind::Trading, HttpMethod::Get,
                                               appendQuery("/v2/corporate_actions/announcements", params),
                                               "announcements", "announcement");
}

std::pair<Status, Announcement> Client::getAnnouncement(const std::string& id) const {
    if (id.empty()) {
        return std::make_pair(Status(1, "Announcement ID must be non-empty"), Announcement{});
    }
    return pool_->fetchModel<Announcement>(HostKind::Trading, HttpMethod::Get,
                                           "/v2/corporate_actions/announcements/" + encodeComponent(id));
}

// ==================== Options ====================

std::pair<Status, OptionContracts> Client::getOptionContracts(
    const std::string& underlying_symbols, const std::string& status, const std::string& expiration_date,
    const std::string& expiration_date_gte, const std::string& expiration_date_lte, const std::string& root_symbol,
    const std::string& type, const std::string& style, const std::string& strike_price_gte,
    const std::string& strike_price_lte, unsigned int limit, const std::string& page_token) const {
    httplib::Params params;
    if (!underlying_symbols.empty()) {
        params.insert({"underlying_symbols", underlying_symbols});
    }
    if (!status.empty()) {
        params.insert({"status", status});
    }
    if (!expiration_date.empty()) {
        params.insert({"expiration_date", expiration_date});
    }
    if (!expiration_date_gte.empty()) {
        params.insert({"expiration_date_gte", expiration_date_gte});
    }
    if (!expiration_date_lte.empty()) {
        params.insert({"expiration_date_lte", expiration_date_lte});
    }
    if (!root_symbol.empty()) {
        params.insert({"root_symbol", root_symbol});
    }
    if (!type.empty()) {
        params.insert({"type", type});
    }
    if (!style.empty()) {
        params.insert({"style", style});
    }
    if (!strike_price_gte.empty()) {
        params.insert({"strike_price_gte", strike_price_gte});
    }
    if (!strike_price_lte.empty()) {
        params.insert({"strike_price_lte", strike_price_lte});
    }
    if (limit > 0) {
        params.insert({"limit", std::to_string(limit)});
    }
    if (!page_token.empty()) {
        params.insert({"page_token", page_token});
    }
    return pool_->fetchModel<OptionContracts>(HostKind::Trading, HttpMethod::Get,
                                              appendQuery("/v2/options/contracts", params));
}

std::pair<Status, OptionContract> Client::getOptionContract(const std::string& symbol_or_id) const {
    if (symbol_or_id.empty()) {
        return std::make_pair(Status(1, "Option symbol or contract ID must be non-empty"), OptionContract{});
    }
    return pool_->fetchModel<OptionContract>(HostKind::Trading, HttpMethod::Get,
                                             "/v2/options/contracts/" + encodeComponent(symbol_or_id));
}

// ==================== Market Data - Snapshots & Latest Bars ====================

std::pair<Status, Snapshot> Client::getSnapshot(const std::string& symbol) const {
    if (symbol.empty()) {
        return std::make_pair(Status(1, "Symbol must be non-empty"), Snapshot{});
    }
    return pool_->fetchModel<Snapshot>(HostKind::Data, HttpMethod::Get,
                                       "/v2/stocks/" + encodeComponent(symbol) + "/snapshot");
}

std::pair<Status, std::map<std::string, Snapshot>> Client::getSnapshots(const std::vector<std::string>& symbols) const {
    std::map<std::string, Snapshot> snapshots;
    const std::string url = appendQuery("/v2/stocks/snapshots", {{"symbols", joinCSV(symbols)}});
    Expected<std::string> payload = pool_->sendExpectStatus(HostKind::Data, HttpMethod::Get, url);
    if (!payload.has_value()) {
        return std::make_pair(std::move(payload.error()), std::move(snapshots));
    }
    glz::generic_u64 root{};
    if (Status s = json_detail::parseJsonRoot(*payload, "snapshots", root); !s.ok()) {
        return std::make_pair(std::move(s), std::move(snapshots));
    }
    if (!root.is_object()) {
        return std::make_pair(Status(1, "Expected JSON object for snapshots"), std::move(snapshots));
    }
    Status walk = json_detail::parseObjectMapNodes(root.get_object(), "snapshot", snapshots);
    if (!walk.ok()) {
        return std::make_pair(std::move(walk), std::move(snapshots));
    }
    return std::make_pair(Status(), std::move(snapshots));
}

std::pair<Status, Bar> Client::getLatestBar(const std::string& symbol) const {
    Bar bar;
    if (symbol.empty()) {
        return std::make_pair(Status(1, "Symbol must be non-empty"), std::move(bar));
    }
    const std::string url = "/v2/stocks/" + encodeComponent(symbol) + "/bars/latest";
    Expected<std::string> payload = pool_->sendExpectStatus(HostKind::Data, HttpMethod::Get, url);
    if (!payload.has_value()) {
        return std::make_pair(std::move(payload.error()), std::move(bar));
    }
    glz::generic_u64 root{};
    if (Status s = json_detail::parseJsonRoot(*payload, "latest bar", root); !s.ok()) {
        return std::make_pair(std::move(s), std::move(bar));
    }
    if (!root.is_object()) {
        return std::make_pair(Status(1, "Response missing 'bar' field"), std::move(bar));
    }
    const glz::generic_u64::object_t& obj = root.get_object();
    const glz::generic_u64::object_t::const_iterator it = obj.find("bar");
    if (it == obj.end() || !it->second.is_object()) {
        return std::make_pair(Status(1, "Response missing 'bar' field"), std::move(bar));
    }
    Status status = json_detail::parseNode(it->second, "bar", bar);
    return std::make_pair(std::move(status), std::move(bar));
}

std::pair<Status, std::map<std::string, Bar>> Client::getLatestBars(const std::vector<std::string>& symbols) const {
    const std::string url = appendQuery("/v2/stocks/bars/latest", {{"symbols", joinCSV(symbols)}});
    return pool_->fetchObjectMap<Bar>(HostKind::Data, url, "bars", "latest bars", "bar");
}

// ==================== Market Data - Historical Trades/Quotes & Auctions ====================

std::pair<Status, std::pair<std::vector<Trade>, std::string>> Client::getTrades(const std::string& symbol,
                                                                                const std::string& start,
                                                                                const std::string& end,
                                                                                unsigned int limit,
                                                                                const std::string& page_token) const {
    std::pair<std::vector<Trade>, std::string> result;
    if (symbol.empty()) {
        return std::make_pair(Status(1, "Symbol must be non-empty"), std::move(result));
    }
    const std::string url = appendQuery("/v2/stocks/" + encodeComponent(symbol) + "/trades",
                                        buildTimeRangeParams(start, end, limit, page_token));
    Expected<std::string> payload = pool_->sendExpectStatus(HostKind::Data, HttpMethod::Get, url);
    if (!payload.has_value()) {
        return std::make_pair(std::move(payload.error()), std::move(result));
    }
    glz::generic_u64 root{};
    if (Status s = json_detail::parseJsonRoot(*payload, "trades", root); !s.ok()) {
        return std::make_pair(std::move(s), std::move(result));
    }
    if (!root.is_object()) {
        return std::make_pair(Status(1, "Expected JSON object for trades"), std::move(result));
    }
    const glz::generic_u64::object_t& obj = root.get_object();
    if (Status s = json_detail::parseArrayField(obj, "trades", "trade", result.first); !s.ok()) {
        return std::make_pair(std::move(s), std::move(result));
    }
    json_detail::obj_get_string(obj, "next_page_token", result.second);
    return std::make_pair(Status(), std::move(result));
}

std::pair<Status, std::pair<std::vector<Quote>, std::string>> Client::getQuotes(const std::string& symbol,
                                                                                const std::string& start,
                                                                                const std::string& end,
                                                                                unsigned int limit,
                                                                                const std::string& page_token) const {
    std::pair<std::vector<Quote>, std::string> result;
    if (symbol.empty()) {
        return std::make_pair(Status(1, "Symbol must be non-empty"), std::move(result));
    }
    const std::string url = appendQuery("/v2/stocks/" + encodeComponent(symbol) + "/quotes",
                                        buildTimeRangeParams(start, end, limit, page_token));
    Expected<std::string> payload = pool_->sendExpectStatus(HostKind::Data, HttpMethod::Get, url);
    if (!payload.has_value()) {
        return std::make_pair(std::move(payload.error()), std::move(result));
    }
    glz::generic_u64 root{};
    if (Status s = json_detail::parseJsonRoot(*payload, "quotes", root); !s.ok()) {
        return std::make_pair(std::move(s), std::move(result));
    }
    if (!root.is_object()) {
        return std::make_pair(Status(1, "Expected JSON object for quotes"), std::move(result));
    }
    const glz::generic_u64::object_t& obj = root.get_object();
    if (Status s = json_detail::parseArrayField(obj, "quotes", "quote", result.first); !s.ok()) {
        return std::make_pair(std::move(s), std::move(result));
    }
    json_detail::obj_get_string(obj, "next_page_token", result.second);
    return std::make_pair(Status(), std::move(result));
}

std::pair<Status, MultiTrades> Client::getMultiTrades(const std::vector<std::string>& symbols, const std::string& start,
                                                      const std::string& end, unsigned int limit,
                                                      const std::string& page_token) const {
    httplib::Params params = buildTimeRangeParams(start, end, limit, page_token);
    params.insert({"symbols", joinCSV(symbols)});
    return pool_->fetchModel<MultiTrades>(HostKind::Data, HttpMethod::Get, appendQuery("/v2/stocks/trades", params));
}

std::pair<Status, MultiQuotes> Client::getMultiQuotes(const std::vector<std::string>& symbols, const std::string& start,
                                                      const std::string& end, unsigned int limit,
                                                      const std::string& page_token) const {
    httplib::Params params = buildTimeRangeParams(start, end, limit, page_token);
    params.insert({"symbols", joinCSV(symbols)});
    return pool_->fetchModel<MultiQuotes>(HostKind::Data, HttpMethod::Get, appendQuery("/v2/stocks/quotes", params));
}

std::pair<Status, Auctions> Client::getAuctions(const std::string& symbol, const std::string& start,
                                                const std::string& end, unsigned int limit,
                                                const std::string& page_token) const {
    if (symbol.empty()) {
        return std::make_pair(Status(1, "Symbol must be non-empty"), Auctions{});
    }
    const std::string url = appendQuery("/v2/stocks/" + encodeComponent(symbol) + "/auctions",
                                        buildTimeRangeParams(start, end, limit, page_token));
    return pool_->fetchModel<Auctions>(HostKind::Data, HttpMethod::Get, url);
}

std::pair<Status, Auctions> Client::getMultiAuctions(const std::vector<std::string>& symbols, const std::string& start,
                                                     const std::string& end, unsigned int limit,
                                                     const std::string& page_token) const {
    httplib::Params params = buildTimeRangeParams(start, end, limit, page_token);
    params.insert({"symbols", joinCSV(symbols)});
    return pool_->fetchModel<Auctions>(HostKind::Data, HttpMethod::Get, appendQuery("/v2/stocks/auctions", params));
}

// ==================== Market Data - Corporate Actions & News ====================

std::pair<Status, CorporateActions> Client::getCorporateActions(const std::vector<std::string>& symbols,
                                                                const std::vector<std::string>& types,
                                                                const std::string& start, const std::string& end,
                                                                unsigned int limit,
                                                                const std::string& page_token) const {
    httplib::Params params = buildTimeRangeParams(start, end, limit, page_token);
    if (!symbols.empty()) {
        params.insert({"symbols", joinCSV(symbols)});
    }
    if (!types.empty()) {
        params.insert({"types", joinCSV(types)});
    }
    return pool_->fetchModel<CorporateActions>(HostKind::Data, HttpMethod::Get,
                                               appendQuery("/v1beta1/corporate-actions", params));
}

std::pair<Status, NewsArticles> Client::getNews(const std::vector<std::string>& symbols, const std::string& start,
                                                const std::string& end, unsigned int limit,
                                                const std::string& page_token, bool include_content,
                                                bool exclude_contentless) const {
    httplib::Params params = buildTimeRangeParams(start, end, limit, page_token);
    if (!symbols.empty()) {
        params.insert({"symbols", joinCSV(symbols)});
    }
    if (include_content) {
        params.insert({"include_content", "true"});
    }
    if (exclude_contentless) {
        params.insert({"exclude_contentless", "true"});
    }
    return pool_->fetchModel<NewsArticles>(HostKind::Data, HttpMethod::Get, appendQuery("/v1beta1/news", params));
}

// ==================== Crypto Market Data (v1beta3) ====================

std::pair<Status, CryptoTrade> Client::getLatestCryptoTrade(const std::string& symbol, CryptoFeed feed) const {
    return pool_->fetchCryptoSingle<CryptoTrade>("/latest/trades", "trades", symbol, "crypto trade",
                                                 "Trade not found for symbol", feed);
}

std::pair<Status, std::map<std::string, CryptoTrade>> Client::getLatestCryptoTrades(
    const std::vector<std::string>& symbols, CryptoFeed feed) const {
    return pool_->fetchCryptoMulti<CryptoTrade>("/latest/trades", "trades", symbols, "crypto trades", "crypto trade",
                                                feed);
}

std::pair<Status, CryptoQuote> Client::getLatestCryptoQuote(const std::string& symbol, CryptoFeed feed) const {
    return pool_->fetchCryptoSingle<CryptoQuote>("/latest/quotes", "quotes", symbol, "crypto quote",
                                                 "Quote not found for symbol", feed);
}

std::pair<Status, std::map<std::string, CryptoQuote>> Client::getLatestCryptoQuotes(
    const std::vector<std::string>& symbols, CryptoFeed feed) const {
    return pool_->fetchCryptoMulti<CryptoQuote>("/latest/quotes", "quotes", symbols, "crypto quotes", "crypto quote",
                                                feed);
}

std::pair<Status, CryptoBar> Client::getLatestCryptoBar(const std::string& symbol, CryptoFeed feed) const {
    return pool_->fetchCryptoSingle<CryptoBar>("/latest/bars", "bars", symbol, "crypto bar", "Bar not found for symbol",
                                               feed);
}

std::pair<Status, std::map<std::string, CryptoBar>> Client::getLatestCryptoBars(const std::vector<std::string>& symbols,
                                                                                CryptoFeed feed) const {
    return pool_->fetchCryptoMulti<CryptoBar>("/latest/bars", "bars", symbols, "crypto bars", "crypto bar", feed);
}

std::pair<Status, CryptoOrderbook> Client::getLatestCryptoOrderbook(const std::string& symbol, CryptoFeed feed) const {
    return pool_->fetchCryptoSingle<CryptoOrderbook>("/latest/orderbooks", "orderbooks", symbol, "crypto orderbook",
                                                     "Orderbook not found for symbol", feed);
}

std::pair<Status, std::map<std::string, CryptoOrderbook>> Client::getLatestCryptoOrderbooks(
    const std::vector<std::string>& symbols, CryptoFeed feed) const {
    return pool_->fetchCryptoMulti<CryptoOrderbook>("/latest/orderbooks", "orderbooks", symbols, "crypto orderbooks",
                                                    "crypto orderbook", feed);
}

std::pair<Status, CryptoSnapshot> Client::getCryptoSnapshot(const std::string& symbol, CryptoFeed feed) const {
    return pool_->fetchCryptoSingle<CryptoSnapshot>("/snapshots", "snapshots", symbol, "crypto snapshot",
                                                    "Snapshot not found for symbol", feed);
}

std::pair<Status, std::map<std::string, CryptoSnapshot>> Client::getCryptoSnapshots(
    const std::vector<std::string>& symbols, CryptoFeed feed) const {
    return pool_->fetchCryptoMulti<CryptoSnapshot>("/snapshots", "snapshots", symbols, "crypto snapshots",
                                                   "crypto snapshot", feed);
}

std::pair<Status, CryptoBars> Client::getCryptoBars(const std::vector<std::string>& symbols, const std::string& start,
                                                    const std::string& end, const std::string& timeframe,
                                                    unsigned int limit, const std::string& page_token,
                                                    CryptoFeed feed) const {
    httplib::Params params = buildTimeRangeParams(start, end, limit, page_token);
    params.insert({"symbols", joinCSV(symbols)});
    params.insert({"timeframe", timeframe});
    return pool_->fetchModel<CryptoBars>(HostKind::Data, HttpMethod::Get,
                                         makeCryptoUrl(appendQuery("/bars", params), feed));
}

std::pair<Status, CryptoTrades> Client::getCryptoTrades(const std::vector<std::string>& symbols,
                                                        const std::string& start, const std::string& end,
                                                        unsigned int limit, const std::string& page_token,
                                                        CryptoFeed feed) const {
    httplib::Params params = buildTimeRangeParams(start, end, limit, page_token);
    params.insert({"symbols", joinCSV(symbols)});
    return pool_->fetchModel<CryptoTrades>(HostKind::Data, HttpMethod::Get,
                                           makeCryptoUrl(appendQuery("/trades", params), feed));
}

std::pair<Status, CryptoQuotes> Client::getCryptoQuotes(const std::vector<std::string>& symbols,
                                                        const std::string& start, const std::string& end,
                                                        unsigned int limit, const std::string& page_token,
                                                        CryptoFeed feed) const {
    httplib::Params params = buildTimeRangeParams(start, end, limit, page_token);
    params.insert({"symbols", joinCSV(symbols)});
    return pool_->fetchModel<CryptoQuotes>(HostKind::Data, HttpMethod::Get,
                                           makeCryptoUrl(appendQuery("/quotes", params), feed));
}

}  // namespace alpaca::markets
