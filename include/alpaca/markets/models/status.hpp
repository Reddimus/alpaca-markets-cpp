#pragma once

#include <expected>
#include <ostream>
#include <string>
#include <utility>

namespace alpaca::markets {

/**
 * @brief The status of various Alpaca actions.
 */
enum class ActionStatus {
    /// Open orders or resources.
    Open,
    /// Closed orders or resources.
    Closed,
    /// Active assets or contracts.
    Active,
    /// All statuses combined.
    All,
};

/**
 * @brief Convert an ActionStatus to its API query string.
 * @param status Action status enum value.
 * @return Lowercase API string representation.
 */
std::string actionStatusToString(ActionStatus status);

/**
 * @brief Result status expressing success (`code == 0`) or a typed error message.
 */
class Status {
public:
    /**
     * @brief Construct a Status with an optional code (0 indicates success).
     * @param c Numeric status code (0 for OK, non-zero for error).
     */
    explicit Status(int c = 0) : code_(c), message_("OK") {}

    /**
     * @brief Construct a Status with an explicit code and message.
     * @param c Status code (0 for OK, non-zero for failure).
     * @param m Human-readable status or error message.
     */
    Status(int c, std::string m) : code_(c), message_(std::move(m)) {}

    /**
     * @brief Return the numeric status code.
     * @return Zero on success, non-zero on failure.
     */
    [[nodiscard]] int getCode() const { return code_; }

    /**
     * @brief Return the status or error message.
     * @return Message string ("OK" on default success).
     */
    [[nodiscard]] std::string getMessage() const { return message_; }

    /**
     * @brief Check whether this status indicates success.
     * @return True if `getCode() == 0`.
     */
    [[nodiscard]] bool ok() const { return getCode() == 0; }

    /**
     * @brief Synonym for getMessage().
     * @return Status message string.
     */
    [[nodiscard]] std::string toString() const { return getMessage(); }

    /**
     * @brief Synonym for getMessage().
     * @return Status message string.
     */
    [[nodiscard]] std::string what() const { return getMessage(); }

    /**
     * @brief Explicit boolean conversion returning ok().
     */
    explicit operator bool() const { return ok(); }

    /// Compare two Status objects for equality.
    bool operator==(const Status& rhs) const { return (code_ == rhs.getCode()) && (message_ == rhs.getMessage()); }

    /// Compare two Status objects for inequality.
    bool operator!=(const Status& rhs) const { return !operator==(rhs); }

    /// Stream formatting operator for diagnostics and GoogleTest output.
    friend std::ostream& operator<<(std::ostream& os, const Status& s);

private:
    int code_;
    std::string message_;
};

/**
 * @brief C++23 `std::expected` result alias carrying either a value or a Status error.
 * @tparam T Value type on success (may be `void`).
 */
template <typename T>
using Expected = std::expected<T, Status>;

/**
 * @brief Alias for Expected<T>.
 * @tparam T Value type on success (may be `void`).
 */
template <typename T>
using Result = Expected<T>;

/**
 * @brief Convert a legacy `std::pair<Status, T>` result into `Expected<T>`.
 * @tparam T Value type.
 * @param result Pair containing status and model value.
 * @return `Expected<T>` holding the value on success or `std::unexpected(status)` on failure.
 */
template <typename T>
[[nodiscard]] inline Expected<T> toExpected(std::pair<Status, T>&& result) {
    if (!result.first.ok()) {
        return std::unexpected<Status>(std::move(result.first));
    }
    return std::move(result.second);
}

/**
 * @brief Convert a `Status` into `Expected<void>`.
 * @param status Status to convert.
 * @return Empty `Expected<void>` on success or `std::unexpected(status)` on failure.
 */
[[nodiscard]] inline Expected<void> toExpectedStatus(Status status) {
    if (!status.ok()) {
        return std::unexpected<Status>(std::move(status));
    }
    return {};
}

/**
 * @brief Convert an `Expected<T>` result into a legacy `std::pair<Status, T>`.
 * @tparam T Default-constructible value type.
 * @param result Expected value or Status error.
 * @return Pair of `(Status(), value)` on success or `(error, T{})` on failure.
 */
template <typename T>
[[nodiscard]] inline std::pair<Status, T> toPair(Expected<T>&& result) {
    if (!result.has_value()) {
        return std::make_pair(std::move(result.error()), T{});
    }
    return std::make_pair(Status(), std::move(result.value()));
}

/**
 * @brief Detailed API error parsed from a non-2xx Alpaca REST response.
 */
class APIError {
public:
    /**
     * @brief Construct an APIError from HTTP response details.
     * @param http_status_code HTTP status code.
     * @param api_code Alpaca-specific numeric error code from JSON body.
     * @param message Error message from JSON body or raw response.
     * @param body Optional raw response body.
     */
    APIError(int http_status_code, int api_code, std::string message, std::string body = "")
        : http_status_code_(http_status_code),
          api_code_(api_code),
          message_(std::move(message)),
          body_(std::move(body)) {}

    /**
     * @brief Return the HTTP status code.
     */
    [[nodiscard]] int getHTTPStatusCode() const { return http_status_code_; }

    /**
     * @brief Return the Alpaca-specific numeric API code.
     */
    [[nodiscard]] int getAPICode() const { return api_code_; }

    /**
     * @brief Return the parsed error message.
     */
    [[nodiscard]] const std::string& getMessage() const { return message_; }

    /**
     * @brief Return the raw response body.
     */
    [[nodiscard]] const std::string& getBody() const { return body_; }

    /**
     * @brief Format the error message with HTTP status and optional Alpaca code.
     */
    [[nodiscard]] std::string what() const;

    /**
     * @brief Convert this APIError into a failed Status.
     */
    [[nodiscard]] Status toStatus() const { return {1, what()}; }

private:
    int http_status_code_;
    int api_code_;
    std::string message_;
    std::string body_;
};

}  // namespace alpaca::markets
