#include <alpaca/markets/streaming.hpp>

#include <glaze/glaze.hpp>
#include <glaze/json/generic.hpp>
#include <libwebsockets.h>
#include <openssl/crypto.h>
#include <openssl/opensslv.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509_vfy.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <exception>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#if !defined(_WIN32)
#include <pthread.h>
#endif

#if defined(__linux__) && defined(__GLIBC__) && defined(_GNU_SOURCE)
#define ALPACA_USE_PTHREAD_TRYJOIN 1
#define ALPACA_USE_PTHREAD_EXIT_KEY 0
#elif !defined(_WIN32)
#define ALPACA_USE_PTHREAD_TRYJOIN 0
#define ALPACA_USE_PTHREAD_EXIT_KEY 1
#else
#define ALPACA_USE_PTHREAD_TRYJOIN 0
#define ALPACA_USE_PTHREAD_EXIT_KEY 0
#endif

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "../detail/model_parse.hpp"
#include "lws_tls_backend.hpp"

namespace alpaca::markets::stream {

namespace {

constexpr std::string_view kAuthorizationStream = "authorization";
constexpr std::string_view kListeningStream = "listening";
constexpr std::string_view kTradeUpdatesStream = "trade_updates";
constexpr std::string_view kAccountUpdatesStream = "account_updates";
constexpr std::size_t kDefaultMaxFrameBytes = std::size_t{4} * 1024U * 1024U;
constexpr std::size_t kMaxTxQueueSize = 1024U;

std::string streamToString(StreamType stream) {
    switch (stream) {
        case StreamType::TradeUpdates:
            return "trade_updates";
        case StreamType::AccountUpdates:
            return "account_updates";
        case StreamType::Unknown:
        default:
            return "unknown";
    }
}

std::uint16_t clampSeconds(std::chrono::seconds value, std::uint16_t fallback) {
    if (value <= std::chrono::seconds::zero()) {
        return fallback;
    }
    return static_cast<std::uint16_t>(std::clamp<std::int64_t>(value.count(), 1, 65535));
}

bool hasControlChars(std::string_view text) {
    for (const unsigned char ch : text) {
        if (ch < 0x20U || ch == 0x7FU) {
            return true;
        }
    }
    return false;
}

std::string buildSubscriptionAction(std::string_view action, const DataStreamSubscription& sub) {
    glz::generic_u64 root = glz::generic_u64::object_t{};
    glz::generic_u64::object_t& obj = root.get_object();
    obj["action"] = std::string(action);

    auto appendArray = [&obj](const char* key, const std::vector<std::string>& symbols) {
        if (symbols.empty()) {
            return;
        }
        glz::generic_u64 arr = glz::generic_u64::array_t{};
        glz::generic_u64::array_t& items = arr.get_array();
        items.reserve(symbols.size());
        for (const std::string& sym : symbols) {
            items.emplace_back(sym);
        }
        obj[key] = std::move(arr);
    };

    appendArray("trades", sub.trades);
    appendArray("quotes", sub.quotes);
    appendArray("bars", sub.bars);

    std::string out;
    (void)glz::write_json(root, out);
    return out;
}

#if ALPACA_LWS_TLS_IS_OPENSSL

int rejectEveryCertificate(X509_STORE_CTX* /*chain*/, void* /*unused*/) noexcept {
    return 0;
}

// Restrict OpenSSL verification to default verify paths (and certificates LWS
// loaded directly such as Windows system roots), removing LWS's relative
// "../share" CA directory fallback.
void trustDefaultVerifyPathsOnly(SSL_CTX* tls) noexcept {
    X509_STORE* trusted = X509_STORE_new();
    bool complete = trusted != nullptr && X509_STORE_set_default_paths(trusted) == 1;
    if (complete) {
#if OPENSSL_VERSION_NUMBER >= 0x30300000L
        STACK_OF(X509_OBJECT)* loaded = X509_STORE_get1_objects(SSL_CTX_get_cert_store(tls));
        complete = loaded != nullptr;
#else
        STACK_OF(X509_OBJECT)* loaded = X509_STORE_get0_objects(SSL_CTX_get_cert_store(tls));
#endif
        for (int idx = 0; complete && idx < sk_X509_OBJECT_num(loaded); ++idx) {
            const X509_OBJECT* object = sk_X509_OBJECT_value(loaded, idx);
            if (X509* cert = X509_OBJECT_get0_X509(object)) {
                complete = X509_STORE_add_cert(trusted, cert) == 1;
            } else if (X509_CRL* crl = X509_OBJECT_get0_X509_CRL(object)) {
                complete = X509_STORE_add_crl(trusted, crl) == 1;
            }
        }
#if OPENSSL_VERSION_NUMBER >= 0x30300000L
        sk_X509_OBJECT_pop_free(loaded, X509_OBJECT_free);
#endif
    }
    if (!complete) {
        X509_STORE_free(trusted);
        SSL_CTX_set_cert_verify_callback(tls, rejectEveryCertificate, nullptr);
        return;
    }
    SSL_CTX_set_cert_store(tls, trusted);
}

#endif

void silenceLwsLogsOnce() {
    static std::once_flag once;
    std::call_once(once, []() { lws_set_log_level(0, nullptr); });
}

// Keep one idle LWS context alive so libwebsockets 4.4+ does not invoke
// OPENSSL_cleanup() when the last user context is destroyed, which would break
// subsequent HTTPS REST calls in the same process.
void keepOpenSslInitialized() {
    static std::mutex keeper_mutex;
    static lws_context* keeper = nullptr;
    const std::lock_guard<std::mutex> lock(keeper_mutex);
    if (keeper != nullptr) {
        return;
    }
    silenceLwsLogsOnce();
    static const std::array<lws_protocols, 2> kKeeperProtocols{{
        {"alpaca-keeper", lws_callback_http_dummy, 0, 0, 0, nullptr, 0},
        {nullptr, nullptr, 0, 0, 0, nullptr, 0},
    }};
    lws_context_creation_info info{};
    info.port = CONTEXT_PORT_NO_LISTEN;
    info.protocols = kKeeperProtocols.data();
    info.options = LWS_SERVER_OPTION_DO_SSL_GLOBAL_INIT;
    keeper = lws_create_context(&info);
}

}  // namespace

Expected<ParsedWebSocketUrl> parseWebSocketUrl(std::string_view url) {
    if (url.empty() || hasControlChars(url)) {
        return std::unexpected<Status>(Status(1, "Invalid WebSocket URL"));
    }

    ParsedWebSocketUrl parsed;
    std::string_view rest;
    if (url.starts_with("wss://")) {
        parsed.use_tls = true;
        parsed.port = 443;
        rest = url.substr(6);
    } else if (url.starts_with("ws://")) {
        parsed.use_tls = false;
        parsed.port = 80;
        rest = url.substr(5);
    } else {
        return std::unexpected<Status>(Status(1, "WebSocket URL must start with ws:// or wss://"));
    }

    if (rest.empty()) {
        return std::unexpected<Status>(Status(1, "WebSocket URL is missing a host"));
    }

    const std::size_t sep = rest.find_first_of("/?#");
    std::string_view authority = sep == std::string_view::npos ? rest : rest.substr(0, sep);
    if (sep == std::string_view::npos) {
        parsed.path = "/";
    } else if (rest[sep] == '/') {
        parsed.path = std::string(rest.substr(sep));
    } else {
        parsed.path = "/" + std::string(rest.substr(sep));
    }

    if (authority.empty() || authority.find('@') != std::string_view::npos ||
        authority.find(' ') != std::string_view::npos) {
        return std::unexpected<Status>(Status(1, "Invalid WebSocket authority"));
    }
    if (parsed.path.find(' ') != std::string::npos || parsed.path.find('#') != std::string::npos ||
        parsed.path.find('\r') != std::string::npos || parsed.path.find('\n') != std::string::npos) {
        return std::unexpected<Status>(Status(1, "Invalid WebSocket URL path"));
    }

    std::string_view host_part = authority;
    std::string_view port_part;
    bool has_port = false;
    if (authority.front() == '[') {
        const std::size_t close = authority.find(']');
        if (close == std::string_view::npos || close <= 1) {
            return std::unexpected<Status>(Status(1, "Invalid IPv6 host in WebSocket URL"));
        }
        host_part = authority.substr(1, close - 1);
        const std::string_view suffix = authority.substr(close + 1);
        if (!suffix.empty()) {
            if (suffix.front() != ':') {
                return std::unexpected<Status>(Status(1, "Invalid port delimiter in WebSocket URL"));
            }
            has_port = true;
            port_part = suffix.substr(1);
        }
    } else if (const std::size_t colon = authority.rfind(':'); colon != std::string_view::npos) {
        host_part = authority.substr(0, colon);
        has_port = true;
        port_part = authority.substr(colon + 1);
        if (host_part.find(':') != std::string_view::npos) {
            return std::unexpected<Status>(Status(1, "Unbracketed IPv6 literal in WebSocket URL"));
        }
    }

    if (host_part.empty()) {
        return std::unexpected<Status>(Status(1, "WebSocket URL host cannot be empty"));
    }
    parsed.host = std::string(host_part);

    if (has_port) {
        if (port_part.empty()) {
            return std::unexpected<Status>(Status(1, "WebSocket URL port cannot be empty"));
        }
        unsigned int port_val = 0;
        const std::from_chars_result res =
            std::from_chars(port_part.data(), port_part.data() + port_part.size(), port_val);
        if (res.ec != std::errc{} || res.ptr != port_part.data() + port_part.size() || port_val == 0 ||
            port_val > 65535U) {
            return std::unexpected<Status>(Status(1, "WebSocket URL port out of range"));
        }
        parsed.port = static_cast<std::uint16_t>(port_val);
    }

    return parsed;
}

std::string MessageGenerator::authentication(const std::string& key_id, const std::string& secret_key) const {
    glz::generic_u64 root = glz::generic_u64::object_t{};
    glz::generic_u64::object_t& obj = root.get_object();
    obj["action"] = std::string("authenticate");

    glz::generic_u64 data = glz::generic_u64::object_t{};
    glz::generic_u64::object_t& data_obj = data.get_object();
    data_obj["key_id"] = key_id;
    data_obj["secret_key"] = secret_key;
    obj["data"] = std::move(data);

    std::string out;
    (void)glz::write_json(root, out);
    return out;
}

std::string MessageGenerator::listen(const std::set<StreamType>& streams) const {
    glz::generic_u64 root = glz::generic_u64::object_t{};
    glz::generic_u64::object_t& obj = root.get_object();
    obj["action"] = std::string("listen");

    glz::generic_u64 data = glz::generic_u64::object_t{};
    glz::generic_u64::object_t& data_obj = data.get_object();

    glz::generic_u64 streams_arr = glz::generic_u64::array_t{};
    glz::generic_u64::array_t& arr = streams_arr.get_array();
    for (const StreamType stream : streams) {
        arr.emplace_back(streamToString(stream));
    }
    data_obj["streams"] = std::move(streams_arr);
    obj["data"] = std::move(data);

    std::string out;
    (void)glz::write_json(root, out);
    return out;
}

std::string MessageGenerator::dataAuthentication(const std::string& key_id, const std::string& secret_key) const {
    glz::generic_u64 root = glz::generic_u64::object_t{};
    glz::generic_u64::object_t& obj = root.get_object();
    obj["action"] = std::string("auth");
    obj["key"] = key_id;
    obj["secret"] = secret_key;

    std::string out;
    (void)glz::write_json(root, out);
    return out;
}

std::string MessageGenerator::dataSubscribe(const DataStreamSubscription& subscription) const {
    return buildSubscriptionAction("subscribe", subscription);
}

std::string MessageGenerator::dataUnsubscribe(const DataStreamSubscription& subscription) const {
    return buildSubscriptionAction("unsubscribe", subscription);
}

std::pair<Status, Reply> parseReply(const std::string& text) {
    Reply r;
    glz::generic_u64 root{};
    if (glz::error_ctx ec = glz::read<json_detail::kReadOptions>(root, text); ec) {
        return {Status(1, "Received parse error when deserializing reply JSON"), r};
    }
    if (!root.is_object()) {
        return {Status(1, "Deserialized valid JSON but it wasn't an object"), r};
    }
    const glz::generic_u64::object_t& obj = root.get_object();

    const glz::generic_u64::object_t::const_iterator stream_it = obj.find("stream");
    if (stream_it == obj.end() || !stream_it->second.is_string()) {
        return {Status(1, "Reply did not contain stream key"), r};
    }
    const std::string& stream = stream_it->second.get<std::string>();

    const glz::generic_u64::object_t::const_iterator data_it = obj.find("data");
    if (data_it != obj.end() && data_it->second.is_object()) {
        std::string data_json;
        (void)glz::write_json(data_it->second, data_json);
        r.data = std::move(data_json);
    }

    if (stream == kAuthorizationStream) {
        r.reply_type = ReplyType::Authorization;
        return {Status(), r};
    }
    if (stream == kListeningStream) {
        r.reply_type = ReplyType::Listening;
        return {Status(), r};
    }
    if (stream == kTradeUpdatesStream) {
        r.reply_type = ReplyType::Update;
        r.stream_type = StreamType::TradeUpdates;
        return {Status(), r};
    }
    if (stream == kAccountUpdatesStream) {
        r.reply_type = ReplyType::Update;
        r.stream_type = StreamType::AccountUpdates;
        return {Status(), r};
    }

    return {Status(1, "Unknown stream string: " + stream), r};
}

Expected<std::vector<DataMessage>> parseDataMessages(std::string_view payload) {
    glz::generic_u64 root{};
    if (Status s = json_detail::parseJsonRoot(payload, "data stream", root); !s.ok()) {
        return std::unexpected<Status>(std::move(s));
    }
    if (!root.is_array()) {
        return std::unexpected<Status>(Status(1, "Expected JSON array for market data stream frame"));
    }

    const glz::generic_u64::array_t& arr = root.get_array();
    std::vector<DataMessage> messages;
    messages.reserve(arr.size());

    for (const glz::generic_u64& elem : arr) {
        if (!elem.is_object()) {
            return std::unexpected<Status>(Status(1, "Market data stream entry must be a JSON object"));
        }
        const glz::generic_u64::object_t& obj = elem.get_object();
        std::string tag;
        if (!json_detail::obj_get_string(obj, "T", tag)) {
            return std::unexpected<Status>(Status(1, "Market data stream entry missing string 'T' discriminator"));
        }

        DataMessage msg;
        json_detail::obj_get_string(obj, "S", msg.symbol);
        if (tag == "success") {
            msg.type = DataMessageType::Success;
            json_detail::obj_get_string(obj, "msg", msg.message);
        } else if (tag == "error") {
            msg.type = DataMessageType::Error;
            json_detail::obj_get_string(obj, "msg", msg.message);
            (void)json_detail::obj_get_int(obj, "code", msg.error_code);
        } else if (tag == "subscription") {
            msg.type = DataMessageType::Subscription;
            (void)glz::write_json(elem, msg.raw_json);
        } else if (tag == "t") {
            msg.type = DataMessageType::Trade;
            Trade trade;
            if (Status s = json_detail::parseObject(obj, trade); !s.ok()) {
                return std::unexpected<Status>(std::move(s));
            }
            msg.trade = std::move(trade);
        } else if (tag == "q") {
            msg.type = DataMessageType::Quote;
            Quote quote;
            if (Status s = json_detail::parseObject(obj, quote); !s.ok()) {
                return std::unexpected<Status>(std::move(s));
            }
            msg.quote = std::move(quote);
        } else if (tag == "b") {
            msg.type = DataMessageType::Bar;
            Bar bar;
            if (Status s = json_detail::parseObject(obj, bar); !s.ok()) {
                return std::unexpected<Status>(std::move(s));
            }
            msg.bar = std::move(bar);
        } else {
            msg.type = DataMessageType::Unknown;
            (void)glz::write_json(elem, msg.raw_json);
        }
        messages.push_back(std::move(msg));
    }

    return messages;
}

struct Client::Impl {
    Impl(Environment env_in, StreamConfig cfg_in) : env(std::move(env_in)), config(std::move(cfg_in)) {
        protocols[0] = lws_protocols{"alpaca-ws", &Impl::lwsCallback, 0, 65536, 0, nullptr, 0};
        protocols[1] = lws_protocols{nullptr, nullptr, 0, 0, 0, nullptr, 0};
        retry_policy.secs_since_valid_ping = clampSeconds(config.ping_interval, 30);
        retry_policy.secs_since_valid_hangup = clampSeconds(config.idle_timeout, 60);
    }

