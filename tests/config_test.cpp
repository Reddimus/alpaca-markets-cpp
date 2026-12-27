#include <alpaca/markets/client.hpp>
#include <alpaca/markets/rest/config.hpp>

#include <gtest/gtest.h>

#include <cstdlib>
#include <limits>
#include <utility>

using namespace alpaca::markets;

TEST(RetryConfigTest, DefaultConfig) {
    RetryConfig config;

    EXPECT_EQ(config.max_retries, 3);
    EXPECT_EQ(config.initial_delay.count(), 100);
    EXPECT_EQ(config.max_delay.count(), 5000);
    EXPECT_DOUBLE_EQ(config.backoff_multiplier, 2.0);
}

TEST(RetryConfigTest, ShouldRetry) {
    RetryConfig config;

    // Should retry on rate limit and server errors
    EXPECT_TRUE(config.shouldRetry(429));
    EXPECT_TRUE(config.shouldRetry(500));
    EXPECT_TRUE(config.shouldRetry(502));
    EXPECT_TRUE(config.shouldRetry(503));
    EXPECT_TRUE(config.shouldRetry(504));

    // Should not retry on client errors
    EXPECT_FALSE(config.shouldRetry(400));
    EXPECT_FALSE(config.shouldRetry(401));
    EXPECT_FALSE(config.shouldRetry(403));
    EXPECT_FALSE(config.shouldRetry(404));
    EXPECT_FALSE(config.shouldRetry(422));

    // Should not retry on success
    EXPECT_FALSE(config.shouldRetry(200));
    EXPECT_FALSE(config.shouldRetry(201));
}

TEST(RetryConfigTest, GetDelay) {
    RetryConfig config;
    config.initial_delay = std::chrono::milliseconds{100};
    config.backoff_multiplier = 2.0;
    config.max_delay = std::chrono::milliseconds{5000};

    EXPECT_EQ(config.getDelay(0).count(), 100);
    EXPECT_EQ(config.getDelay(1).count(), 200);
    EXPECT_EQ(config.getDelay(2).count(), 400);
    EXPECT_EQ(config.getDelay(3).count(), 800);
}

TEST(RetryConfigTest, GetDelayMaxCapped) {
    RetryConfig config;
    config.initial_delay = std::chrono::milliseconds{1000};
    config.backoff_multiplier = 10.0;
    config.max_delay = std::chrono::milliseconds{5000};

    // 1000 * 10 * 10 = 100000, but capped at 5000
    EXPECT_EQ(config.getDelay(2).count(), 5000);
}

TEST(RetryConfigTest, NoRetries) {
    RetryConfig config = RetryConfig::noRetries();

    EXPECT_EQ(config.max_retries, 0);
}

TEST(TimeoutConfigTest, DefaultConfig) {
    TimeoutConfig config;

    EXPECT_EQ(config.connection_timeout.count(), 10);
    EXPECT_EQ(config.read_timeout.count(), 30);
    EXPECT_EQ(config.write_timeout.count(), 30);
}

TEST(TimeoutConfigTest, LongTimeouts) {
    TimeoutConfig config = TimeoutConfig::longTimeouts();

    EXPECT_EQ(config.connection_timeout.count(), 30);
    EXPECT_EQ(config.read_timeout.count(), 60);
    EXPECT_EQ(config.write_timeout.count(), 60);
}

TEST(EnvironmentConfigTest, RetryConfig) {
    Environment env;

    // Default retry config
    EXPECT_EQ(env.getRetryConfig().max_retries, 3);

    // Set custom retry config
    RetryConfig custom;
    custom.max_retries = 5;
    env.setRetryConfig(custom);

    EXPECT_EQ(env.getRetryConfig().max_retries, 5);
}

TEST(EnvironmentConfigTest, TimeoutConfig) {
    Environment env;

    // Default timeout config
    EXPECT_EQ(env.getTimeoutConfig().connection_timeout.count(), 10);

    // Set custom timeout config
    TimeoutConfig custom = TimeoutConfig::longTimeouts();
    env.setTimeoutConfig(custom);

    EXPECT_EQ(env.getTimeoutConfig().connection_timeout.count(), 30);
}

