#include <alpaca/markets/markets.hpp>

#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr const char* kSampleClockJson = R"({
    "timestamp": "2026-06-15T14:35:00-04:00",
    "is_open": true,
    "next_open": "2026-06-16T09:30:00-04:00",
    "next_close": "2026-06-15T16:00:00-04:00"
})";

constexpr const char* kSampleAccountJson = R"({
    "id": "paper-demo-0001",
    "account_number": "PA3DEMO8901",
    "status": "ACTIVE",
    "currency": "USD",
    "cash": "84250.50",
    "buying_power": "168501.00",
    "equity": "101420.75",
    "portfolio_value": "101420.75",
    "pattern_day_trader": false,
    "shorting_enabled": true,
    "trading_blocked": false
})";

constexpr const char* kSampleQuoteJson = R"({
    "symbol": "AAPL",
    "quote": {
        "ap": 214.62,
        "as": 300,
        "ax": "Q",
        "bp": 214.60,
        "bs": 450,
        "bx": "V",
        "t": "2026-06-15T14:35:00.125Z",
        "c": ["R"]
    }
})";

constexpr const char* kSampleStreamFrame =
    R"([{"T":"t","S":"AAPL","i":904210,"x":"V","p":214.61,"s":0.5,"t":"2026-06-15T14:35:00.200Z","c":["@"],"z":"C"}])";

void printHelp() {
    std::cout << "alpaca-cli " << alpaca::markets::version() << " - Read-only status & market data CLI\n"
              << "\n"
              << "Usage:\n"
              << "  alpaca-cli --sample [--json]     Offline sample paper-trading status (no credentials needed)\n"
              << "  alpaca-cli --status [--json]     Read-only clock + account status via ALPACA_MARKETS_* / APCA_*\n"
              << "  alpaca-cli --quote SYM [--json]  Read-only latest quote for SYM (add --sample for offline output)\n"
              << "  alpaca-cli --version             Print CLI and SDK version\n"
              << "  alpaca-cli --help                Show this help\n"
              << "\n"
              << "Safety:\n"
              << "  This CLI is strictly read-only and never submits or modifies orders.\n"
              << "  Unset trading URLs default to Paper Trading (https://paper-api.alpaca.markets).\n";
}

void printStatusHuman(std::string_view mode_label, const alpaca::markets::Clock& clock,
                      const alpaca::markets::Account& account, const alpaca::markets::LatestQuote* quote,
                      const alpaca::markets::stream::DataMessage* sample_trade) {
    std::cout << "Alpaca Markets Status [" << mode_label << "] (SDK v" << alpaca::markets::version() << ")\n"
              << "------------------------------------------------------------\n"
              << "  Market Clock : " << (clock.is_open ? "OPEN" : "CLOSED") << "  (" << clock.timestamp << ")\n"
              << "  Next Close   : " << clock.next_close << '\n'
              << "  Account      : " << account.account_number << " [" << account.status << "] " << account.currency
              << '\n'
              << "  Equity       : $" << account.equity << "   Cash: $" << account.cash << '\n'
              << "  Buying Power : $" << account.buying_power << '\n';
    if (quote != nullptr) {
        std::cout << std::fixed << std::setprecision(2) << "  Latest Quote : " << quote->symbol << "  Bid $"
                  << quote->quote.bid_price << " x " << quote->quote.bid_size << "  |  Ask $" << quote->quote.ask_price
                  << " x " << quote->quote.ask_size << '\n';
    }
    if (sample_trade != nullptr && sample_trade->trade.has_value()) {
        std::cout << std::fixed << std::setprecision(2) << "  Stream Tick  : " << sample_trade->symbol << "  Trade $"
                  << sample_trade->trade->price << " x " << sample_trade->trade->size
                  << "  (id=" << sample_trade->trade->id << ")\n";
    }
}

std::string jsonEscape(std::string_view input) {
    constexpr char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(input.size() + 4);
    for (const unsigned char ch : input) {
        switch (ch) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\b':
                out += "\\b";
                break;
            case '\f':
                out += "\\f";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (ch < 0x20U) {
                    out += "\\u00";
                    out.push_back(kHex[(ch >> 4U) & 0x0FU]);
                    out.push_back(kHex[ch & 0x0FU]);
                } else {
                    out.push_back(static_cast<char>(ch));
                }
                break;
        }
    }
    return out;
}

void printStatusJson(std::string_view mode_label, const alpaca::markets::Clock& clock,
                     const alpaca::markets::Account& account) {
    std::cout << R"({"mode":")" << jsonEscape(mode_label) << R"(","sdk_version":")"
              << jsonEscape(alpaca::markets::version()) << R"(","market_open":)" << (clock.is_open ? "true" : "false")
              << R"(,"account_number":")" << jsonEscape(account.account_number) << R"(","status":")"
              << jsonEscape(account.status) << R"(","equity":")" << jsonEscape(account.equity) << R"(","cash":")"
              << jsonEscape(account.cash) << R"(","buying_power":")" << jsonEscape(account.buying_power) << "\"}\n";
}

void printQuoteJson(const alpaca::markets::LatestQuote& quote) {
    std::cout << std::fixed << std::setprecision(4) << R"({"symbol":")" << jsonEscape(quote.symbol)
              << R"(","bid_price":)" << quote.quote.bid_price << R"(,"bid_size":)" << quote.quote.bid_size
              << R"(,"ask_price":)" << quote.quote.ask_price << R"(,"ask_size":)" << quote.quote.ask_size
              << R"(,"timestamp":")" << jsonEscape(quote.quote.timestamp) << "\"}\n";
}

