#pragma once

#include <alpaca/markets/models/bars.hpp>
#include <alpaca/markets/models/quote.hpp>
#include <alpaca/markets/models/status.hpp>
#include <alpaca/markets/models/trade.hpp>
#include <alpaca/markets/rest/config.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace alpaca::markets::stream {

/// Raw JSON payload string delivered to stream callbacks.
using DataType = std::string;

/// Default empty JSON object string for Reply::data.
inline const DataType kDefaultData = "{}";  // NOLINT(bugprone-throwing-static-initialization)

/**
 * @brief Trading update stream channels supported by Alpaca Trading WebSocket API.
 */
enum class StreamType {
    /// Unrecognized stream channel.
    Unknown,
    /// Real-time order fill and lifecycle updates (`trade_updates`).
    TradeUpdates,
    /// Real-time account state changes (`account_updates`).
    AccountUpdates,
};

/**
 * @brief Envelope reply types on the Alpaca Trading WebSocket stream.
 */
enum class ReplyType {
    /// Unrecognized reply.
    Unknown,
    /// Authentication response (`authorization`).
    Authorization,
    /// Subscription confirmation (`listening`).
    Listening,
    /// Data event (`trade_updates` or `account_updates`).
    Update,
};

/**
 * @brief Subscription sets for Alpaca Market Data v2, Crypto v1beta3, and Options v1beta1 streams.
 */
struct DataStreamSubscription {
    /// Symbols subscribed to real-time trade prints.
    std::vector<std::string> trades;
    /// Symbols subscribed to real-time NBBO/crypto quotes.
    std::vector<std::string> quotes;
    /// Symbols subscribed to real-time minute bars.
    std::vector<std::string> bars;

    /// Return true when no trade, quote, or bar symbols are present.
    [[nodiscard]] bool empty() const noexcept { return trades.empty() && quotes.empty() && bars.empty(); }
};

/**
 * @brief Message discriminator (`"T"`) for Alpaca Market Data v2, Crypto v1beta3, and Options v1beta1 frames.
 */
enum class DataMessageType {
    /// Unrecognized message type.
    Unknown,
    /// Protocol status confirmation (`"success"`).
    Success,
    /// Protocol or subscription error (`"error"`).
    Error,
    /// Active subscription summary (`"subscription"`).
    Subscription,
    /// Real-time trade event (`"t"`).
    Trade,
    /// Real-time quote event (`"q"`).
    Quote,
    /// Real-time bar event (`"b"`).
    Bar,
};

/**
 * @brief Decoded event from an Alpaca Market Data v2, Crypto v1beta3, or Options v1beta1 WebSocket frame.
 */
struct DataMessage {
    /// Message type discriminator.
    DataMessageType type = DataMessageType::Unknown;
    /// Symbol (`"S"`) for trade, quote, and bar events.
    std::string symbol;
    /// Status or error message (`"msg"`).
    std::string message;
    /// Numeric error code (`"code"`) when `type == DataMessageType::Error`.
    int error_code = 0;
    /// Raw JSON representation of the event object when needed by callers.
    std::string raw_json;
    /// Populated when `type == DataMessageType::Trade`.
    std::optional<Trade> trade;
    /// Populated when `type == DataMessageType::Quote`.
    std::optional<Quote> quote;
    /// Populated when `type == DataMessageType::Bar`.
    std::optional<Bar> bar;
};

/**
 * @brief Parsed components of a `ws://` or `wss://` endpoint URL.
 */
struct ParsedWebSocketUrl {
    /// True for `wss://`, false for `ws://`.
    bool use_tls = true;
    /// Target hostname or IP literal.
    std::string host;
    /// TCP port (defaults to 443 for `wss://`, 80 for `ws://`).
    std::uint16_t port = 443;
    /// Request path starting with `'/'`.
    std::string path = "/";
};

/**
 * @brief Parse and validate a WebSocket URL (`ws://` or `wss://`).
 * @param url WebSocket endpoint URL.
 * @return Parsed URL components or a validation error Status.
 */
[[nodiscard]] Expected<ParsedWebSocketUrl> parseWebSocketUrl(std::string_view url);

/**
 * @brief Serializer for Trading Updates, Market Data v2, Crypto v1beta3, and Options v1beta1 control frames.
 */