TEST(RetryConfigTest, InvalidAndExtremeValuesAreBounded) {
    RetryConfig config;
    config.backoff_multiplier = std::numeric_limits<double>::infinity();
    EXPECT_EQ(config.getDelay(1000000).count(), 100);
    config.backoff_multiplier = 2;
    config.initial_delay = std::chrono::milliseconds::max();
    config.max_delay = std::chrono::milliseconds::max();
    EXPECT_EQ(config.getDelay(0).count(), 86400000);
    EXPECT_EQ(config.getDelay(std::numeric_limits<int>::max()).count(), 86400000);
    config.max_delay = std::chrono::milliseconds{-1};
    EXPECT_EQ(config.getDelay(1).count(), 0);
    EXPECT_FALSE(config.shouldRetry(600));
}

TEST(RetryConfigTest, RetryAfterParsingAndJitter) {
    EXPECT_EQ(RetryConfig::parseRetryAfter("0")->count(), 0);
    EXPECT_EQ(RetryConfig::parseRetryAfter("  12\t")->count(), 12000);
    EXPECT_EQ(RetryConfig::parseRetryAfter("99999999999999999999999")->count(), 86400000);
    EXPECT_FALSE(RetryConfig::parseRetryAfter("").has_value());
    EXPECT_FALSE(RetryConfig::parseRetryAfter("-1").has_value());
    EXPECT_FALSE(RetryConfig::parseRetryAfter("12s").has_value());
    EXPECT_FALSE(RetryConfig::parseRetryAfter("Wed, 21 Oct 2015 07:28:00 GMT").has_value());

    RetryConfig config;
    config.initial_delay = std::chrono::milliseconds{100};
    config.max_delay = std::chrono::milliseconds{500};
    config.jitter_ratio = 0.2;

    EXPECT_EQ(config.getDelayWithRetryAfter(0, "0", 12345ULL).count(), 0);
    EXPECT_EQ(config.getDelayWithRetryAfter(0, "2", 12345ULL).count(), 500);

    config.max_delay = std::chrono::milliseconds{1500};
    EXPECT_EQ(config.getDelayWithRetryAfter(0, "1", 12345ULL).count(), 1000);

    for (std::uint64_t seed = 1ULL; seed <= 16ULL; ++seed) {
        const std::chrono::milliseconds jittered = config.getDelayWithRetryAfter(1, "", seed);
        EXPECT_GE(jittered.count(), 160);
        EXPECT_LE(jittered.count(), 240);
    }

    config.jitter_ratio = 0.0;
    EXPECT_EQ(config.getDelayWithRetryAfter(1, "", 999ULL).count(), 200);
}

TEST(EnvironmentConfigTest, CredentialsResetAndDestructionAreMemorySafe) {
    Environment env;
    env.setCredentials("key-1", "secret-1-material");
    EXPECT_EQ(env.getAPIKeyID(), "key-1");
    EXPECT_EQ(env.getAPISecretKey(), "secret-1-material");
    env.setCredentials("key-2", "secret-2-material");
    EXPECT_EQ(env.getAPIKeyID(), "key-2");
    EXPECT_EQ(env.getAPISecretKey(), "secret-2-material");

    Environment copy_target;
    copy_target.setCredentials("old-key", "old-secret-material");
    copy_target = env;
    EXPECT_EQ(copy_target.getAPIKeyID(), "key-2");
    EXPECT_EQ(copy_target.getAPISecretKey(), "secret-2-material");

    Environment move_target;
    move_target.setCredentials("stale-key", "stale-secret-material");
    move_target = std::move(copy_target);
    EXPECT_EQ(move_target.getAPIKeyID(), "key-2");
    EXPECT_EQ(move_target.getAPISecretKey(), "secret-2-material");
}

