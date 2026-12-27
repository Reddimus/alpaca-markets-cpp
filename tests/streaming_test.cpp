#include <alpaca/markets/streaming.hpp>

#include <gtest/gtest.h>

using namespace alpaca::markets::stream;

TEST(MessageGeneratorTest, Authentication) {
    MessageGenerator gen;
    std::string msg = gen.authentication("test-key-id", "test-secret-key");

    // Verify it's valid JSON containing expected fields
    EXPECT_NE(msg.find("authenticate"), std::string::npos);
    EXPECT_NE(msg.find("test-key-id"), std::string::npos);
    EXPECT_NE(msg.find("test-secret-key"), std::string::npos);
}

TEST(MessageGeneratorTest, Listen) {
    MessageGenerator gen;
    std::set<StreamType> streams = {StreamType::TradeUpdates, StreamType::AccountUpdates};
    std::string msg = gen.listen(streams);

    // Verify it's valid JSON containing expected fields
    EXPECT_NE(msg.find("listen"), std::string::npos);
    EXPECT_NE(msg.find("trade_updates"), std::string::npos);
    EXPECT_NE(msg.find("account_updates"), std::string::npos);
}

TEST(ParseReplyTest, Authorization) {
    const std::string json = R"({"stream": "authorization", "data": {}})";
    auto [status, reply] = parseReply(json);

    ASSERT_TRUE(status.ok()) << status.getMessage();
    EXPECT_EQ(reply.reply_type, ReplyType::Authorization);
}

TEST(ParseReplyTest, Listening) {
    const std::string json = R"({"stream": "listening", "data": {}})";
    auto [status, reply] = parseReply(json);

    EXPECT_TRUE(status.ok());
    EXPECT_EQ(reply.reply_type, ReplyType::Listening);
}

TEST(ParseReplyTest, TradeUpdates) {
    const std::string json = R"({"stream": "trade_updates", "data": {"event": "fill", "order": {"id": "ord-9"}}})";
    auto [status, reply] = parseReply(json);

    ASSERT_TRUE(status.ok()) << status.getMessage();
    EXPECT_EQ(reply.reply_type, ReplyType::Update);
    EXPECT_EQ(reply.stream_type, StreamType::TradeUpdates);
    EXPECT_NE(reply.data.find("\"fill\""), std::string::npos);
    EXPECT_NE(reply.data.find("ord-9"), std::string::npos);
}

TEST(ParseReplyTest, AccountUpdates) {
    const std::string json = R"({"stream": "account_updates", "data": {"id": "123"}})";
    auto [status, reply] = parseReply(json);

    EXPECT_TRUE(status.ok());
    EXPECT_EQ(reply.reply_type, ReplyType::Update);
    EXPECT_EQ(reply.stream_type, StreamType::AccountUpdates);
}

TEST(ParseReplyTest, InvalidJSON) {
    auto [status, reply] = parseReply("invalid json");
    EXPECT_FALSE(status.ok());
}

TEST(ParseReplyTest, UnknownStream) {
    const std::string json = R"({"stream": "unknown_stream", "data": {}})";
    auto [status, reply] = parseReply(json);
    EXPECT_FALSE(status.ok());
}

TEST(StreamUrlTest, ValidAndInvalidUrls) {
    alpaca::markets::Expected<ParsedWebSocketUrl> wss = parseWebSocketUrl("wss://stream.data.alpaca.markets/v2/iex");
    ASSERT_TRUE(wss.has_value());
    EXPECT_TRUE(wss->use_tls);
    EXPECT_EQ(wss->host, "stream.data.alpaca.markets");
    EXPECT_EQ(wss->port, 443U);
    EXPECT_EQ(wss->path, "/v2/iex");

    alpaca::markets::Expected<ParsedWebSocketUrl> ws = parseWebSocketUrl("ws://127.0.0.1:8080/stream");
    ASSERT_TRUE(ws.has_value());
    EXPECT_FALSE(ws->use_tls);
    EXPECT_EQ(ws->host, "127.0.0.1");
    EXPECT_EQ(ws->port, 8080U);
    EXPECT_EQ(ws->path, "/stream");

    EXPECT_FALSE(parseWebSocketUrl("https://api.alpaca.markets").has_value());
    EXPECT_FALSE(parseWebSocketUrl("wss://api.alpaca.markets:70000/stream").has_value());
    EXPECT_FALSE(parseWebSocketUrl("wss://api.alpaca.markets:/stream").has_value());
    EXPECT_FALSE(parseWebSocketUrl("wss://[::1]:/stream").has_value());
    EXPECT_FALSE(parseWebSocketUrl("wss://api.alpaca.markets/stream\r\n").has_value());
}