    ~Impl() noexcept {
        cleanseTxQueueLocked();
        if (service_thread.joinable()) {
            if (service_thread.isCurrentThread() || on_service_thread ||
                (callback_retired_generation != 0 && callback_retired_generation == generation)) {
                if (retired_services) {
                    retired_services->adopt(std::move(service_thread));
                } else {
                    service_thread.detach();
                }
            } else {
                try {
                    service_thread.join();
                } catch (...) {  // NOLINT(bugprone-empty-catch): destructor cannot throw
                    service_thread.detach();
                }
            }
        }
    }

    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
    Impl(Impl&&) = delete;
    Impl& operator=(Impl&&) = delete;

    static void cleanseText(std::string& text) noexcept {
        if (!text.empty()) {
            OPENSSL_cleanse(text.data(), text.size());
            text.clear();
        }
    }

    void cleanseTxQueueLocked() noexcept {
        for (std::string& entry : tx_queue) {
            cleanseText(entry);
        }
        tx_queue.clear();
    }

    // Hold just the callback in flight. User code, including capture destructors,
    // can call back into the client and must never run under the state mutex.
    template <typename Arg>
    using Callback = std::shared_ptr<const std::function<void(Arg)>>;

    struct Callbacks {
        Callback<const Reply&> reply;
        Callback<const DataMessage&> data;
        Callback<std::string_view> raw;
        Callback<ConnectionState> state;
        Callback<const Status&> error;
    };

