#pragma once

/**
 * @file version.hpp
 * @brief Compile-time and runtime version metadata for alpaca-markets-cpp.
 */

#include <string_view>

/// Major semantic version number.
#define ALPACA_MARKETS_VERSION_MAJOR 0
/// Minor semantic version number.
#define ALPACA_MARKETS_VERSION_MINOR 3
/// Patch semantic version number.
#define ALPACA_MARKETS_VERSION_PATCH 0
/// Semantic version string.
#define ALPACA_MARKETS_VERSION "0.3.0"

namespace alpaca::markets {

/// Compile-time semantic version string.
inline constexpr std::string_view kVersion = ALPACA_MARKETS_VERSION;

/// Return the semantic version string of the SDK.
[[nodiscard]] inline constexpr std::string_view version() noexcept {
    return kVersion;
}

}  // namespace alpaca::markets
