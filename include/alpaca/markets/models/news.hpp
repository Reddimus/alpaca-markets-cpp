#pragma once

#include <alpaca/markets/models/status.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace alpaca::markets {

/// Image metadata attached to a news article.
struct NewsImage {
    std::string size;  ///< Size label (`"large"`, `"small"`, or `"thumb"`).
    std::string url;   ///< Image URL.
};

/// Single financial news article from Market Data v1beta1.
class News {
public:
    /// Deserialize a JSON object into this News article.
    Status fromJSON(const std::string& json);

    uint64_t id = 0;                   ///< 64-bit article identifier.
    std::string headline;              ///< Article headline.
    std::string author;                ///< Article author.
    std::string created_at;            ///< Publication timestamp (RFC3339).
    std::string updated_at;            ///< Last update timestamp (RFC3339).
    std::string summary;               ///< Short article summary.
    std::string content;               ///< Full HTML/text content when requested.
    std::string url;                   ///< Source URL.
    std::vector<NewsImage> images;     ///< Attached thumbnail/article images.
    std::vector<std::string> symbols;  ///< Tagged ticker symbols.
    std::string source;                ///< Publisher source identifier.
};

/// Paginated news articles envelope.
class NewsArticles {
public:
    /// Deserialize a JSON object into this NewsArticles envelope.
    Status fromJSON(const std::string& json);

    std::vector<News> news;       ///< Articles in this page.
    std::string next_page_token;  ///< Continuation token for pagination.
};

}  // namespace alpaca::markets
