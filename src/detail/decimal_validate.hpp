#pragma once

#include <charconv>
#include <cmath>
#include <string_view>

namespace alpaca::markets::detail {

inline bool isValidPositiveDecimal(std::string_view text) noexcept {
    if (text.empty() || text.size() > 64) {
        return false;
    }
    bool seen_dot = false;
    bool seen_digit = false;
    bool seen_nonzero = false;
    for (const char ch : text) {
        if (ch == '.') {
            if (seen_dot) {
                return false;
            }
            seen_dot = true;
            continue;
        }
        if (ch < '0' || ch > '9') {
            return false;
        }
        seen_digit = true;
        if (ch != '0') {
            seen_nonzero = true;
        }
    }
    return seen_digit && seen_nonzero;
}

inline bool isValidPercentage(std::string_view text) noexcept {
    if (!isValidPositiveDecimal(text)) {
        return false;
    }
    double val = 0.0;
    const std::from_chars_result res = std::from_chars(text.data(), text.data() + text.size(), val);
    return res.ec == std::errc{} && res.ptr == text.data() + text.size() && std::isfinite(val) && val > 0.0 &&
           val <= 100.0;
}

}  // namespace alpaca::markets::detail
