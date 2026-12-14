#include <cstddef>
#include <cstdint>

#include "fuzz_targets.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    alpaca::markets::fuzz::runOrderRequest(data, size);
    return 0;
}