    template <typename Arg>
    void replaceCallback(Callback<Arg>& slot, std::function<void(Arg)> callback) {
        Callback<Arg> next;
        if (callback) {
            next = std::make_shared<const std::function<void(Arg)>>(std::move(callback));
        }
        const std::lock_guard<std::mutex> lock(mutex);
        if (!retired) {
            slot.swap(next);
        }
    }

    template <typename Arg, typename Value>
    void dispatch(const Callback<Arg>& slot, const Value& value, bool allow_error_callback = true,
                  bool settle_on_throw = true) noexcept {
        Callback<Arg> cb;
        {
            const std::lock_guard<std::mutex> lock(mutex);
            if (stop_requested) {
                return;
            }
            cb = slot;
        }
        if (cb) {
            try {
                (*cb)(value);
            } catch (const std::exception& ex) {
                if (settle_on_throw) {
                    handleCallbackException(ex.what(), allow_error_callback);
                } else {
                    requestStopInternal();
                }
            } catch (...) {
                if (settle_on_throw) {
                    handleCallbackException(nullptr, allow_error_callback);
                } else {
                    requestStopInternal();
                }
            }
        }
    }

    void setState(ConnectionState next) noexcept {
        Callback<ConnectionState> cb;
        {
            const std::lock_guard<std::mutex> lock(mutex);
            if (state == next ||
                (stop_requested && next != ConnectionState::Disconnecting && next != ConnectionState::Disconnected)) {
                return;
            }
            state = next;
            cb = callbacks.state;
        }
        if (cb) {
            try {
                (*cb)(next);
            } catch (const std::exception& ex) {
                handleCallbackException(ex.what(), true);
            } catch (...) {
                handleCallbackException(nullptr, true);
            }
        }
    }

    void emitError(const Status& err) noexcept { dispatch(callbacks.error, err, false, false); }

    void handleCallbackException(const char* detail, bool emit_error_callback) noexcept {
        try {
            const Status err(1, detail != nullptr && detail[0] != '\0'
                                    ? std::string("WebSocket callback threw exception: ") + detail
                                    : std::string("WebSocket callback threw unknown exception"));
            if (emit_error_callback) {
                emitError(err);
            }
            settleConnect(err);
            requestStopInternal();
        } catch (...) {  // NOLINT(bugprone-empty-catch): never propagate from exception containment
            {
                const std::lock_guard<std::mutex> lock(mutex);
                if (!connect_settled) {
                    connect_status = std::move(fallback_callback_error);
                    connect_settled = true;
                    cv.notify_all();
                }
                stop_requested = true;
            }
            cancelService();
        }
    }

    void settleConnect(Status status) noexcept {
        const std::lock_guard<std::mutex> lock(mutex);
        if (!connect_settled) {
            connect_status = std::move(status);
            connect_settled = true;
            cv.notify_all();
        }
    }

    void cancelService() noexcept {
        const std::lock_guard<std::mutex> lock(cancel_mutex);
        if (cancel_context != nullptr) {
            lws_cancel_service(cancel_context);
        }
    }

    Status enqueueText(std::string payload) {
        {
            const std::lock_guard<std::mutex> lock(mutex);
            if (!running || stop_requested) {
                return {1, "WebSocket client is not running"};
            }
            if (tx_queue.size() >= kMaxTxQueueSize) {
                return {1, "WebSocket outbound queue full"};
            }
            tx_queue.push_back(std::move(payload));
        }
        cancelService();
        return Status();
    }

    void enqueueTextFromService(std::string payload) {
        {
            const std::lock_guard<std::mutex> lock(mutex);
            if (stop_requested || tx_queue.size() >= kMaxTxQueueSize) {
                cleanseText(payload);
                return;
            }
            tx_queue.push_back(std::move(payload));
        }
        if (active_wsi != nullptr) {
            lws_callback_on_writable(active_wsi);
        }
    }

    void handleFrame(const std::string& frame) {
        dispatch(callbacks.raw, frame);
        {
            const std::lock_guard<std::mutex> lock(mutex);
            if (stop_requested) {
                return;
            }
        }

        if (config.mode == StreamMode::TradingUpdates) {
            auto [status, reply] = parseReply(frame);
            if (!status.ok()) {
                emitError(status);
                return;
            }
            if (reply.reply_type == ReplyType::Authorization) {
                bool authorized = false;
                glz::generic_u64 data_root{};
                if (!glz::read<json_detail::kReadOptions>(data_root, reply.data) && data_root.is_object()) {
                    std::string auth_status;
                    if (json_detail::obj_get_string(data_root.get_object(), "status", auth_status) &&
                        auth_status == "authorized") {
                        authorized = true;
                    }
                }
                if (!authorized) {
                    emitError(Status(1, "Trading stream authentication rejected"));
                    dispatch(callbacks.reply, reply);
                    requestStopInternal();
                    return;
                }
                setState(ConnectionState::Authenticated);
                if (config.auto_authenticate && !config.trading_streams.empty()) {
                    const MessageGenerator gen;
                    enqueueTextFromService(gen.listen(config.trading_streams));
                }
            }
            dispatch(callbacks.reply, reply);
            return;
        }

        Expected<std::vector<DataMessage>> parsed = parseDataMessages(frame);
        if (!parsed.has_value()) {
            emitError(parsed.error());
            return;
        }
        const MessageGenerator gen;
        for (const DataMessage& msg : *parsed) {
            bool stopping = false;
            {
                const std::lock_guard<std::mutex> lock(mutex);
                stopping = stop_requested;
            }
            if (stopping) {
                break;
            }
            if (msg.type == DataMessageType::Success) {
                if (msg.message == "connected" && config.auto_authenticate && !sent_data_auth) {
                    sent_data_auth = true;
                    enqueueTextFromService(gen.dataAuthentication(env.getAPIKeyID(), env.getAPISecretKey()));
                } else if (msg.message == "authenticated") {
                    setState(ConnectionState::Authenticated);
                    if (!config.data_subscription.empty()) {
                        enqueueTextFromService(gen.dataSubscribe(config.data_subscription));
                    }
                }
            } else if (msg.type == DataMessageType::Error) {
                emitError(
                    Status(1, "Market data stream error (" + std::to_string(msg.error_code) + "): " + msg.message));
            }
            dispatch(callbacks.data, msg);
        }
    }

