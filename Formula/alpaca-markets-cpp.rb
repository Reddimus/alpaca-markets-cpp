class AlpacaMarketsCpp < Formula
  desc "C++23 SDK and read-only CLI for Alpaca Trading v2, Market Data v2, and WebSockets"
  homepage "https://github.com/Reddimus/alpaca-markets-cpp"
  url "https://github.com/Reddimus/alpaca-markets-cpp/archive/refs/tags/v0.3.0.tar.gz"
  sha256 "0000000000000000000000000000000000000000000000000000000000000000"
  license "MIT"

  depends_on "cmake" => :build
  depends_on "pkgconf" => :build
  depends_on "brotli"
  depends_on "libwebsockets"
  depends_on "openssl@3"
  depends_on "zlib"

  def install
    system "cmake", "-S", ".", "-B", "build",
           "-DALPACA_MARKETS_BUILD_TESTS=OFF",
           "-DALPACA_MARKETS_BUILD_EXAMPLES=OFF",
           "-DALPACA_MARKETS_BUILD_CLI=ON",
           "-DALPACA_MARKETS_BUILD_BENCHMARKS=OFF",
           "-DALPACA_MARKETS_BUILD_FUZZERS=OFF",
           *std_cmake_args
    system "cmake", "--build", "build", "--parallel"
    system "cmake", "--install", "build"
  end

  test do
    assert_match "alpaca-cli 0.3.0", shell_output("#{bin}/alpaca-cli --version")
    assert_match "PA3DEMO8901", shell_output("#{bin}/alpaca-cli --sample")
  end
end
