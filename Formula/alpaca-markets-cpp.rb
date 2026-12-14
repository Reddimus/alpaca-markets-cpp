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

  resource "glaze" do
    url "https://github.com/stephenberry/glaze/archive/refs/tags/v9.1.0.tar.gz"
    sha256 "55f8a675397c505f9bee6c160e1c26b0085868f185d04d7a7727531fdbff4bd4"
  end

  resource "cpp-httplib" do
    url "https://github.com/yhirose/cpp-httplib/archive/refs/tags/v0.70.0.tar.gz"
    sha256 "8692d235059c79e96967688f172e9db0ae3a3aebceeeadbe8606f28418775a48"
  end

  def install
    (buildpath/"vendor/glaze").install resource("glaze")
    (buildpath/"vendor/httplib").install resource("cpp-httplib")

    system "cmake", "-S", ".", "-B", "build",
           "-DFETCHCONTENT_SOURCE_DIR_GLAZE=#{buildpath}/vendor/glaze",
           "-DFETCHCONTENT_SOURCE_DIR_HTTPLIB=#{buildpath}/vendor/httplib",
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