    void requestStopInternal() noexcept {
        {
            const std::lock_guard<std::mutex> lock(mutex);
            stop_requested = true;
        }
        cancelService();
    }

    static int lwsCallback(lws* wsi, lws_callback_reasons reason, void* user, void* in, std::size_t len) {
        if (reason == LWS_CALLBACK_OPENSSL_LOAD_EXTRA_CLIENT_VERIFY_CERTS) {
#if ALPACA_LWS_TLS_IS_OPENSSL
            if (user != nullptr) {
                trustDefaultVerifyPathsOnly(static_cast<SSL_CTX*>(user));
            }
#endif
            return 0;
        }

        Impl* self = static_cast<Impl*>(user);
        if (self == nullptr && wsi != nullptr) {
            lws_context* ctx = lws_get_context(wsi);
            if (ctx != nullptr) {
                self = static_cast<Impl*>(lws_context_user(ctx));
            }
        }
        if (self == nullptr) {
            return 0;
        }

        try {
            switch (reason) {
                case LWS_CALLBACK_CLIENT_ESTABLISHED: {
                    bool stopping = false;
                    {
                        const std::lock_guard<std::mutex> lock(self->mutex);
                        stopping = self->stop_requested;
                    }
                    if (stopping) {
                        self->settleConnect(Status(1, "WebSocket client stopped while connecting"));
                        return -1;
                    }
                    self->active_wsi = wsi;
                    self->setState(ConnectionState::Connected);
                    self->settleConnect(Status());
                    bool stopped_after_connect = false;
                    {
                        const std::lock_guard<std::mutex> lock(self->mutex);
                        stopped_after_connect = self->stop_requested;
                    }
                    if (stopped_after_connect) {
                        return -1;
                    }
                    if (self->config.mode == StreamMode::TradingUpdates && self->config.auto_authenticate) {
                        const MessageGenerator gen;
                        self->enqueueTextFromService(
                            gen.authentication(self->env.getAPIKeyID(), self->env.getAPISecretKey()));
                    }
                    bool has_tx = false;
                    {
                        const std::lock_guard<std::mutex> lock(self->mutex);
                        has_tx = !self->tx_queue.empty();
                    }
                    if (has_tx) {
                        lws_callback_on_writable(wsi);
                    }
                    return 0;
                }
                case LWS_CALLBACK_CLIENT_CONNECTION_ERROR: {
                    const std::string detail = (in != nullptr && len > 0)
                                                   ? std::string(static_cast<const char*>(in), len)
                                                   : "connection error";
                    const Status err(1, "WebSocket connection failed: " + detail);
                    self->active_wsi = nullptr;
                    self->emitError(err);
                    self->settleConnect(err);
                    self->requestStopInternal();
                    return -1;
                }
                case LWS_CALLBACK_CLIENT_RECEIVE: {
                    const std::size_t max_bytes =
                        self->config.max_frame_bytes == 0 ? kDefaultMaxFrameBytes : self->config.max_frame_bytes;
                    if (len > max_bytes || self->rx_buffer.size() > max_bytes - len) {
                        self->rx_buffer.clear();
                        self->rx_buffer.shrink_to_fit();
                        const Status err(1, "Incoming WebSocket frame exceeded max_frame_bytes");
                        self->emitError(err);
                        self->requestStopInternal();
                        return -1;
                    }
                    if (in != nullptr && len > 0) {
                        self->rx_buffer.append(static_cast<const char*>(in), len);
                    }
                    if (lws_is_final_fragment(wsi) != 0 && lws_remaining_packet_payload(wsi) == 0) {
                        const std::string completed = std::move(self->rx_buffer);
                        self->rx_buffer.clear();
                        self->handleFrame(completed);
                        bool stopping = false;
                        {
                            const std::lock_guard<std::mutex> lock(self->mutex);
                            stopping = self->stop_requested;
                        }
                        if (stopping) {
                            return -1;
                        }
                    }
                    return 0;
                }
                case LWS_CALLBACK_CLIENT_WRITEABLE: {
                    std::string next_msg;
                    bool more = false;
                    bool stopping = false;
                    {
                        const std::lock_guard<std::mutex> lock(self->mutex);
                        stopping = self->stop_requested;
                        if (!stopping && !self->tx_queue.empty()) {
                            next_msg = std::move(self->tx_queue.front());
                            self->tx_queue.pop_front();
                            more = !self->tx_queue.empty();
                        }
                    }
                    if (stopping) {
                        return -1;
                    }
                    if (!next_msg.empty()) {
                        struct CleanseGuard {
                            std::string& text;
                            ~CleanseGuard() noexcept { cleanseText(text); }
                        };
                        const CleanseGuard cleanse_next{next_msg};
                        std::vector<unsigned char> wire(LWS_PRE + next_msg.size());
                        std::memcpy(wire.data() + LWS_PRE, next_msg.data(), next_msg.size());
                        const int written = lws_write(wsi, wire.data() + LWS_PRE, next_msg.size(), LWS_WRITE_TEXT);
                        const std::size_t expected = next_msg.size();
                        OPENSSL_cleanse(wire.data(), wire.size());
                        if (written < 0 || static_cast<std::size_t>(written) < expected) {
                            const Status err(1, "WebSocket write failed");
                            self->emitError(err);
                            self->requestStopInternal();
                            return -1;
                        }
                    }
                    if (more) {
                        lws_callback_on_writable(wsi);
                    }
                    return 0;
                }
                case LWS_CALLBACK_CLIENT_CLOSED: {
                    self->active_wsi = nullptr;
                    self->settleConnect(Status(1, "WebSocket closed before handshake completed"));
                    self->requestStopInternal();
                    return 0;
                }
                case LWS_CALLBACK_EVENT_WAIT_CANCELLED: {
                    if (self->active_wsi != nullptr) {
                        bool has_tx = false;
                        {
                            const std::lock_guard<std::mutex> lock(self->mutex);
                            has_tx = !self->tx_queue.empty();
                        }
                        if (has_tx) {
                            lws_callback_on_writable(self->active_wsi);
                        }
                    }
                    return 0;
                }
                default:
                    return 0;
            }
        } catch (const std::exception& ex) {
            self->handleCallbackException(ex.what(), true);
            return -1;
        } catch (...) {
            self->handleCallbackException(nullptr, true);
            return -1;
        }
    }

