#pragma once

#include <cstddef>

namespace alpaca::bench {

void reset_alloc_counters() noexcept;
void set_alloc_counting(bool enabled) noexcept;
std::size_t alloc_count() noexcept;
std::size_t alloc_bytes() noexcept;

}  // namespace alpaca::bench