TEST(EnvironmentConfigTest, SetTradingBaseURLUpdatesDerivedStreamUrlUnlessExplicit) {
    Environment env;
    env.setCredentials("k", "s");
    EXPECT_EQ(env.getTradingStreamURL(), "wss://paper-api.alpaca.markets/stream");

    env.setTradingBaseURL(kTradingBaseURLLive);
    EXPECT_EQ(env.getTradingBaseURL(), "https://api.alpaca.markets");
    EXPECT_EQ(env.getTradingStreamURL(), "wss://api.alpaca.markets/stream");

    env.setTradingStreamURL("wss://custom-stream.example/ws");
    env.setTradingBaseURL(kTradingBaseURLPaper);
    EXPECT_EQ(env.getTradingStreamURL(), "wss://custom-stream.example/ws");
}

TEST(EnvironmentConfigTest, EmptyEnvironmentVariablesAreTreatedAsUnset) {
    struct ScopedVar {
        const char* name;
        bool had_value{false};
        std::string previous;
        explicit ScopedVar(const char* n, const char* v) : name(n) {
#if defined(_WIN32)
            char* raw = nullptr;
            std::size_t len = 0;
            if (_dupenv_s(&raw, &len, name) == 0 && raw != nullptr) {
                had_value = true;
                previous = raw;
                std::free(raw);
            }
            (void)_putenv_s(name, v);
#else
            if (const char* existing = std::getenv(name); existing != nullptr) {
                had_value = true;
                previous = existing;
            }
            (void)setenv(name, v, 1);
#endif
        }
        ~ScopedVar() {
#if defined(_WIN32)
            (void)_putenv_s(name, had_value ? previous.c_str() : "");
#else
            if (had_value) {
                (void)setenv(name, previous.c_str(), 1);
            } else {
                (void)unsetenv(name);
            }
#endif
        }
    };

    const ScopedVar empty_primary_key("ALPACA_MARKETS_KEY_ID", "");
    const ScopedVar empty_primary_sec("ALPACA_MARKETS_SECRET_KEY", "");
    const ScopedVar empty_primary_url("ALPACA_MARKETS_TRADING_URL", "");
    const ScopedVar fallback_key("EMPTY_TEST_KEY", "fb-key");
    const ScopedVar fallback_sec("EMPTY_TEST_SEC", "fb-sec");
    const ScopedVar empty_custom_url("EMPTY_TEST_URL", "");

    Environment env("EMPTY_TEST_KEY", "EMPTY_TEST_SEC", "EMPTY_TEST_URL");
    ASSERT_TRUE(env.parse().ok());
    EXPECT_EQ(env.getAPIKeyID(), "fb-key");
    EXPECT_EQ(env.getAPISecretKey(), "fb-sec");
    EXPECT_EQ(env.getTradingBaseURL(), kTradingBaseURLPaper);
}

TEST(EnvironmentConfigTest, RejectsControlCharsInCredentialsBeforeNetworkIO) {
    for (const std::string& bad_key :
         {std::string("k\r\nX-Injected: 1"), std::string("k\n"), std::string("k\0x", 3), std::string("k\x7f")}) {
        Environment env;
        env.setCredentials(bad_key, "valid-secret");
        env.setTradingBaseURL("http://127.0.0.1:1");
        const Client client(env);
        const Expected<Account> res = client.v2().getAccount();
        ASSERT_FALSE(res.has_value());
        EXPECT_NE(res.error().getMessage().find("control characters"), std::string::npos);
    }
    for (const std::string& bad_secret :
         {std::string("s\r\nX-Injected: 1"), std::string("s\r"), std::string("s\0x", 3), std::string("s\x01")}) {
        Environment env;
        env.setCredentials("valid-key", bad_secret);
        env.setTradingBaseURL("http://127.0.0.1:1");
        const Client client(env);
        const Expected<Account> res = client.v2().getAccount();
        ASSERT_FALSE(res.has_value());
        EXPECT_NE(res.error().getMessage().find("control characters"), std::string::npos);
        const Expected<std::vector<Order>> cancel_res = client.v2().cancelOrders();
        ASSERT_FALSE(cancel_res.has_value());
        EXPECT_NE(cancel_res.error().getMessage().find("control characters"), std::string::npos);
    }
}