    void serviceLoop(const ParsedWebSocketUrl& parsed) noexcept {
        struct ServiceCleanup {
            Impl& self;
            lws_context* ctx{nullptr};
            ~ServiceCleanup() noexcept {
                if (ctx != nullptr) {
                    {
                        const std::lock_guard<std::mutex> lock(self.cancel_mutex);
                        self.cancel_context = nullptr;
                    }
                    self.active_wsi = nullptr;
                    lws_context_destroy(ctx);
#if ALPACA_LWS_TLS_IS_OPENSSL
                    OPENSSL_thread_stop();
#endif
                }
                self.finishService();
            }
        };
        ServiceCleanup cleanup{*this, nullptr};
        try {
            on_service_thread = true;
            // Register library cleanup before callbacks can retire a worker.
            keepOpenSslInitialized();
            (void)retiredServices();
            bool already_stopped = false;
            {
                const std::lock_guard<std::mutex> lock(mutex);
                already_stopped = stop_requested;
            }
            if (already_stopped) {
                return;
            }

            setState(ConnectionState::Connecting);
            {
                const std::lock_guard<std::mutex> lock(mutex);
                already_stopped = stop_requested;
            }
            if (already_stopped) {
                setState(ConnectionState::Disconnecting);
                return;
            }

            lws_context_creation_info info{};
            info.port = CONTEXT_PORT_NO_LISTEN;
            info.protocols = protocols.data();
            info.options = LWS_SERVER_OPTION_DO_SSL_GLOBAL_INIT;
            info.retry_and_idle_policy = &retry_policy;
            info.user = this;

            lws_context* ctx = lws_create_context(&info);
            if (ctx == nullptr) {
                const Status err(1, "Failed to create libwebsockets context");
                emitError(err);
                settleConnect(err);
                return;
            }
            cleanup.ctx = ctx;
            {
                const std::lock_guard<std::mutex> lock(cancel_mutex);
                cancel_context = ctx;
            }

            const std::string header_host =
                parsed.host.find(':') != std::string::npos ? ("[" + parsed.host + "]") : parsed.host;
            const bool default_port = (parsed.use_tls && parsed.port == 443) || (!parsed.use_tls && parsed.port == 80);
            const std::string host_header =
                default_port ? header_host : (header_host + ":" + std::to_string(parsed.port));

            lws_client_connect_info ccinfo{};
            ccinfo.context = ctx;
            ccinfo.address = parsed.host.c_str();
            ccinfo.port = static_cast<int>(parsed.port);
            ccinfo.path = parsed.path.c_str();
            ccinfo.host = host_header.c_str();
            ccinfo.origin = host_header.c_str();
            ccinfo.local_protocol_name = "alpaca-ws";
            ccinfo.protocol = nullptr;
            ccinfo.ssl_connection = parsed.use_tls ? LCCSCF_USE_SSL : 0;
            ccinfo.userdata = this;

            if (lws_client_connect_via_info(&ccinfo) == nullptr) {
                const Status err(1, "Failed to initiate WebSocket connection");
                emitError(err);
                settleConnect(err);
                return;
            }

            while (true) {
                bool stopping = false;
                bool has_tx = false;
                {
                    const std::lock_guard<std::mutex> lock(mutex);
                    stopping = stop_requested;
                    has_tx = !tx_queue.empty();
                }
                if (stopping) {
                    break;
                }
                if (active_wsi != nullptr && has_tx) {
                    lws_callback_on_writable(active_wsi);
                }
                if (lws_service(ctx, 50) < 0) {
                    break;
                }
            }

            setState(ConnectionState::Disconnecting);
        } catch (const std::exception& ex) {
            handleCallbackException(ex.what(), true);
            setState(ConnectionState::Disconnecting);
        } catch (...) {
            handleCallbackException(nullptr, true);
            setState(ConnectionState::Disconnecting);
        }
    }

    void finishService() noexcept {
        struct FinishGuard {
            Impl& self;
            ~FinishGuard() noexcept {
                const std::lock_guard<std::mutex> lock(self.mutex);
                self.running = false;
                self.cv.notify_all();
            }
        };
        const FinishGuard guard{*this};
        {
            const std::lock_guard<std::mutex> lock(mutex);
            if (!connect_settled) {
                connect_status = std::move(fallback_exit_error);
                connect_settled = true;
                cv.notify_all();
            }
            cleanseTxQueueLocked();
        }
        setState(ConnectionState::Disconnected);
    }

    // Move-only worker thread handle with a strictly non-blocking tryReap()
    // that reclaims exited workers without blocking the caller or spawning a
    // background thread.
    class WorkerThread {
    public:
        WorkerThread() noexcept = default;

        explicit WorkerThread(std::function<void()> task) {
#if ALPACA_USE_PTHREAD_TRYJOIN
            std::unique_ptr<StartData> data = std::make_unique<StartData>(StartData{std::move(task)});
            const int rc = pthread_create(&handle_, nullptr, &WorkerThread::startRoutine, data.get());
            if (rc != 0) {
                throw std::system_error(rc, std::generic_category(), "pthread_create failed");
            }
            const StartData* const transferred = data.release();
            (void)transferred;
            joinable_ = true;
#elif ALPACA_USE_PTHREAD_EXIT_KEY
            exited_ = std::make_shared<std::atomic<bool>>(false);
            std::unique_ptr<StartData> data = std::make_unique<StartData>(StartData{std::move(task), exited_});
            const int rc = pthread_create(&handle_, nullptr, &WorkerThread::startRoutine, data.get());
            if (rc != 0) {
                exited_.reset();
                throw std::system_error(rc, std::generic_category(), "pthread_create failed");
            }
            const StartData* const transferred = data.release();
            (void)transferred;
            joinable_ = true;
#else
            thread_ = std::thread(std::move(task));
#endif
        }

        WorkerThread(const WorkerThread&) = delete;
        WorkerThread& operator=(const WorkerThread&) = delete;

        WorkerThread(WorkerThread&& other) noexcept { moveFrom(std::move(other)); }

        WorkerThread& operator=(WorkerThread&& other) noexcept {
            if (this != &other) {
                if (joinable()) {
                    std::terminate();
                }
                moveFrom(std::move(other));
            }
            return *this;
        }

        ~WorkerThread() {
            if (joinable()) {
                std::terminate();
            }
        }

        [[nodiscard]] bool joinable() const noexcept {
#if ALPACA_USE_PTHREAD_TRYJOIN || ALPACA_USE_PTHREAD_EXIT_KEY
            return joinable_;
#else
            return thread_.joinable();
#endif
        }

        [[nodiscard]] bool isCurrentThread() const noexcept {
#if ALPACA_USE_PTHREAD_TRYJOIN || ALPACA_USE_PTHREAD_EXIT_KEY
            return joinable_ && pthread_equal(handle_, pthread_self()) != 0;
#else
            return thread_.joinable() && thread_.get_id() == std::this_thread::get_id();
#endif
        }

        [[nodiscard]] bool tryReap() noexcept {
            if (!joinable()) {
                return true;
            }
            if (isCurrentThread()) {
                return false;
            }
#if ALPACA_USE_PTHREAD_TRYJOIN
            const int rc = pthread_tryjoin_np(handle_, nullptr);
            if (rc == 0) {
                joinable_ = false;
                handle_ = pthread_t{};
                return true;
            }
            return false;
#elif ALPACA_USE_PTHREAD_EXIT_KEY
            if (exited_ && exited_->load(std::memory_order_acquire)) {
                detach();
                return !joinable_;
            }
            return false;
#elif defined(_WIN32)
            const DWORD wait_rc = WaitForSingleObject(static_cast<HANDLE>(thread_.native_handle()), 0);
            if (wait_rc != WAIT_OBJECT_0) {
                return false;
            }
            try {
                thread_.join();
                return true;
            } catch (...) {  // NOLINT(bugprone-empty-catch): treat failed join as not yet reaped
                return false;
            }
#else
            return false;
#endif
        }

        void join() {
            if (!joinable()) {
                throw std::system_error(std::make_error_code(std::errc::invalid_argument));
            }
            if (isCurrentThread()) {
                throw std::system_error(std::make_error_code(std::errc::resource_deadlock_would_occur));
            }
#if ALPACA_USE_PTHREAD_TRYJOIN || ALPACA_USE_PTHREAD_EXIT_KEY
            const int rc = pthread_join(handle_, nullptr);
            if (rc != 0) {
                throw std::system_error(rc, std::generic_category(), "pthread_join failed");
            }
            joinable_ = false;
            handle_ = pthread_t{};
#if ALPACA_USE_PTHREAD_EXIT_KEY
            exited_.reset();
#endif
#else
            thread_.join();
#endif
        }