TEST(DataStreamMessagesTest, AuthSubscribeAndDecodeFrames) {
    const MessageGenerator gen;
    EXPECT_NE(gen.dataAuthentication("k", "s").find(R"("action":"auth")"), std::string::npos);

    DataStreamSubscription sub;
    sub.trades = {"AAPL"};
    sub.quotes = {"MSFT"};
    sub.bars = {"NVDA"};
    EXPECT_NE(gen.dataSubscribe(sub).find(R"("action":"subscribe")"), std::string::npos);
    EXPECT_NE(gen.dataUnsubscribe(sub).find(R"("action":"unsubscribe")"), std::string::npos);

    const std::string frame = R"([{"T":"success","msg":"authenticated"},{"T":"error","code":402,"msg":"auth failed"}])";
    alpaca::markets::Expected<std::vector<DataMessage>> parsed = parseDataMessages(frame);
    ASSERT_TRUE(parsed.has_value());
    ASSERT_EQ(parsed->size(), 2U);
    EXPECT_EQ((*parsed)[0].type, DataMessageType::Success);
    EXPECT_EQ((*parsed)[0].message, "authenticated");
    EXPECT_EQ((*parsed)[1].type, DataMessageType::Error);
    EXPECT_EQ((*parsed)[1].error_code, 402);
}

TEST(DataStreamMessagesTest, OptionsDataStreamConstantsAndFrameDecode) {
    const alpaca::markets::Expected<ParsedWebSocketUrl> indicative =
        parseWebSocketUrl(alpaca::markets::kOptionDataStreamURLIndicative);
    ASSERT_TRUE(indicative.has_value());
    EXPECT_TRUE(indicative->use_tls);
    EXPECT_EQ(indicative->host, "stream.data.alpaca.markets");
    EXPECT_EQ(indicative->path, "/v1beta1/indicative");

    const alpaca::markets::Expected<ParsedWebSocketUrl> opra =
        parseWebSocketUrl(alpaca::markets::kOptionDataStreamURLOPRA);
    ASSERT_TRUE(opra.has_value());
    EXPECT_TRUE(opra->use_tls);
    EXPECT_EQ(opra->host, "stream.data.alpaca.markets");
    EXPECT_EQ(opra->path, "/v1beta1/opra");

    const std::string options_frame =
        R"([{"T":"t","S":"AAPL261218C00250000","p":3.45,"s":2,"x":"C","t":"2026-12-14T15:00:00Z"},)"
        R"({"T":"q","S":"AAPL261218C00250000","bp":3.40,"bs":10,"ap":3.50,"as":12,"t":"2026-12-14T15:00:01Z"}])";
    const alpaca::markets::Expected<std::vector<DataMessage>> parsed = parseDataMessages(options_frame);
    ASSERT_TRUE(parsed.has_value());
    ASSERT_EQ(parsed->size(), 2U);
    EXPECT_EQ((*parsed)[0].type, DataMessageType::Trade);
    EXPECT_EQ((*parsed)[0].symbol, "AAPL261218C00250000");
    ASSERT_TRUE((*parsed)[0].trade.has_value());
    EXPECT_DOUBLE_EQ((*parsed)[0].trade->price, 3.45);
    EXPECT_EQ((*parsed)[1].type, DataMessageType::Quote);
    EXPECT_EQ((*parsed)[1].symbol, "AAPL261218C00250000");
    ASSERT_TRUE((*parsed)[1].quote.has_value());
    EXPECT_DOUBLE_EQ((*parsed)[1].quote->bid_price, 3.40);
    EXPECT_DOUBLE_EQ((*parsed)[1].quote->ask_price, 3.50);
}