class MessageGenerator {
public:
    /// Build a Trading Updates `authenticate` frame.
    [[nodiscard]] std::string authentication(const std::string& key_id, const std::string& secret_key) const;

    /// Build a Trading Updates `listen` frame for the requested streams.
    [[nodiscard]] std::string listen(const std::set<StreamType>& streams) const;

    /// Build a Market Data v2, Crypto v1beta3, or Options v1beta1 `auth` frame.
    [[nodiscard]] std::string dataAuthentication(const std::string& key_id, const std::string& secret_key) const;

    /// Build a Market Data v2, Crypto v1beta3, or Options v1beta1 `subscribe` frame.
    [[nodiscard]] std::string dataSubscribe(const DataStreamSubscription& subscription) const;

    /// Build a Market Data v2, Crypto v1beta3, or Options v1beta1 `unsubscribe` frame.
    [[nodiscard]] std::string dataUnsubscribe(const DataStreamSubscription& subscription) const;
};

/**
 * @brief Parsed Trading Updates WebSocket envelope.
 */
class Reply {
public:
    /// Construct a Reply with optional type, stream channel, and JSON data payload.
    explicit Reply(ReplyType reply_type = ReplyType::Unknown, StreamType stream_type = StreamType::Unknown,
                   DataType data = kDefaultData)
        : reply_type(reply_type), stream_type(stream_type), data(std::move(data)) {}

    /// Envelope reply category.
    ReplyType reply_type;
    /// Target stream channel when `reply_type == ReplyType::Update`.
    StreamType stream_type;
    /// JSON string representation of the `"data"` object.
    std::string data;
};

/**
 * @brief Parse a Trading Updates stream frame into a Reply object.
 * @param text Raw JSON text or binary frame payload.
 * @return Pair of `(Status, Reply)`.
 */
std::pair<Status, Reply> parseReply(const std::string& text);

/**
 * @brief Parse a JSON array of Market Data v2, Crypto v1beta3, or Options v1beta1 events.
 * @note Live option streams require binary MessagePack decoding, which is not yet implemented.
 * @param payload Raw WebSocket frame text.
 * @return Vector of decoded DataMessage entries or a parse error Status.
 */
[[nodiscard]] Expected<std::vector<DataMessage>> parseDataMessages(std::string_view payload);

/**
 * @brief Operating mode for stream::Client.
 */
enum class StreamMode {
    /// Alpaca Trading Updates stream (`authenticate` + `listen`).
    TradingUpdates,
    /// Alpaca Market Data v2 or Crypto v1beta3 JSON stream (`auth` + `subscribe`).
    MarketData,
};

/**
 * @brief Connection lifecycle state of stream::Client.
 */
enum class ConnectionState {
    /// No active connection.
    Disconnected,
    /// TCP/TLS/WebSocket handshake in progress.
    Connecting,
    /// WebSocket connected, authentication pending or disabled.
    Connected,
    /// Authenticated with Alpaca and ready for subscriptions/events.
    Authenticated,
    /// Graceful shutdown in progress.
    Disconnecting,
};

/**
 * @brief Configuration for stream::Client.
 */
struct StreamConfig {
    /// Trading Updates vs Market Data v2 protocol mode.
    StreamMode mode = StreamMode::TradingUpdates;
    /// Explicit `wss://` or `ws://` URL. Defaults to the Environment URL for the selected mode.
    /// `kOptionDataStreamURLIndicative` and `kOptionDataStreamURLOPRA` identify live option feeds,
    /// but the client cannot yet decode their binary MessagePack frames.
    std::string url;
    /// Channels subscribed automatically after authentication in `TradingUpdates` mode.
    std::set<StreamType> trading_streams = {StreamType::TradeUpdates, StreamType::AccountUpdates};
    /// Symbols subscribed automatically after authentication in `MarketData` mode.
    DataStreamSubscription data_subscription;
    /// Maximum incoming WebSocket frame size in bytes (disconnects with error if exceeded).
    std::size_t max_frame_bytes = std::size_t{4} * 1024U * 1024U;
    /// Initial handshake timeout, capped at 65,535 seconds. Nonpositive values use 10 seconds.
    std::chrono::seconds connect_timeout{10};
    /// Keep-alive WebSocket ping interval.
    std::chrono::seconds ping_interval{30};
    /// Idle hangup timeout when no peer frames/pongs arrive.
    std::chrono::seconds idle_timeout{60};
    /// Automatically send authentication and initial subscription frames after connecting.
    bool auto_authenticate = true;
};