        void detach() noexcept {
            if (!joinable()) {
                return;
            }
#if ALPACA_USE_PTHREAD_TRYJOIN || ALPACA_USE_PTHREAD_EXIT_KEY
            (void)pthread_detach(handle_);
            joinable_ = false;
            handle_ = pthread_t{};
#if ALPACA_USE_PTHREAD_EXIT_KEY
            exited_.reset();
#endif
#else
            try {
                thread_.detach();
            } catch (...) {  // NOLINT(bugprone-empty-catch): best-effort detach
            }
#endif
        }

    private:
#if ALPACA_USE_PTHREAD_TRYJOIN
        struct StartData {
            std::function<void()> fn;
        };

        static void* startRoutine(void* arg) noexcept {
            const std::unique_ptr<StartData> data(static_cast<StartData*>(arg));
            try {
                data->fn();
            } catch (...) {
                std::terminate();
            }
            return nullptr;
        }

        void moveFrom(WorkerThread&& other) noexcept {
            handle_ = other.handle_;
            joinable_ = other.joinable_;
            other.handle_ = pthread_t{};
            other.joinable_ = false;
        }

        pthread_t handle_{};
        bool joinable_{false};
#elif ALPACA_USE_PTHREAD_EXIT_KEY
        struct StartData {
            std::function<void()> fn;
            std::shared_ptr<std::atomic<bool>> exited;
        };

        struct ExitKey {
            pthread_key_t key{};
            bool valid{false};
        };

        static ExitKey exitKey() noexcept {
            static const ExitKey created = []() noexcept {
                ExitKey result{};
                result.valid = pthread_key_create(&result.key, &WorkerThread::onThreadExit) == 0;
                return result;
            }();
            return created;
        }

        static void onThreadExit(void* arg) noexcept {
            const std::unique_ptr<std::shared_ptr<std::atomic<bool>>> slot(
                static_cast<std::shared_ptr<std::atomic<bool>>*>(arg));
            if (slot && *slot) {
                (*slot)->store(true, std::memory_order_release);
            }
        }

        static void* startRoutine(void* arg) noexcept {
            std::unique_ptr<StartData> data(static_cast<StartData*>(arg));
            std::shared_ptr<std::atomic<bool>> exited = std::move(data->exited);
            bool key_registered = false;
            const ExitKey key = exitKey();
            if (key.valid && exited) {
                std::unique_ptr<std::shared_ptr<std::atomic<bool>>> slot(
                    new (std::nothrow) std::shared_ptr<std::atomic<bool>>(exited));
                if (slot && pthread_setspecific(key.key, slot.get()) == 0) {
                    const std::shared_ptr<std::atomic<bool>>* const transferred = slot.release();
                    (void)transferred;
                    key_registered = true;
                }
            }
            std::function<void()> fn = std::move(data->fn);
            data.reset();
            try {
                fn();
            } catch (...) {
                std::terminate();
            }
            if (!key_registered && exited) {
                exited->store(true, std::memory_order_release);
            }
            return nullptr;
        }

        void moveFrom(WorkerThread&& other) noexcept {
            handle_ = other.handle_;
            joinable_ = other.joinable_;
            exited_ = std::move(other.exited_);
            other.handle_ = pthread_t{};
            other.joinable_ = false;
        }

        pthread_t handle_{};
        bool joinable_{false};
        std::shared_ptr<std::atomic<bool>> exited_;
#else
        void moveFrom(WorkerThread&& other) noexcept { thread_ = std::move(other.thread_); }

        std::thread thread_;
#endif
    };

    struct RetiredServices {
        static std::shared_ptr<RetiredServices> shared() {
            struct State {
                std::mutex mutex;
                std::shared_ptr<RetiredServices> pool;
                bool exiting{false};
            };
            static State* const state = []() {
                State* const created = new State{};
                created->pool = std::make_shared<RetiredServices>();
                static struct ExitGuard {
                    State* target;
                    ~ExitGuard() noexcept {
                        std::shared_ptr<RetiredServices> pool;
                        {
                            const std::lock_guard<std::mutex> lock(target->mutex);
                            target->exiting = true;
                            pool = std::move(target->pool);
                        }
                        try {
                            if (pool) {
                                (void)pool->reap(true);
                            }
                        } catch (...) {  // NOLINT(bugprone-empty-catch): process exit cleanup
                        }
                    }
                } exit_guard{created};
                (void)exit_guard;
                return created;
            }();
            const std::lock_guard<std::mutex> lock(state->mutex);
            return state->exiting ? std::shared_ptr<RetiredServices>{} : state->pool;
        }

        void adopt(WorkerThread worker) noexcept {
            const bool incoming_reaped = !worker.joinable() || worker.tryReap();
            try {
                const std::lock_guard<std::mutex> lock(mutex);
                if (exiting) {
                    if (!incoming_reaped) {
                        worker.detach();
                    }
                    return;
                }
                sweepLocked();
                if (!incoming_reaped) {
                    entries.push_back(std::move(worker));
                }
            } catch (...) {  // NOLINT(bugprone-empty-catch): detach rather than terminate on OOM
                if (worker.joinable()) {
                    worker.detach();
                }
            }
        }

        void tryReap() noexcept {
            try {
                const std::lock_guard<std::mutex> lock(mutex);
                sweepLocked();
            } catch (...) {  // NOLINT(bugprone-empty-catch): best-effort non-blocking sweep
            }
        }

        ~RetiredServices() noexcept {
            try {
                (void)reap(true);
            } catch (...) {  // NOLINT(bugprone-empty-catch): process exit cannot propagate exceptions
            }
        }

        void sweepLocked() {
            std::size_t kept = 0;
            for (std::size_t i = 0; i < entries.size(); ++i) {
                if (!entries[i].tryReap()) {
                    if (kept != i) {
                        entries[kept] = std::move(entries[i]);
                    }
                    ++kept;
                }
            }
            entries.resize(kept);
        }

        bool reap(bool mark_exiting = false) {
            bool joined_any = false;
            for (;;) {
                std::vector<WorkerThread> batch;
                {
                    const std::lock_guard<std::mutex> lock(mutex);
                    if (entries.empty()) {
                        if (mark_exiting) {
                            exiting = true;
                        }
                        return joined_any;
                    }
                    batch.swap(entries);
                }
                std::vector<WorkerThread> self_threads;
                bool pass_joined = false;
                for (WorkerThread& worker : batch) {
                    if (!worker.joinable()) {
                        continue;
                    }
                    if (worker.isCurrentThread()) {
                        if (mark_exiting) {
                            worker.detach();
                        } else {
                            self_threads.push_back(std::move(worker));
                        }
                    } else {
                        try {
                            worker.join();
                            joined_any = true;
                            pass_joined = true;
                        } catch (...) {  // NOLINT(bugprone-empty-catch): continue reaping workers
                            worker.detach();
                        }
                    }
                }
                if (!self_threads.empty()) {
                    const std::lock_guard<std::mutex> lock(mutex);
                    for (WorkerThread& self_worker : self_threads) {
                        if (exiting) {
                            self_worker.detach();
                        } else {
                            entries.push_back(std::move(self_worker));
                        }
                    }
                    if (!pass_joined) {
                        return joined_any;
                    }
                }
            }
        }

        std::mutex mutex;
        std::vector<WorkerThread> entries;
        bool exiting{false};
    };

    static std::shared_ptr<RetiredServices> retiredServices() { return RetiredServices::shared(); }

    [[nodiscard]] bool hasActiveWaiterLocked(std::uint64_t target) const noexcept {
        return std::find(active_waiters.begin(), active_waiters.end(), target) != active_waiters.end();
    }

    // Caller must hold lifecycle_mutex; unlocks life_lock before adopting into RetiredServices.
    void adoptIfCallbackRetired(std::unique_lock<std::mutex>& life_lock) noexcept {
        WorkerThread worker;
        std::shared_ptr<RetiredServices> pool;
        {
            const std::lock_guard<std::mutex> lock(mutex);
            if (callback_retired_generation != 0 && callback_retired_generation == generation &&
                service_thread.joinable()) {
                worker = std::move(service_thread);
                pool = retired_services;
            }
        }
        if (worker.joinable()) {
            life_lock.unlock();
            if (pool) {
                pool->adopt(std::move(worker));
            } else {
                worker.detach();
            }
        }
    }