int runSample(bool json_mode, const std::string& quote_symbol) {
    alpaca::markets::Clock clock;
    alpaca::markets::Account account;
    alpaca::markets::LatestQuote quote;
    if (alpaca::markets::Status s = clock.fromJSON(kSampleClockJson); !s.ok()) {
        std::cerr << "Sample clock error: " << s.getMessage() << '\n';
        return 1;
    }
    if (alpaca::markets::Status s = account.fromJSON(kSampleAccountJson); !s.ok()) {
        std::cerr << "Sample account error: " << s.getMessage() << '\n';
        return 1;
    }
    if (alpaca::markets::Status s = quote.fromJSON(kSampleQuoteJson); !s.ok()) {
        std::cerr << "Sample quote error: " << s.getMessage() << '\n';
        return 1;
    }
    if (!quote_symbol.empty()) {
        quote.symbol = quote_symbol;
    }
    alpaca::markets::Expected<std::vector<alpaca::markets::stream::DataMessage>> frame =
        alpaca::markets::stream::parseDataMessages(kSampleStreamFrame);
    const alpaca::markets::stream::DataMessage* sample_trade =
        (frame.has_value() && !frame->empty()) ? &(*frame)[0] : nullptr;

    if (json_mode) {
        if (!quote_symbol.empty()) {
            printQuoteJson(quote);
        } else {
            printStatusJson("offline-sample", clock, account);
        }
        return 0;
    }
    if (!quote_symbol.empty()) {
        std::cout << std::fixed << std::setprecision(2) << "[OFFLINE SAMPLE] " << quote.symbol << "  Bid $"
                  << quote.quote.bid_price << " x " << quote.quote.bid_size << "  |  Ask $" << quote.quote.ask_price
                  << " x " << quote.quote.ask_size << "  (" << quote.quote.timestamp << ")\n";
        return 0;
    }
    printStatusHuman("OFFLINE SAMPLE / PAPER", clock, account, &quote, sample_trade);
    return 0;
}

int runLiveStatus(bool json_mode) {
    alpaca::markets::Environment env;
    if (alpaca::markets::Status s = env.parse(); !s.ok()) {
        std::cerr << "Configuration error: " << s.getMessage() << '\n'
                  << "Tip: run 'alpaca-cli --sample' for offline output, or export ALPACA_MARKETS_KEY_ID and "
                     "ALPACA_MARKETS_SECRET_KEY.\n";
        return 1;
    }

    const alpaca::markets::Client client(env);
    alpaca::markets::Expected<alpaca::markets::Clock> clock = client.v2().getClock();
    if (!clock.has_value()) {
        std::cerr << "Clock request failed: " << clock.error().getMessage() << '\n';
        return 1;
    }
    alpaca::markets::Expected<alpaca::markets::Account> account = client.v2().getAccount();
    if (!account.has_value()) {
        std::cerr << "Account request failed: " << account.error().getMessage() << '\n';
        return 1;
    }

    const bool is_paper = env.getTradingBaseURL().find("paper-api") != std::string::npos;
    const std::string_view label = is_paper ? "PAPER" : "LIVE";
    if (json_mode) {
        printStatusJson(label, *clock, *account);
        return 0;
    }
    printStatusHuman(label, *clock, *account, nullptr, nullptr);
    return 0;
}

int runLiveQuote(const std::string& symbol, bool json_mode) {
    alpaca::markets::Environment env;
    if (alpaca::markets::Status s = env.parse(); !s.ok()) {
        std::cerr << "Configuration error: " << s.getMessage() << '\n';
        return 1;
    }
    const alpaca::markets::Client client(env);
    alpaca::markets::Expected<alpaca::markets::LatestQuote> quote = client.v2().getLatestQuote(symbol);
    if (!quote.has_value()) {
        std::cerr << "Quote request failed: " << quote.error().getMessage() << '\n';
        return 1;
    }
    if (json_mode) {
        printQuoteJson(*quote);
        return 0;
    }
    std::cout << std::fixed << std::setprecision(2) << quote->symbol << "  Bid $" << quote->quote.bid_price << " x "
              << quote->quote.bid_size << "  |  Ask $" << quote->quote.ask_price << " x " << quote->quote.ask_size
              << "  (" << quote->quote.timestamp << ")\n";
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    bool sample = false;
    bool status = false;
    bool json_mode = false;
    std::string quote_symbol;

    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--version" || arg == "-v") {
            std::cout << "alpaca-cli " << alpaca::markets::version() << " (alpaca-markets-cpp "
                      << alpaca::markets::version() << ")\n";
            return 0;
        }
        if (arg == "--help" || arg == "-h") {
            printHelp();
            return 0;
        }
        if (arg == "--sample" || arg == "--demo") {
            sample = true;
        } else if (arg == "--status") {
            status = true;
        } else if (arg == "--json") {
            json_mode = true;
        } else if (arg == "--quote") {
            if (i + 1 >= argc) {
                std::cerr << "Missing symbol for --quote\n\n";
                printHelp();
                return 2;
            }
            const std::string_view next_arg(argv[++i]);
            if (next_arg.empty() || next_arg.starts_with('-')) {
                std::cerr << "Invalid symbol for --quote: " << next_arg << "\n\n";
                printHelp();
                return 2;
            }
            quote_symbol = std::string(next_arg);
        } else {
            std::cerr << "Unknown or incomplete option: " << arg << "\n\n";
            printHelp();
            return 2;
        }
    }

    if (status && !quote_symbol.empty()) {
        std::cerr << "Cannot combine --status and --quote\n\n";
        printHelp();
        return 2;
    }

    if (sample) {
        return runSample(json_mode, quote_symbol);
    }
    if (!quote_symbol.empty()) {
        return runLiveQuote(quote_symbol, json_mode);
    }
    if (status) {
        return runLiveStatus(json_mode);
    }

    printHelp();
    return 0;
}
