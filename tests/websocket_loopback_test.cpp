#include <alpaca/markets/streaming.hpp>

#include <gtest/gtest.h>
#include <libwebsockets.h>
#include <openssl/bio.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#if defined(_WIN32)
#include <process.h>
#else
#include <unistd.h>
#endif

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace alpaca::markets::stream {
namespace {

struct PkeyDeleter {
    void operator()(EVP_PKEY* ptr) const noexcept { EVP_PKEY_free(ptr); }
};
struct X509Deleter {
    void operator()(X509* ptr) const noexcept { X509_free(ptr); }
};
struct X509NameDeleter {
    void operator()(X509_NAME* ptr) const noexcept { X509_NAME_free(ptr); }
};
struct BioDeleter {
    void operator()(BIO* ptr) const noexcept { BIO_free(ptr); }
};
struct X509ExtDeleter {
    void operator()(X509_EXTENSION* ptr) const noexcept { X509_EXTENSION_free(ptr); }
};

class ScopedEnvVar {
public:
    ScopedEnvVar(const char* name, const std::string& value) : name_(name) {
#if defined(_WIN32)
        char* raw = nullptr;
        std::size_t len = 0;
        if (_dupenv_s(&raw, &len, name_) == 0 && raw != nullptr) {
            had_previous_ = true;
            previous_ = raw;
            std::free(raw);
        }
        (void)_putenv_s(name_, value.c_str());
#else
        if (const char* prev = std::getenv(name_); prev != nullptr) {
            had_previous_ = true;
            previous_ = prev;
        }
        (void)setenv(name_, value.c_str(), 1);
#endif
    }

    ~ScopedEnvVar() {
#if defined(_WIN32)
        (void)_putenv_s(name_, had_previous_ ? previous_.c_str() : "");
#else
        if (had_previous_) {
            (void)setenv(name_, previous_.c_str(), 1);
        } else {
            (void)unsetenv(name_);
        }
#endif
    }

    ScopedEnvVar(const ScopedEnvVar&) = delete;
    ScopedEnvVar& operator=(const ScopedEnvVar&) = delete;

private:
    const char* name_;
    bool had_previous_ = false;
    std::string previous_;
};

std::filesystem::path createTlsDirectory() {
#if defined(_WIN32)
    const int pid = _getpid();
#else
    const pid_t pid = getpid();
#endif
    static std::atomic<unsigned> next_id{0};
    const std::filesystem::path base = std::filesystem::temp_directory_path();
    const std::string prefix = "alpaca-ws-tls-" + std::to_string(pid) + "-";
    for (int attempt = 0; attempt < 64; ++attempt) {
        const unsigned id = next_id.fetch_add(1, std::memory_order_relaxed);
        const std::filesystem::path candidate = base / (prefix + std::to_string(id));
        std::error_code error;
        if (std::filesystem::create_directory(candidate, error)) {
            return candidate;
        }
        if (error && error != std::errc::file_exists) {
            throw std::filesystem::filesystem_error("create TLS directory", candidate, error);
        }
    }
    throw std::runtime_error("Could not allocate a unique loopback TLS directory");
}

class LoopbackWsServer {
public:
    using OnMessage = std::function<std::vector<std::string>(const std::string& incoming)>;

    LoopbackWsServer(std::vector<std::string> on_connect_frames, OnMessage on_message, bool use_tls = false,
                     std::string san_value = "IP:127.0.0.1,DNS:localhost")
        : on_connect_(std::move(on_connect_frames)),
          on_message_(std::move(on_message)),
          use_tls_(use_tls),
          san_value_(std::move(san_value)),
          temp_dir_(use_tls ? createTlsDirectory() : std::filesystem::path{}) {
        protocols_[0] = lws_protocols{"test-ws", &LoopbackWsServer::callback, 0, 65536, 0, nullptr, 0};
        protocols_[1] = lws_protocols{nullptr, nullptr, 0, 0, 0, nullptr, 0};

        lws_set_log_level(0, nullptr);
        lws_context_creation_info ctx_info{};
        ctx_info.port = CONTEXT_PORT_NO_LISTEN;
        ctx_info.options = LWS_SERVER_OPTION_EXPLICIT_VHOSTS | (use_tls_ ? LWS_SERVER_OPTION_DO_SSL_GLOBAL_INIT : 0U);
        ctx_info.user = this;
        context_ = lws_create_context(&ctx_info);
        EXPECT_NE(context_, nullptr);

        lws_context_creation_info vhost_info{};
        vhost_info.port = 0;
        vhost_info.iface = "127.0.0.1";
        vhost_info.protocols = protocols_.data();
        vhost_info.user = this;
        if (use_tls_) {
            createCaAndLeafCert();
            vhost_info.options = LWS_SERVER_OPTION_DO_SSL_GLOBAL_INIT;
            vhost_info.ssl_cert_filepath = cert_path_.c_str();
            vhost_info.ssl_private_key_filepath = key_path_.c_str();
        }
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
        if (!temp_dir_.empty()) {
            std::error_code ec;
            std::filesystem::remove_all(temp_dir_, ec);
        }
    }

    [[nodiscard]] std::string url(const std::string& path = "/stream") const {
        return std::string(use_tls_ ? "wss://127.0.0.1:" : "ws://127.0.0.1:") + std::to_string(port_) + path;
    }

    [[nodiscard]] std::string caPath() const { return ca_path_; }

    void setRejectHandshake(bool reject) { reject_handshake_.store(reject); }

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
            case LWS_CALLBACK_FILTER_PROTOCOL_CONNECTION: {
                if (self->reject_handshake_.load()) {
                    lws_return_http_status(wsi, HTTP_STATUS_FORBIDDEN, nullptr);
                    return 1;
                }
                return 0;
            }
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
                if (lws_is_final_fragment(wsi) != 0 && lws_remaining_packet_payload(wsi) == 0) {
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

    static void addExt(X509* issuer, X509* subject, int nid, const char* value) {
        X509V3_CTX v3ctx{};
        X509V3_set_ctx_nodb(&v3ctx);
        X509V3_set_ctx(&v3ctx, issuer, subject, nullptr, nullptr, 0);
        const std::unique_ptr<X509_EXTENSION, X509ExtDeleter> ext(
            X509V3_EXT_conf_nid(nullptr, &v3ctx, nid, const_cast<char*>(value)));
        ASSERT_NE(ext, nullptr);
        ASSERT_EQ(X509_add_ext(subject, ext.get(), -1), 1);
    }

    void createCaAndLeafCert() {
        ca_path_ = (temp_dir_ / "ca.pem").string();
        cert_path_ = (temp_dir_ / "cert.pem").string();
        key_path_ = (temp_dir_ / "key.pem").string();

        const std::unique_ptr<EVP_PKEY, PkeyDeleter> ca_key(EVP_EC_gen("P-256"));
        ASSERT_NE(ca_key, nullptr);
        const std::unique_ptr<X509, X509Deleter> ca_cert(X509_new());
        ASSERT_NE(ca_cert, nullptr);
        ASSERT_EQ(X509_set_version(ca_cert.get(), 2L), 1);
        ASN1_INTEGER_set(X509_get_serialNumber(ca_cert.get()), 1L);
        X509_gmtime_adj(X509_getm_notBefore(ca_cert.get()), -60L);
        X509_gmtime_adj(X509_getm_notAfter(ca_cert.get()), 3600L);
        ASSERT_EQ(X509_set_pubkey(ca_cert.get(), ca_key.get()), 1);
        const std::unique_ptr<X509_NAME, X509NameDeleter> ca_name(X509_NAME_new());
        ASSERT_NE(ca_name, nullptr);
        ASSERT_EQ(X509_NAME_add_entry_by_txt(ca_name.get(), "CN", MBSTRING_ASC,
                                             reinterpret_cast<const unsigned char*>("AlpacaLoopbackTestCA"), -1, -1, 0),
                  1);
        ASSERT_EQ(X509_set_subject_name(ca_cert.get(), ca_name.get()), 1);
        ASSERT_EQ(X509_set_issuer_name(ca_cert.get(), ca_name.get()), 1);
        addExt(ca_cert.get(), ca_cert.get(), NID_basic_constraints, "critical,CA:TRUE");
        addExt(ca_cert.get(), ca_cert.get(), NID_key_usage, "critical,keyCertSign,cRLSign");
        ASSERT_GT(X509_sign(ca_cert.get(), ca_key.get(), EVP_sha256()), 0);

        const std::unique_ptr<EVP_PKEY, PkeyDeleter> leaf_key(EVP_EC_gen("P-256"));
        ASSERT_NE(leaf_key, nullptr);
        const std::unique_ptr<X509, X509Deleter> leaf_cert(X509_new());
        ASSERT_NE(leaf_cert, nullptr);
        ASSERT_EQ(X509_set_version(leaf_cert.get(), 2L), 1);
        ASN1_INTEGER_set(X509_get_serialNumber(leaf_cert.get()), 2L);
        X509_gmtime_adj(X509_getm_notBefore(leaf_cert.get()), -60L);
        X509_gmtime_adj(X509_getm_notAfter(leaf_cert.get()), 3600L);
        ASSERT_EQ(X509_set_pubkey(leaf_cert.get(), leaf_key.get()), 1);
        const std::unique_ptr<X509_NAME, X509NameDeleter> leaf_name(X509_NAME_new());
        ASSERT_NE(leaf_name, nullptr);
        ASSERT_EQ(X509_NAME_add_entry_by_txt(leaf_name.get(), "CN", MBSTRING_ASC,
                                             reinterpret_cast<const unsigned char*>("localhost"), -1, -1, 0),
                  1);
        ASSERT_EQ(X509_set_subject_name(leaf_cert.get(), leaf_name.get()), 1);
        ASSERT_EQ(X509_set_issuer_name(leaf_cert.get(), ca_name.get()), 1);
        addExt(ca_cert.get(), leaf_cert.get(), NID_basic_constraints, "critical,CA:FALSE");
        addExt(ca_cert.get(), leaf_cert.get(), NID_key_usage, "critical,digitalSignature");
        addExt(ca_cert.get(), leaf_cert.get(), NID_ext_key_usage, "serverAuth");
        addExt(ca_cert.get(), leaf_cert.get(), NID_subject_alt_name, san_value_.c_str());
        ASSERT_GT(X509_sign(leaf_cert.get(), ca_key.get(), EVP_sha256()), 0);

        const std::unique_ptr<BIO, BioDeleter> ca_bio(BIO_new_file(ca_path_.c_str(), "wb"));
        ASSERT_NE(ca_bio, nullptr);
        ASSERT_EQ(PEM_write_bio_X509(ca_bio.get(), ca_cert.get()), 1);

        const std::unique_ptr<BIO, BioDeleter> cert_bio(BIO_new_file(cert_path_.c_str(), "wb"));
        ASSERT_NE(cert_bio, nullptr);
        ASSERT_EQ(PEM_write_bio_X509(cert_bio.get(), leaf_cert.get()), 1);

        const std::unique_ptr<BIO, BioDeleter> key_bio(BIO_new_file(key_path_.c_str(), "wb"));
        ASSERT_NE(key_bio, nullptr);
        ASSERT_EQ(PEM_write_bio_PrivateKey(key_bio.get(), leaf_key.get(), nullptr, nullptr, 0, nullptr, nullptr), 1);
    }

    std::vector<std::string> on_connect_;
    OnMessage on_message_;
    bool use_tls_ = false;
    std::string san_value_;
    std::filesystem::path temp_dir_;
    std::string ca_path_;
    std::string cert_path_;
    std::string key_path_;
    std::array<lws_protocols, 2> protocols_{};
    lws_context* context_ = nullptr;
    int port_ = 0;
    std::atomic<bool> stop_{false};
    std::atomic<bool> reject_handshake_{false};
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

    std::mutex mu;
    std::condition_variable cv;
    bool got_trade = false;
    bool got_quote = false;
    bool got_bar = false;
    double trade_price = 0.0;
    double quote_ask = 0.0;
    double bar_volume = 0.0;

    Client client(env, cfg);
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

    std::mutex mu;
    std::condition_variable cv;
    std::string error_text;

    Client client(env, cfg);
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

TEST(WebSocketLoopbackTest, MultiChunkLargeFrameOver64KiBIsReassembledIntact) {
    const std::string blob(80000, 'A');
    const std::string large_frame = std::string(R"({"stream":"trade_updates","data":{"blob":")") + blob + R"("}})";
    LoopbackWsServer server({large_frame}, nullptr);

    Environment env;
    env.setCredentials("k", "s");
    StreamConfig cfg;
    cfg.mode = StreamMode::TradingUpdates;
    cfg.url = server.url("/stream");
    cfg.auto_authenticate = false;

    std::mutex mu;
    std::condition_variable cv;
    std::string received_raw;

    Client client(env, cfg);
    client.onRawMessage([&](std::string_view raw) {
        const std::lock_guard<std::mutex> lock(mu);
        received_raw.assign(raw.data(), raw.size());
        cv.notify_all();
    });

    ASSERT_TRUE(client.start().ok());
    {
        std::unique_lock<std::mutex> lock(mu);
        ASSERT_TRUE(cv.wait_for(lock, std::chrono::seconds{5}, [&]() { return !received_raw.empty(); }));
    }
    EXPECT_EQ(received_raw.size(), large_frame.size());
    EXPECT_NE(received_raw.find(blob), std::string::npos);
    client.stop();
}

TEST(WebSocketLoopbackTest, TradingAuthorizationFailsClosedOnNonAuthorizedStatus) {
    LoopbackWsServer server({}, [](const std::string& incoming) -> std::vector<std::string> {
        if (incoming.find("authenticate") != std::string::npos) {
            return {R"({"stream":"authorization","data":{"status":"failed","action":"authenticate"}})"};
        }
        return {};
    });

    Environment env;
    env.setCredentials("k", "s");
    env.setTradingStreamURL(server.url("/stream"));

    StreamConfig cfg;
    cfg.mode = StreamMode::TradingUpdates;
    cfg.trading_streams = {StreamType::TradeUpdates};
    std::mutex mu;
    std::condition_variable cv;
    std::string error_msg;
    bool saw_authenticated = false;

    std::atomic<int> auth_reply_count{0};
    Client client(env, cfg);
    client.onStateChange([&](ConnectionState st) {
        if (st == ConnectionState::Authenticated) {
            saw_authenticated = true;
        }
    });
    client.onTradingReply([&](const Reply& reply) {
        if (reply.reply_type == ReplyType::Authorization) {
            auth_reply_count.fetch_add(1);
        }
    });
    client.onError([&](const Status& err) {
        const std::lock_guard<std::mutex> lock(mu);
        error_msg = err.getMessage();
        cv.notify_all();
    });

    ASSERT_TRUE(client.start().ok());
    {
        std::unique_lock<std::mutex> lock(mu);
        ASSERT_TRUE(cv.wait_for(lock, std::chrono::seconds{5}, [&]() { return !error_msg.empty(); }));
    }
    client.wait();
    EXPECT_NE(error_msg.find("authentication rejected"), std::string::npos);
    EXPECT_EQ(auth_reply_count.load(), 1);
    EXPECT_FALSE(saw_authenticated);
    EXPECT_FALSE(client.isRunning());
    EXPECT_EQ(client.state(), ConnectionState::Disconnected);
    for (const std::string& msg : server.receivedMessages()) {
        EXPECT_EQ(msg.find("listen"), std::string::npos);
    }
}

TEST(WebSocketLoopbackTest, StopInsideOnStateChangeDoesNotDeadlock) {
    LoopbackWsServer server({}, nullptr);

    Environment env;
    env.setCredentials("k", "s");
    StreamConfig cfg;
    cfg.url = server.url("/stream");
    cfg.auto_authenticate = false;
    bool stopped_from_callback = false;

    Client client(env, cfg);
    client.onStateChange([&](ConnectionState st) {
        if (st == ConnectionState::Connecting && !stopped_from_callback) {
            stopped_from_callback = true;
            client.stop();
        }
    });

    (void)client.start();
    client.wait();
    EXPECT_TRUE(stopped_from_callback);
    EXPECT_FALSE(client.isRunning());
    EXPECT_EQ(client.state(), ConnectionState::Disconnected);
}

TEST(WebSocketLoopbackTest, TlsLoopbackRejectsUntrustedSelfSignedCertificate) {
    LoopbackWsServer server({}, nullptr, true);

    Environment env;
    env.setCredentials("k", "s");
    StreamConfig cfg;
    cfg.url = server.url("/stream");
    cfg.connect_timeout = std::chrono::seconds{5};
    Client client(env, cfg);

    const Status status = client.start();
    EXPECT_FALSE(status.ok());
    EXPECT_EQ(status.getMessage().find("wrong version number"), std::string::npos) << status.getMessage();
    EXPECT_FALSE(client.isRunning());
    EXPECT_EQ(client.state(), ConnectionState::Disconnected);
}

TEST(WebSocketLoopbackTest, TlsLoopbackAcceptsTrustedCaCertificateAndReceivesFrames) {
    LoopbackWsServer server({R"([{"T":"success","msg":"connected"}])"}, nullptr, true, "IP:127.0.0.1,DNS:localhost");
    const ScopedEnvVar trust_ca("SSL_CERT_FILE", server.caPath());

    Environment env;
    env.setCredentials("k", "s");
    StreamConfig cfg;
    cfg.mode = StreamMode::MarketData;
    cfg.url = server.url("/v2/iex");
    cfg.auto_authenticate = false;
    cfg.connect_timeout = std::chrono::seconds{5};

    std::mutex mu;
    std::condition_variable cv;
    bool got_connected = false;

    Client client(env, cfg);
    client.onDataMessage([&](const DataMessage& msg) {
        if (msg.type == DataMessageType::Success && msg.message == "connected") {
            const std::lock_guard<std::mutex> lock(mu);
            got_connected = true;
            cv.notify_all();
        }
    });

    const Status status = client.start();
    ASSERT_TRUE(status.ok()) << status.getMessage();
    {
        std::unique_lock<std::mutex> lock(mu);
        ASSERT_TRUE(cv.wait_for(lock, std::chrono::seconds{5}, [&]() { return got_connected; }));
    }
    client.stop();
    EXPECT_EQ(client.state(), ConnectionState::Disconnected);
}

TEST(WebSocketLoopbackTest, TlsLoopbackRejectsHostnameMismatchUnderTrustedCa) {
    LoopbackWsServer server({}, nullptr, true, "DNS:wrong.example.com");
    const ScopedEnvVar trust_ca("SSL_CERT_FILE", server.caPath());

    Environment env;
    env.setCredentials("k", "s");
    StreamConfig cfg;
    cfg.url = server.url("/stream");
    cfg.connect_timeout = std::chrono::seconds{5};
    Client client(env, cfg);

    const Status status = client.start();
    EXPECT_FALSE(status.ok());
    EXPECT_EQ(status.getMessage().find("wrong version number"), std::string::npos) << status.getMessage();
    EXPECT_FALSE(client.isRunning());
    EXPECT_EQ(client.state(), ConnectionState::Disconnected);
}

TEST(WebSocketLoopbackTest, StateChangeCallbacksAreStrictlyOrderedAndSingleThreaded) {
    LoopbackWsServer server({R"([{"T":"success","msg":"connected"}])"},
                            [](const std::string& incoming) -> std::vector<std::string> {
                                if (incoming.find(R"("action":"auth")") != std::string::npos) {
                                    return {R"([{"T":"success","msg":"authenticated"}])"};
                                }
                                return {};
                            });

    Environment env;
    env.setCredentials("data-key", "data-secret");
    StreamConfig cfg;
    cfg.mode = StreamMode::MarketData;
    cfg.url = server.url("/v2/iex");
    std::vector<ConnectionState> observed_states;
    std::thread::id callback_thread;
    const std::thread::id caller = std::this_thread::get_id();
    std::mutex auth_mu;
    std::condition_variable auth_cv;
    bool authenticated = false;

    Client client(env, cfg);
    client.onStateChange([&](ConnectionState st) {
        const std::lock_guard<std::mutex> lock(auth_mu);
        if (observed_states.empty()) {
            callback_thread = std::this_thread::get_id();
            EXPECT_NE(callback_thread, caller);
        }
        EXPECT_EQ(std::this_thread::get_id(), callback_thread);
        observed_states.push_back(st);
        if (st == ConnectionState::Authenticated) {
            authenticated = true;
            auth_cv.notify_all();
        }
    });

    ASSERT_TRUE(client.start().ok());
    {
        std::unique_lock<std::mutex> lock(auth_mu);
        ASSERT_TRUE(auth_cv.wait_for(lock, std::chrono::seconds{5}, [&]() { return authenticated; }));
    }
    client.stop();

    const std::vector<ConnectionState> expected{
        ConnectionState::Connecting,    ConnectionState::Connected,    ConnectionState::Authenticated,
        ConnectionState::Disconnecting, ConnectionState::Disconnected,
    };
    EXPECT_EQ(observed_states, expected);
}

TEST(WebSocketLoopbackTest, StopInsideDataMessageStopsRemainingBatchDispatch) {
    const std::string batch_frame = R"([{"T":"t","S":"AAPL","i":1,"p":100.0,"s":1,"t":"2026-01-01T14:30:00Z"},)"
                                    R"({"T":"t","S":"MSFT","i":2,"p":200.0,"s":1,"t":"2026-01-01T14:30:01Z"},)"
                                    R"({"T":"t","S":"NVDA","i":3,"p":300.0,"s":1,"t":"2026-01-01T14:30:02Z"}])";
    LoopbackWsServer server({batch_frame}, nullptr);

    Environment env;
    env.setCredentials("k", "s");
    StreamConfig cfg;
    cfg.mode = StreamMode::MarketData;
    cfg.url = server.url("/v2/iex");
    cfg.auto_authenticate = false;
    int delivered = 0;

    Client client(env, cfg);
    client.onDataMessage([&](const DataMessage&) {
        ++delivered;
        client.stop();
    });

    ASSERT_TRUE(client.start().ok());
    client.wait();
    EXPECT_EQ(delivered, 1);
}

TEST(WebSocketLoopbackTest, DestroyingClientInsideCallbackDoesNotTerminate) {
    LoopbackWsServer server({}, [](const std::string&) -> std::vector<std::string> {
        return {R"({"stream":"trade_updates","data":{"event":"fill"}})"};
    });

    Environment env;
    env.setCredentials("k", "s");
    StreamConfig cfg;
    cfg.mode = StreamMode::TradingUpdates;
    cfg.url = server.url("/stream");
    cfg.auto_authenticate = false;

    struct SharedState {
        std::mutex mu;
        std::condition_variable cv;
        bool ready_to_destroy = false;
        std::promise<void> destroyed;
        std::unique_ptr<Client> client;
        std::unique_ptr<Client> backup;
    };
    const std::shared_ptr<SharedState> state = std::make_shared<SharedState>();
    state->backup = std::make_unique<Client>(env, cfg);
    ASSERT_TRUE(state->backup->start().ok());
    std::unique_ptr<Client> client = std::make_unique<Client>(env, cfg);
    std::shared_ptr<int> pending = std::make_shared<int>(0);
    client->onTradingReply([pending](const Reply&) { ADD_FAILURE() << "Reply after destruction"; });
    client->onStateChange([pending](ConnectionState st) { EXPECT_NE(st, ConnectionState::Disconnected); });
    client->onRawMessage([state, handlers = std::weak_ptr<int>(pending)](std::string_view) {
        std::unique_ptr<Client> to_destroy;
        {
            std::unique_lock<std::mutex> lock(state->mu);
            state->cv.wait(lock, [&]() { return state->ready_to_destroy; });
            to_destroy = std::move(state->client);
        }
        // Retiring another worker from this thread's destructor must not join this thread.
        struct DestroyAndSignal {
            std::shared_ptr<SharedState> shared;
            std::unique_ptr<Client> backup;
            ~DestroyAndSignal() noexcept {
                backup.reset();
                if (shared) {
                    shared->destroyed.set_value();
                }
            }
        };
        thread_local DestroyAndSignal cleanup{state, std::move(state->backup)};
        to_destroy.reset();
        EXPECT_TRUE(handlers.expired());
        (void)cleanup;
    });
    pending.reset();

    ASSERT_TRUE(client->start().ok());
    const bool sent = client->sendText("trigger").ok();
    {
        const std::lock_guard<std::mutex> lock(state->mu);
        if (sent) {
            state->client = std::move(client);
        }
        state->ready_to_destroy = true;
    }
    state->cv.notify_all();
    ASSERT_TRUE(sent);

    EXPECT_EQ(state->destroyed.get_future().wait_for(std::chrono::seconds{5}), std::future_status::ready);
    {
        const std::lock_guard<std::mutex> lock(state->mu);
        // Reclaim the client on timeout so its callbacks cannot keep state alive.
        client = std::move(state->client);
    }
    EXPECT_EQ(client, nullptr);
}

TEST(WebSocketLoopbackTest, DisconnectingCallbacksCanStopEachOther) {
    LoopbackWsServer server({}, nullptr);
    Environment env;
    StreamConfig cfg;
    cfg.url = server.url();
    cfg.auto_authenticate = false;
    std::atomic<int> stops{0};
    Client first(env, cfg);
    Client second(env, cfg);
    ASSERT_TRUE(first.start().ok());
    ASSERT_TRUE(second.start().ok());
    first.onStateChange([&](ConnectionState state) {
        if (state == ConnectionState::Disconnecting) {
            second.stop();
            second.wait();
            ++stops;
        }
    });
    second.onStateChange([&](ConnectionState state) {
        if (state == ConnectionState::Disconnecting) {
            first.stop();
            first.wait();
            ++stops;
        }
    });

    first.stop();
    second.wait();
    EXPECT_EQ(stops.load(), 2);
    EXPECT_FALSE(first.isRunning());
    EXPECT_FALSE(second.isRunning());
}

TEST(WebSocketLoopbackTest, ReleasingOldCallbackCannotStopMoveReplacement) {
    LoopbackWsServer server({}, nullptr);
    Environment env;
    StreamConfig cfg;
    cfg.url = server.url();
    cfg.auto_authenticate = false;
    Client destination(env, cfg);
    Client source(env, cfg);
    ASSERT_TRUE(source.start().ok());
    struct StopOnRelease {
        Client& client;
        ~StopOnRelease() { client.stop(); }
    };
    destination.onError([guard = std::make_shared<StopOnRelease>(destination)](const Status&) {});
    destination.onStateChange([&](ConnectionState state) {
        if (state == ConnectionState::Disconnecting) {
            destination = std::move(source);
        }
    });
    ASSERT_TRUE(destination.start().ok());
    destination.stop();
    EXPECT_TRUE(destination.sendText("still active").ok());
    EXPECT_FALSE(source.isRunning());
}

TEST(WebSocketLoopbackTest, WorkerThreadLocalDestructorStopDuringExternalStopDoesNotDeadlock) {
    LoopbackWsServer server({}, nullptr);
    Environment env;
    StreamConfig cfg;
    cfg.url = server.url();
    cfg.auto_authenticate = false;

    std::promise<void> tls_destroyed;
    std::future<void> tls_destroyed_future = tls_destroyed.get_future();
    std::atomic<bool> installed{false};
    struct StopOnThreadExit {
        Client* client{nullptr};
        std::promise<void>* signal{nullptr};
        ~StopOnThreadExit() {
            if (client != nullptr) {
                client->stop();
            }
            if (signal != nullptr) {
                signal->set_value();
            }
        }
    };

    Client client(env, cfg);
    client.onStateChange([&](ConnectionState state) {
        if (state == ConnectionState::Connected && !installed.exchange(true)) {
            thread_local StopOnThreadExit guard;
            guard.client = &client;
            guard.signal = &tls_destroyed;
        }
    });

    ASSERT_TRUE(client.start().ok());
    std::future<void> stop_done = std::async(std::launch::async, [&] { client.stop(); });
    ASSERT_EQ(stop_done.wait_for(std::chrono::seconds{5}), std::future_status::ready);
    EXPECT_EQ(tls_destroyed_future.wait_for(std::chrono::seconds{5}), std::future_status::ready);
    EXPECT_FALSE(client.isRunning());
    EXPECT_EQ(client.state(), ConnectionState::Disconnected);
}

TEST(WebSocketLoopbackTest, ExternalStartWaitsForWorkerThreadLocalDestructorDuringCallbackDestroy) {
    LoopbackWsServer server({}, nullptr);
    Environment env;
    StreamConfig cfg;
    cfg.url = server.url("/stream");
    cfg.auto_authenticate = false;
    cfg.connect_timeout = std::chrono::seconds{5};

    struct TlsState {
        std::atomic<bool> start_returned{false};
        std::atomic<bool> dtor_done{false};
        std::promise<void> dtor_entered;
        std::promise<void> release_dtor;
        std::shared_future<void> release_future{release_dtor.get_future().share()};
    };
    struct TlsGuard {
        std::shared_ptr<TlsState> state;
        ~TlsGuard() {
            if (state) {
                state->dtor_entered.set_value();
                (void)state->release_future.wait_for(std::chrono::seconds{5});
                state->dtor_done.store(true, std::memory_order_release);
            }
        }
        static void install(std::shared_ptr<TlsState> s) {
            thread_local TlsGuard guard;
            guard.state = std::move(s);
        }
    };

    const std::shared_ptr<TlsState> state = std::make_shared<TlsState>();
    std::future<void> entered_future = state->dtor_entered.get_future();
    std::atomic<bool> installed{false};
    std::unique_ptr<Client> client = std::make_unique<Client>(env, cfg);
    client->onStateChange([&](ConnectionState st) {
        if (st == ConnectionState::Connecting && !installed.exchange(true)) {
            TlsGuard::install(state);
            client.reset();
        }
    });

    std::atomic<bool> returned_before_release{false};
    std::future<void> releaser = std::async(std::launch::async, [&] {
        if (entered_future.wait_for(std::chrono::seconds{5}) == std::future_status::ready) {
            std::this_thread::sleep_for(std::chrono::milliseconds{150});
            returned_before_release.store(state->start_returned.load(std::memory_order_acquire),
                                          std::memory_order_release);
            state->release_dtor.set_value();
        }
    });

    const Status status = client->start();
    state->start_returned.store(true, std::memory_order_release);
    releaser.wait();
    EXPECT_FALSE(status.ok());
    EXPECT_FALSE(returned_before_release.load(std::memory_order_acquire));
    EXPECT_TRUE(state->dtor_done.load(std::memory_order_acquire));
    EXPECT_EQ(client, nullptr);
}

TEST(WebSocketLoopbackTest, StartupConnectionErrorDeliversOnErrorBeforeStartReturns) {
    LoopbackWsServer server({}, nullptr);
    server.setRejectHandshake(true);
    Environment env;
    StreamConfig cfg;
    cfg.url = server.url("/stream");
    cfg.auto_authenticate = false;
    cfg.connect_timeout = std::chrono::seconds{2};

    for (int attempt = 0; attempt < 5; ++attempt) {
        std::atomic<int> errors{0};
        Client client(env, cfg);
        client.onError([&](const Status&) { errors.fetch_add(1, std::memory_order_acq_rel); });
        const Status status = client.start();
        EXPECT_FALSE(status.ok());
        EXPECT_EQ(errors.load(std::memory_order_acquire), 1) << "attempt " << attempt;
    }

    // Throwing onError must not overwrite the original handshake transport failure.
    std::atomic<int> throwing_errors{0};
    Client throwing_client(env, cfg);
    throwing_client.onError([&](const Status&) {
        throwing_errors.fetch_add(1, std::memory_order_acq_rel);
        throw std::runtime_error("error callback boom");
    });
    const Status status = throwing_client.start();
    EXPECT_FALSE(status.ok());
    EXPECT_NE(status.getMessage().find("WebSocket connection failed"), std::string::npos) << status.getMessage();
    EXPECT_EQ(status.getMessage().find("error callback boom"), std::string::npos) << status.getMessage();
    EXPECT_EQ(throwing_errors.load(std::memory_order_acquire), 1);
    EXPECT_FALSE(throwing_client.isRunning());
    EXPECT_EQ(throwing_client.state(), ConnectionState::Disconnected);
}

TEST(WebSocketLoopbackTest, StartInsideDisconnectedCallbackIsRejectedDuringStop) {
    LoopbackWsServer server({}, nullptr);
    Environment env;
    StreamConfig cfg;
    cfg.url = server.url();
    cfg.auto_authenticate = false;
    bool rejected = false;
    Client client(env, cfg);
    client.onStateChange([&](ConnectionState st) {
        if (st == ConnectionState::Disconnected) {
            rejected = !client.start().ok();
        }
    });

    ASSERT_TRUE(client.start().ok());
    client.stop();
    EXPECT_TRUE(rejected);
    EXPECT_FALSE(client.isRunning());
}

TEST(WebSocketLoopbackTest, DestroyingClientInsideDisconnectedCallbackDuringStop) {
    LoopbackWsServer server({}, nullptr);
    Environment env;
    StreamConfig cfg;
    cfg.url = server.url();
    cfg.auto_authenticate = false;
    std::unique_ptr<Client> client = std::make_unique<Client>(env, cfg);
    client->onStateChange([&](ConnectionState st) {
        if (st == ConnectionState::Disconnected) {
            client.reset();
        }
    });

    ASSERT_TRUE(client->start().ok());
    client->stop();
    EXPECT_EQ(client, nullptr);
}

TEST(WebSocketLoopbackTest, ThrowingStateAndErrorCallbacksFailCleanlyWithoutTerminating) {
    LoopbackWsServer server({}, nullptr);
    Environment env;
    StreamConfig cfg;
    cfg.url = server.url("/stream");
    cfg.auto_authenticate = false;
    cfg.connect_timeout = std::chrono::seconds{5};

    Client client(env, cfg);

    // Subcase 1: Connecting callback throws; error callback records it.
    std::atomic<int> errors{0};
    client.onError([&](const Status&) { errors.fetch_add(1, std::memory_order_acq_rel); });
    client.onStateChange([](ConnectionState st) {
        if (st == ConnectionState::Connecting) {
            throw std::runtime_error("connecting callback boom");
        }
    });
    const Status connecting_status = client.start();
    EXPECT_FALSE(connecting_status.ok());
    EXPECT_NE(connecting_status.getMessage().find("connecting callback boom"), std::string::npos)
        << connecting_status.getMessage();
    EXPECT_EQ(errors.load(std::memory_order_acquire), 1);
    EXPECT_FALSE(client.isRunning());
    EXPECT_EQ(client.state(), ConnectionState::Disconnected);

    // Subcase 2: Connected callback throws AND error callback throws; no terminate or recursion.
    std::atomic<int> sub2_errors{0};
    client.onError([&](const Status&) {
        sub2_errors.fetch_add(1, std::memory_order_acq_rel);
        throw std::runtime_error("error callback boom");
    });
    client.onStateChange([](ConnectionState st) {
        if (st == ConnectionState::Connected) {
            throw std::runtime_error("connected callback boom");
        }
    });
    const Status connected_status = client.start();
    EXPECT_FALSE(connected_status.ok());
    EXPECT_NE(connected_status.getMessage().find("connected callback boom"), std::string::npos)
        << connected_status.getMessage();
    EXPECT_EQ(sub2_errors.load(std::memory_order_acquire), 1);
    EXPECT_FALSE(client.isRunning());
    EXPECT_EQ(client.state(), ConnectionState::Disconnected);

    // Subcase 3: Client remains reusable with non-throwing callbacks.
    client.onError(nullptr);
    client.onStateChange(nullptr);
    ASSERT_TRUE(client.start().ok());
    client.stop();
    EXPECT_FALSE(client.isRunning());
    EXPECT_EQ(client.state(), ConnectionState::Disconnected);
}

}  // namespace
}  // namespace alpaca::markets::stream