    struct WaiterGuard {
        // Caller must hold target.mutex with capacity reserved in active_waiters.
        WaiterGuard(Impl& target, std::uint64_t gen, std::adopt_lock_t /*tag*/) : self(target), target_gen(gen) {
            self.active_waiters.push_back(target_gen);
        }

        WaiterGuard(const WaiterGuard&) = delete;
        WaiterGuard& operator=(const WaiterGuard&) = delete;
        WaiterGuard(WaiterGuard&&) = delete;
        WaiterGuard& operator=(WaiterGuard&&) = delete;

        ~WaiterGuard() noexcept {
            bool should_join = false;
            {
                const std::lock_guard<std::mutex> lock(self.mutex);
                const std::vector<std::uint64_t>::iterator it =
                    std::find(self.active_waiters.begin(), self.active_waiters.end(), target_gen);
                if (it != self.active_waiters.end()) {
                    self.active_waiters.erase(it);
                }
                should_join = self.retired && self.generation == target_gen &&
                              self.callback_retired_generation != target_gen &&
                              !self.hasActiveWaiterLocked(target_gen) && !on_service_thread;
            }
            if (should_join) {
                std::unique_lock<std::mutex> life_lock(self.lifecycle_mutex);
                bool callback_retired = false;
                {
                    const std::lock_guard<std::mutex> lock(self.mutex);
                    callback_retired =
                        self.callback_retired_generation != 0 && self.callback_retired_generation == target_gen;
                }
                if (!callback_retired && self.generation == target_gen && self.service_thread.joinable()) {
                    try {
                        self.service_thread.join();
                    } catch (...) {  // NOLINT(bugprone-empty-catch): destructor cannot propagate exceptions
                        self.service_thread.detach();
                    }
                }
                self.adoptIfCallbackRetired(life_lock);
            }
        }

        Impl& self;
        std::uint64_t target_gen;
    };

    void waitForService(std::uint64_t target) {
        {
            std::unique_lock<std::mutex> lock(mutex);
            cv.wait(lock, [&]() {
                return !running || generation != target ||
                       (callback_retired_generation != 0 && callback_retired_generation == target);
            });
        }
        std::unique_lock<std::mutex> life_lock(lifecycle_mutex);
        bool skip_join = false;
        {
            const std::lock_guard<std::mutex> lock(mutex);
            skip_join = callback_retired_generation != 0 && callback_retired_generation == target;
        }
        if (!skip_join && generation == target && service_thread.joinable()) {
            service_thread.join();
        }
        adoptIfCallbackRetired(life_lock);
    }

    void stopImpl(bool wait_for_exit) {
        std::optional<WaiterGuard> waiter_guard;
        std::uint64_t target = 0;
        {
            // Keep stop() decoupled from lifecycle_mutex so a worker's thread_local
            // destructor calling stop() never deadlocks with an external join().
            const std::lock_guard<std::mutex> lock(mutex);
            stop_requested = true;
            target = generation;
            if (wait_for_exit && (callback_retired_generation == 0 || callback_retired_generation != target)) {
                active_waiters.reserve(active_waiters.size() + 1U);
                waiter_guard.emplace(*this, target, std::adopt_lock);
            } else {
                wait_for_exit = false;
            }
        }
        cancelService();
        if (wait_for_exit) {
            waitForService(target);
        }
    }

    Environment env;
    StreamConfig config;
    std::array<lws_protocols, 2> protocols{};
    lws_retry_bo_t retry_policy{};

    // Service-thread-only fields.
    // Each worker runs exactly one service loop, including all of its callbacks.
    inline static thread_local bool on_service_thread = false;
    lws* active_wsi = nullptr;
    std::string rx_buffer;
    bool sent_data_auth = false;

    // Synchronized shared state.
    mutable std::mutex mutex;
    std::condition_variable cv;
    ConnectionState state = ConnectionState::Disconnected;
    bool running = false;
    bool stop_requested = false;
    bool connect_settled = false;
    Status connect_status;
    Status fallback_callback_error{1, "WebSocket callback threw exception"};
    Status fallback_exit_error{1, "WebSocket service exited before connection"};
    std::deque<std::string> tx_queue;

    Callbacks callbacks;
    bool retired = false;
    std::uint64_t callback_retired_generation = 0;
    std::vector<std::uint64_t> active_waiters;

    std::mutex cancel_mutex;
    lws_context* cancel_context = nullptr;