/**
 * @brief TLS-verified WebSocket streaming client backed by libwebsockets and OpenSSL.
 *
 * Manages a dedicated background service thread, bounded incoming frame reassembly,
 * automatic authentication/subscription, and safe shutdown from any thread (including callbacks).
 * Destruction and move assignment cancel pending callbacks. A callback already running
 * keeps its captures until it returns. Neither that callback nor its capture destructors
 * should use a destroyed or reassigned client. Coordinate moves and destruction with
 * other users of the client object.
 */
class Client {
public:
    /**
     * @brief Construct a streaming client using credentials/URLs from `environment` and `config`.
     * @param environment Configured Environment holding API credentials and default stream URLs.
     * @param config Stream mode, URL override, subscriptions, and frame/timeout bounds.
     */
    explicit Client(const Environment& environment, StreamConfig config = StreamConfig{});

    /// Stop the background service thread and close the WebSocket cleanly.
    ~Client();

    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;
    /// Move-construct a streaming client.
    Client(Client&& other) noexcept;
    /// Move-assign a streaming client.
    Client& operator=(Client&& other) noexcept;

    /// Register a callback invoked for parsed Trading Updates replies.
    void onTradingReply(std::function<void(const Reply&)> callback);
    /// Register a callback invoked for parsed JSON market data events.
    void onDataMessage(std::function<void(const DataMessage&)> callback);
    /// Register a callback invoked for every raw incoming WebSocket frame payload.
    void onRawMessage(std::function<void(std::string_view)> callback);
    /// Register a callback invoked whenever ConnectionState changes.
    void onStateChange(std::function<void(ConnectionState)> callback);
    /// Register a callback invoked on transport, protocol, or frame-limit errors.
    void onError(std::function<void(const Status&)> callback);

    /**
     * @brief Start the background WebSocket thread and wait for the handshake to complete.
     * @return `Status()` once connected, or an error on failure or from any stream callback.
     */
    Status start();

    /// Request graceful shutdown and join the service thread. From any stream callback,
    /// including another client's callback, only request shutdown to avoid mutual joins.
    void stop();

    /// Wait for the current service thread to exit. Returns immediately from any stream callback.
    void wait();

    /// Return true while the background service thread is active.
    [[nodiscard]] bool isRunning() const;

    /// Return the current connection lifecycle state.
    [[nodiscard]] ConnectionState state() const;

    /// Queue a raw JSON text frame to send asynchronously on the active connection.
    Status sendText(const std::string& payload);

    /// Send a Market Data v2, Crypto v1beta3, or Options v1beta1 `subscribe` frame.
    Status subscribe(const DataStreamSubscription& subscription);

    /// Send a Market Data v2, Crypto v1beta3, or Options v1beta1 `unsubscribe` frame.
    Status unsubscribe(const DataStreamSubscription& subscription);

private:
    friend class Handler;
    Status startImpl(std::unique_lock<std::mutex> publication_lock);
    void releaseImpl() noexcept;

    struct Impl;
    std::shared_ptr<Impl> impl_;
};

/**
 * @brief Blocking Trading Updates stream handler dispatching trade and account events.
 */
class Handler {
public:
    Handler() = delete;

    /**
     * @brief Construct a Handler with callbacks for trade and account update JSON payloads.
     * @param on_trade_update Callback invoked on `trade_updates` events.
     * @param on_account_update Callback invoked on `account_updates` events.
     */
    Handler(std::function<void(DataType)> on_trade_update, std::function<void(DataType)> on_account_update)
        : on_trade_update_(std::move(on_trade_update)), on_account_update_(std::move(on_account_update)) {}

    /**
     * @brief Connect to the Trading Updates stream, authenticate, listen, and block until stopped or closed.
     * @param env Environment providing credentials and trading stream URL (parsed automatically if needed).
     * @return `Status()` on clean shutdown or peer close, or an error on failure or from a stream callback.
     */
    Status run(Environment& env);

    /// Stop an active run() loop cleanly from another thread or from inside a callback.
    void stop();

private:
    std::function<void(DataType)> on_trade_update_;
    std::function<void(DataType)> on_account_update_;
    std::mutex client_mutex_;
    std::shared_ptr<Client> active_client_;
};

}  // namespace alpaca::markets::stream
