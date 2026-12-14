#pragma once

#include <algorithm>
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
    const std::string_view::size_type dot = text.find('.');
    std::string_view int_part = dot == std::string_view::npos ? text : text.substr(0, dot);
    const std::string_view frac_part = dot == std::string_view::npos ? std::string_view{} : text.substr(dot + 1);
    while (int_part.starts_with('0')) {
        int_part.remove_prefix(1);
    }
    if (int_part.size() > 3) {
        return false;
    }
    unsigned int_val = 0;
    for (const char ch : int_part) {
        int_val = int_val * 10U + static_cast<unsigned>(ch - '0');
    }
    if (int_val > 100U) {
        return false;
    }
    if (int_val == 100U) {
        return std::ranges::all_of(frac_part, [](char ch) noexcept { return ch == '0'; });
    }
    return true;
}

}  // namespace alpaca::markets::detail