    std::mutex start_mutex;
    std::mutex lifecycle_mutex;
    std::uint64_t generation = 0;
    std::shared_ptr<RetiredServices> retired_services;
    WorkerThread service_thread;
};

Client::Client(const Environment& environment, StreamConfig config)
    : impl_(std::make_shared<Impl>(environment, std::move(config))) {}

Client::~Client() {
    releaseImpl();
}

void Client::releaseImpl() noexcept {
    if (!impl_) {
        return;
    }
    Impl::Callbacks outgoing;
    try {
        {
            const std::lock_guard<std::mutex> lock(impl_->mutex);
            impl_->retired = true;
            outgoing = std::move(impl_->callbacks);
            if (Impl::on_service_thread && impl_->generation != 0 && !impl_->hasActiveWaiterLocked(impl_->generation)) {
                impl_->callback_retired_generation = impl_->generation;
            }
        }
        impl_->cv.notify_all();
        stop();
        if (Impl::on_service_thread) {
            std::unique_lock<std::mutex> lock(impl_->lifecycle_mutex, std::try_to_lock);
            if (lock.owns_lock()) {
                impl_->adoptIfCallbackRetired(lock);
            }
        }
    } catch (...) {  // NOLINT(bugprone-empty-catch): release the client even if the thread join failed.
    }
    // Clear the wrapper before releasing captures that might call stop() on it.
    impl_.reset();
}

Client::Client(Client&& other) noexcept = default;

Client& Client::operator=(Client&& other) noexcept {
    if (this != &other) {
        std::shared_ptr<Impl> incoming = std::move(other.impl_);
        releaseImpl();
        impl_ = std::move(incoming);
    }
    return *this;
}

void Client::onTradingReply(std::function<void(const Reply&)> callback) {
    if (impl_) {
        impl_->replaceCallback(impl_->callbacks.reply, std::move(callback));
    }
}

void Client::onDataMessage(std::function<void(const DataMessage&)> callback) {
    if (impl_) {
        impl_->replaceCallback(impl_->callbacks.data, std::move(callback));
    }
}

void Client::onRawMessage(std::function<void(std::string_view)> callback) {
    if (impl_) {
        impl_->replaceCallback(impl_->callbacks.raw, std::move(callback));
    }
}

void Client::onStateChange(std::function<void(ConnectionState)> callback) {
    if (impl_) {
        impl_->replaceCallback(impl_->callbacks.state, std::move(callback));
    }
}

void Client::onError(std::function<void(const Status&)> callback) {
    if (impl_) {
        impl_->replaceCallback(impl_->callbacks.error, std::move(callback));
    }
}

Status Client::start() {
    return startImpl({});
}

Status Client::startImpl(std::unique_lock<std::mutex> publication_lock) {
    std::shared_ptr<Impl> shared = impl_;
    if (!shared) {
        return {1, "WebSocket client was moved from"};
    }
    if (Impl::on_service_thread) {
        return {1, "WebSocket client cannot start from a stream callback"};
    }

    // A failed handshake must finish its cleanup before a new start can reuse the state.
    const std::unique_lock<std::mutex> start_lock(shared->start_mutex, std::try_to_lock);
    if (!start_lock.owns_lock()) {
        return {1, "WebSocket client is already starting"};
    }

    const std::string target_url = !shared->config.url.empty() ? shared->config.url
                                                               : (shared->config.mode == StreamMode::TradingUpdates
                                                                      ? shared->env.getTradingStreamURL()
                                                                      : shared->env.getDataStreamURL());

    Expected<ParsedWebSocketUrl> parsed = parseWebSocketUrl(target_url);
    if (!parsed.has_value()) {
        return parsed.error();
    }

    keepOpenSslInitialized();
    const std::shared_ptr<Impl::RetiredServices> shared_retired = Impl::retiredServices();
    if (shared_retired) {
        shared_retired->tryReap();
    }

    std::optional<Impl::WaiterGuard> waiter_guard;
    {
        std::unique_lock<std::mutex> life_lock(shared->lifecycle_mutex);
        if (shared->service_thread.joinable()) {
            bool is_retired = false;
            bool still_running = false;
            {
                const std::lock_guard<std::mutex> lock(shared->mutex);
                is_retired = shared->retired;
                still_running = shared->running;
            }
            if (is_retired) {
                shared->adoptIfCallbackRetired(life_lock);
                return {1, "WebSocket client is shutting down"};
            }
            if (still_running) {
                return {1, "WebSocket client is already running"};
            }
            shared->service_thread.join();
        }
        bool is_retired = false;
        {
            const std::lock_guard<std::mutex> lock(shared->mutex);
            if (shared->retired) {
                is_retired = true;
            } else {
                shared->stop_requested = false;
                shared->connect_settled = false;
                shared->connect_status = Status();
                shared->fallback_callback_error = Status(1, "WebSocket callback threw exception");
                shared->fallback_exit_error = Status(1, "WebSocket service exited before connection");
                shared->cleanseTxQueueLocked();
                shared->sent_data_auth = false;
                shared->rx_buffer.clear();
                shared->retired_services = shared_retired;
                shared->callback_retired_generation = 0;
                shared->active_waiters.reserve(shared->active_waiters.size() + 1U);
                shared->service_thread = Impl::WorkerThread([shared, url = *parsed]() mutable {
                    Impl::on_service_thread = true;
                    shared->serviceLoop(url);
                    shared.reset();
                });
                shared->running = true;
                ++shared->generation;
                waiter_guard.emplace(*shared, shared->generation, std::adopt_lock);
            }
        }
        if (is_retired) {
            shared->adoptIfCallbackRetired(life_lock);
            return {1, "WebSocket client is shutting down"};
        }
    }
    if (publication_lock.owns_lock()) {
        publication_lock.unlock();
    }

    const std::chrono::seconds timeout{clampSeconds(shared->config.connect_timeout, 10)};
    Status result;
    bool timed_out = false;
    {
        std::unique_lock<std::mutex> lock(shared->mutex);
        const bool settled = shared->cv.wait_for(lock, timeout, [&shared]() { return shared->connect_settled; });
        if (!settled) {
            timed_out = true;
            result = Status(1, "WebSocket connection timed out");
        } else {
            result = shared->connect_status;
        }
    }
    if (timed_out || !result.ok()) {
        shared->stopImpl(true);
    }
    return result;
}

void Client::stop() {
    // Callbacks can stop each other's streams. Neither worker may wait for the other.
    const std::shared_ptr<Impl> shared = impl_;
    if (shared) {
        shared->stopImpl(!Impl::on_service_thread);
    }
}

void Client::wait() {
    const std::shared_ptr<Impl> shared = impl_;
    if (!shared || Impl::on_service_thread) {
        return;
    }
    std::optional<Impl::WaiterGuard> waiter_guard;
    std::uint64_t generation = 0;
    {
        const std::lock_guard<std::mutex> lock(shared->mutex);
        generation = shared->generation;
        if (shared->callback_retired_generation != 0 && shared->callback_retired_generation == generation) {
            return;
        }
        shared->active_waiters.reserve(shared->active_waiters.size() + 1U);
        waiter_guard.emplace(*shared, generation, std::adopt_lock);
    }
    shared->waitForService(generation);
}

bool Client::isRunning() const {
    if (!impl_) {
        return false;
    }
    const std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->running;
}

ConnectionState Client::state() const {
    if (!impl_) {
        return ConnectionState::Disconnected;
    }
    const std::lock_guard<std::mutex> lock(impl_->mutex);
    return impl_->state;
}

Status Client::sendText(const std::string& payload) {
    if (!impl_) {
        return {1, "WebSocket client was moved from"};
    }
    const std::size_t max_bytes =
        impl_->config.max_frame_bytes == 0 ? kDefaultMaxFrameBytes : impl_->config.max_frame_bytes;
    if (payload.size() > max_bytes) {
        return {1, "Outbound WebSocket payload exceeds max_frame_bytes"};
    }
    return impl_->enqueueText(payload);
}

Status Client::subscribe(const DataStreamSubscription& subscription) {
    const MessageGenerator gen;
    return sendText(gen.dataSubscribe(subscription));
}

Status Client::unsubscribe(const DataStreamSubscription& subscription) {
    const MessageGenerator gen;
    return sendText(gen.dataUnsubscribe(subscription));
}

Status Handler::run(Environment& env) {
    if (!env.hasBeenParsed()) {
        if (Status status = env.parse(); !status.ok()) {
            return status;
        }
    }

    StreamConfig cfg;
    cfg.mode = StreamMode::TradingUpdates;
    cfg.url = env.getTradingStreamURL();
    cfg.trading_streams.clear();
    if (on_trade_update_) {
        cfg.trading_streams.insert(StreamType::TradeUpdates);
    }
    if (on_account_update_) {
        cfg.trading_streams.insert(StreamType::AccountUpdates);
    }

    std::shared_ptr<Client> client = std::make_shared<Client>(env, std::move(cfg));
    struct ErrorState {
        std::mutex mutex;
        Status terminal_error;
    };
    const std::shared_ptr<ErrorState> error_state = std::make_shared<ErrorState>();

    client->onTradingReply([this](const Reply& reply) {
        if (reply.reply_type != ReplyType::Update) {
            return;
        }
        if (reply.stream_type == StreamType::TradeUpdates && on_trade_update_) {
            on_trade_update_(reply.data);
        } else if (reply.stream_type == StreamType::AccountUpdates && on_account_update_) {
            on_account_update_(reply.data);
        }
    });
    client->onError([error_state](const Status& err) {
        const std::lock_guard<std::mutex> lock(error_state->mutex);
        if (error_state->terminal_error.ok()) {
            error_state->terminal_error = err;
        }
    });

    struct ActiveClientGuard {
        Handler& handler;
        std::shared_ptr<Client> client;
        bool needs_stop{true};
        ~ActiveClientGuard() noexcept {
            {
                const std::lock_guard<std::mutex> lock(handler.client_mutex_);
                if (handler.active_client_ == client) {
                    handler.active_client_.reset();
                }
            }
            if (needs_stop && client) {
                try {
                    client->stop();
                } catch (...) {  // NOLINT(bugprone-empty-catch): destructor cannot propagate exceptions
                }
            }
        }
    };

    // Make the client visible to stop() only once its worker exists, before waiting for the handshake.
    std::unique_lock<std::mutex> publication_lock(client_mutex_);
    if (active_client_) {
        return {1, "WebSocket handler is already running"};
    }
    active_client_ = client;
    ActiveClientGuard active_guard{*this, client, true};
    Status start_status = client->startImpl(std::move(publication_lock));
    if (!start_status.ok()) {
        active_guard.needs_stop = false;
        return start_status;
    }

    client->wait();
    active_guard.needs_stop = false;

    const std::lock_guard<std::mutex> lock(error_state->mutex);
    return error_state->terminal_error;
}

void Handler::stop() {
    std::shared_ptr<Client> client;
    {
        const std::lock_guard<std::mutex> lock(client_mutex_);
        client = active_client_;
    }
    if (client) {
        client->stop();
    }
}

}  // namespace alpaca::markets::stream
