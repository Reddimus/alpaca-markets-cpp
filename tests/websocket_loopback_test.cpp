#include <alpaca/markets/streaming.hpp>

#include <gtest/gtest.h>
#include <libwebsockets.h>

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace alpaca::markets::stream {
namespace {

class LoopbackWsServer {
public:
    using OnMessage = std::function<std::vector<std::string>(const std::string& incoming)>;

    LoopbackWsServer(std::vector<std::string> on_connect_frames, OnMessage on_message)
        : on_connect_(std::move(on_connect_frames)), on_message_(std::move(on_message)) {
        protocols_[0] = lws_protocols{"test-ws", &LoopbackWsServer::callback, 0, 65536, 0, nullptr, 0};
        protocols_[1] = lws_protocols{nullptr, nullptr, 0, 0, 0, nullptr, 0};

        lws_set_log_level(0, nullptr);
        lws_context_creation_info ctx_info{};
        ctx_info.port = CONTEXT_PORT_NO_LISTEN;
        ctx_info.options = LWS_SERVER_OPTION_EXPLICIT_VHOSTS;
        ctx_info.user = this;
        context_ = lws_create_context(&ctx_info);
        EXPECT_NE(context_, nullptr);

        lws_context_creation_info vhost_info{};
        vhost_info.port = 0;
        vhost_info.iface = "127.0.0.1";
        vhost_info.protocols = protocols_.data();
        vhost_info.user = this;
        lws_vhost* vhost = lws_create_vhost(context_, &vhost_info);
        EXPECT_NE(vhost, nullptr);
        port_ = lws_get_vhost_listen_port(vhost);
        EXPECT_GT(port_, 0);

        thread_ = std::thread([this]() {
            while (!stop_.load()) {
                lws_service(context_, 25);
            }
        });
    }

    ~LoopbackWsServer() {
        stop_.store(true);
        if (context_ != nullptr) {
            lws_cancel_service(context_);
        }
        if (thread_.joinable()) {
            thread_.join();
        }
        if (context_ != nullptr) {
            lws_context_destroy(context_);
        }
    }

    [[nodiscard]] std::string url(const std::string& path = "/stream") const {
        return "ws://127.0.0.1:" + std::to_string(port_) + path;
    }

    [[nodiscard]] std::vector<std::string> receivedMessages() const {
        const std::lock_guard<std::mutex> lock(mutex_);
        return received_;
    }

private:
    static int callback(lws* wsi, lws_callback_reasons reason, void* /*user*/, void* in, std::size_t len) {
        lws_context* ctx = wsi != nullptr ? lws_get_context(wsi) : nullptr;
        LoopbackWsServer* self = ctx != nullptr ? static_cast<LoopbackWsServer*>(lws_context_user(ctx)) : nullptr;
        if (self == nullptr) {
            return 0;
        }
        switch (reason) {
            case LWS_CALLBACK_ESTABLISHED: {
                {
                    const std::lock_guard<std::mutex> lock(self->mutex_);
                    for (const std::string& frame : self->on_connect_) {
                        self->tx_.push_back(frame);
                    }
                }
                if (!self->tx_.empty()) {
                    lws_callback_on_writable(wsi);
                }
                return 0;
            }
            case LWS_CALLBACK_RECEIVE: {
                if (in != nullptr && len > 0) {
                    self->rx_.append(static_cast<const char*>(in), len);
                }
                if (lws_is_final_fragment(wsi) != 0) {
                    std::string msg = std::move(self->rx_);
                    self->rx_.clear();
                    {
                        const std::lock_guard<std::mutex> lock(self->mutex_);
                        self->received_.push_back(msg);
                    }
                    if (self->on_message_) {
                        std::vector<std::string> replies = self->on_message_(msg);
                        if (!replies.empty()) {
                            {
                                const std::lock_guard<std::mutex> lock(self->mutex_);
                                for (std::string& r : replies) {
                                    self->tx_.push_back(std::move(r));
                                }
                            }
                            lws_callback_on_writable(wsi);
                        }
                    }
                }
                return 0;
            }
            case LWS_CALLBACK_SERVER_WRITEABLE: {
                std::string frame;
                bool more = false;
                {
                    const std::lock_guard<std::mutex> lock(self->mutex_);
                    if (!self->tx_.empty()) {
                        frame = std::move(self->tx_.front());
                        self->tx_.pop_front();
                        more = !self->tx_.empty();
                    }
                }
                if (!frame.empty()) {
                    std::vector<unsigned char> wire(LWS_PRE + frame.size());
                    std::memcpy(wire.data() + LWS_PRE, frame.data(), frame.size());
                    (void)lws_write(wsi, wire.data() + LWS_PRE, frame.size(), LWS_WRITE_TEXT);
                }
                if (more) {
                    lws_callback_on_writable(wsi);
                }
                return 0;
            }
            default:
                return 0;
        }
    }

    std::vector<std::string> on_connect_;
    OnMessage on_message_;
    std::array<lws_protocols, 2> protocols_{};
    lws_context* context_ = nullptr;
    int port_ = 0;
    std::atomic<bool> stop_{false};
    std::thread thread_;
    std::string rx_;
    mutable std::mutex mutex_;
    std::deque<std::string> tx_;
    std::vector<std::string> received_;
};

TEST(WebSocketLoopbackTest, TradingUpdatesHandlerReceivesTradeAndAccountEvents) {
    LoopbackWsServer server({}, [](const std::string& incoming) -> std::vector<std::string> {
        if (incoming.find("authenticate") != std::string::npos) {
            return {R"({"stream":"authorization","data":{"status":"authorized","action":"authenticate"}})"};
        }
        if (incoming.find("listen") != std::string::npos) {
            return {
                R"({"stream":"listening","data":{"streams":["trade_updates","account_updates"]}})",
                R"({"stream":"trade_updates","data":{"event":"fill","order":{"id":"ord-42","symbol":"AAPL"}}})",
                R"({"stream":"account_updates","data":{"id":"acct-1","cash":"25000.00"}})",
            };
        }
        return {};
    });

    Environment env;
    env.setCredentials("test-key", "test-secret");
    env.setTradingStreamURL(server.url("/stream"));

    std::string trade_payload;
    std::string account_payload;
    Handler* handler_ptr = nullptr;
    Handler handler([&trade_payload](DataType payload) { trade_payload = std::move(payload); },
                    [&account_payload, &handler_ptr](DataType payload) {
                        account_payload = std::move(payload);
                        if (handler_ptr != nullptr) {
                            handler_ptr->stop();
                        }
                    });
    handler_ptr = &handler;

    const Status status = handler.run(env);
    ASSERT_TRUE(status.ok()) << status.getMessage();
    EXPECT_NE(trade_payload.find("ord-42"), std::string::npos);
    EXPECT_NE(account_payload.find("25000.00"), std::string::npos);

    const std::vector<std::string> seen = server.receivedMessages();
    ASSERT_GE(seen.size(), 2U);
    EXPECT_NE(seen[0].find("test-key"), std::string::npos);
    EXPECT_NE(seen[1].find("trade_updates"), std::string::npos);
}

TEST(WebSocketLoopbackTest, MarketDataV2AuthSubscribeAndDecode) {
    LoopbackWsServer server(
        {R"([{"T":"success","msg":"connected"}])"}, [](const std::string& incoming) -> std::vector<std::string> {
            if (incoming.find(R"("action":"auth")") != std::string::npos) {
                return {R"([{"T":"success","msg":"authenticated"}])"};
            }
            if (incoming.find(R"("action":"subscribe")") != std::string::npos) {
                return {
                    R"([{"T":"subscription","trades":["AAPL"],"quotes":["AAPL"],"bars":["AAPL"]}])",
                    R"([{"T":"t","S":"AAPL","i":9001,"x":"V","p":201.5,"s":0.25,"t":"2026-01-01T14:30:00Z","c":["@"],"z":"C"},{"T":"q","S":"AAPL","bp":201.4,"bs":10,"ap":201.6,"as":20,"t":"2026-01-01T14:30:01Z"},{"T":"b","S":"AAPL","o":200.0,"h":202.0,"l":199.5,"c":201.5,"v":1234.5,"n":42,"vw":201.1,"t":"2026-01-01T14:30:00Z"}])",
                };
            }
            return {};
        });

    Environment env;
    env.setCredentials("data-key", "data-secret");
    env.setDataStreamURL(server.url("/v2/iex"));

    StreamConfig cfg;
    cfg.mode = StreamMode::MarketData;
    cfg.data_subscription.trades = {"AAPL"};
    cfg.data_subscription.quotes = {"AAPL"};
    cfg.data_subscription.bars = {"AAPL"};

    Client client(env, cfg);

    std::mutex mu;
    std::condition_variable cv;
    bool got_trade = false;
    bool got_quote = false;
    bool got_bar = false;
    double trade_price = 0.0;
    double quote_ask = 0.0;
    double bar_volume = 0.0;

    client.onDataMessage([&](const DataMessage& msg) {
        const std::lock_guard<std::mutex> lock(mu);
        if (msg.type == DataMessageType::Trade && msg.trade.has_value()) {
            got_trade = true;
            trade_price = msg.trade->price;
        } else if (msg.type == DataMessageType::Quote && msg.quote.has_value()) {
            got_quote = true;
            quote_ask = msg.quote->ask_price;
        } else if (msg.type == DataMessageType::Bar && msg.bar.has_value()) {
            got_bar = true;
            bar_volume = msg.bar->volume;
        }
        if (got_trade && got_quote && got_bar) {
            cv.notify_all();
        }
    });

    ASSERT_TRUE(client.start().ok());
    {
        std::unique_lock<std::mutex> lock(mu);
        ASSERT_TRUE(cv.wait_for(lock, std::chrono::seconds{5}, [&]() { return got_trade && got_quote && got_bar; }));
    }
    EXPECT_EQ(client.state(), ConnectionState::Authenticated);
    EXPECT_DOUBLE_EQ(trade_price, 201.5);
    EXPECT_DOUBLE_EQ(quote_ask, 201.6);
    EXPECT_DOUBLE_EQ(bar_volume, 1234.5);

    DataStreamSubscription unsub;
    unsub.trades = {"AAPL"};
    EXPECT_TRUE(client.unsubscribe(unsub).ok());
    client.stop();
    EXPECT_FALSE(client.isRunning());
    EXPECT_EQ(client.state(), ConnectionState::Disconnected);
}

TEST(WebSocketLoopbackTest, OversizedIncomingFrameIsRejectedSafely) {
    const std::string oversized_payload =
        std::string(R"({"stream":"trade_updates","data":{"blob":")") + std::string(512, 'X') + R"("}})";
    LoopbackWsServer server({oversized_payload}, nullptr);

    Environment env;
    env.setCredentials("k", "s");
    StreamConfig cfg;
    cfg.mode = StreamMode::TradingUpdates;
    cfg.url = server.url("/stream");
    cfg.max_frame_bytes = 128;
    cfg.auto_authenticate = false;

    Client client(env, cfg);

    std::mutex mu;
    std::condition_variable cv;
    std::string error_text;
    client.onError([&](const Status& err) {
        const std::lock_guard<std::mutex> lock(mu);
        error_text = err.getMessage();
        cv.notify_all();
    });

    ASSERT_TRUE(client.start().ok());
    {
        std::unique_lock<std::mutex> lock(mu);
        ASSERT_TRUE(cv.wait_for(lock, std::chrono::seconds{5}, [&]() { return !error_text.empty(); }));
    }
    EXPECT_NE(error_text.find("max_frame_bytes"), std::string::npos);
    client.wait();
    EXPECT_FALSE(client.isRunning());
}

TEST(WebSocketLoopbackTest, InvalidUrlFailsFast) {
    Environment env;
    env.setCredentials("k", "s");
    StreamConfig cfg;
    cfg.url = "http://invalid-scheme.example/stream";
    Client client(env, cfg);
    const Status status = client.start();
    EXPECT_FALSE(status.ok());
    EXPECT_FALSE(client.isRunning());
}

}  // namespace
}  // namespace alpaca::markets::stream
