#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "fuzz/fuzz_targets.hpp"

namespace alpaca::markets {
namespace {

std::vector<std::filesystem::path> listCorpusFiles(const std::filesystem::path& dir) {
    std::vector<std::filesystem::path> files;
    if (!std::filesystem::exists(dir)) {
        return files;
    }
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(dir)) {
        if (entry.is_regular_file()) {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

std::vector<std::uint8_t> readBytes(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

TEST(FuzzCorpusReplayTest, ReplaysAllSeedsWithoutError) {
    const std::filesystem::path root(ALPACA_FUZZ_CORPUS_DIR);
    ASSERT_TRUE(std::filesystem::exists(root)) << "Missing corpus directory: " << root;

    const std::vector<std::filesystem::path> rest_seeds = listCorpusFiles(root / "rest_json");
    const std::vector<std::filesystem::path> ws_seeds = listCorpusFiles(root / "ws_frame");
    const std::vector<std::filesystem::path> order_seeds = listCorpusFiles(root / "order_request");

    ASSERT_FALSE(rest_seeds.empty());
    ASSERT_FALSE(ws_seeds.empty());
    ASSERT_FALSE(order_seeds.empty());

    for (const std::filesystem::path& seed : rest_seeds) {
        const std::vector<std::uint8_t> bytes = readBytes(seed);
        fuzz::runRestJson(bytes.data(), bytes.size());
    }
    for (const std::filesystem::path& seed : ws_seeds) {
        const std::vector<std::uint8_t> bytes = readBytes(seed);
        fuzz::runWsFrame(bytes.data(), bytes.size());
    }
    for (const std::filesystem::path& seed : order_seeds) {
        const std::vector<std::uint8_t> bytes = readBytes(seed);
        fuzz::runOrderRequest(bytes.data(), bytes.size());
    }
}

}  // namespace
}  // namespace alpaca::markets
