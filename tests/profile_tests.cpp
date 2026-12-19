#include "community/Profile.hpp"

#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using rb::community::Profile;
using rb::community::TapState;
namespace fs = std::filesystem;

void check(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}

void near(double value, double expected, const char* what) {
    check(std::abs(value - expected) < 1e-9, what);
}

// Creates a unique writable temp directory. Returns {} when nothing is writable.
fs::path makeTempDir() {
    std::vector<fs::path> bases;
    if (const char* env = std::getenv("RB_PROFILE_TEST_TMP"); env != nullptr && *env != '\0') bases.emplace_back(env);
    std::error_code ec;
    const fs::path systemTemp = fs::temp_directory_path(ec);
    if (!ec && !systemTemp.empty()) bases.push_back(systemTemp);
    bases.push_back(fs::current_path() / "build_lead");
    bases.push_back(fs::current_path());
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    for (const auto& base : bases) {
        const fs::path path = base / ("rb-profile-" + std::to_string(stamp));
        std::error_code createEc;
        if (fs::create_directory(path, createEc) && !createEc) return path;
    }
    return {};
}

struct TempDir {
    fs::path path = makeTempDir();
    explicit TempDir(bool needWritable = true) {
        if (needWritable) check(!path.empty(), "create isolated test directory");
    }
    ~TempDir() { if (!path.empty()) { std::error_code ec; fs::remove_all(path, ec); } }
};

void testRating() {
    Profile p;
    near(p.base(), 0, "initial baseline");
    near(p.rating(), 0, "initial rating");
    p.record("below", 18, 0.699999);
    near(p.rating(), 0, "below 70 percent does not score");
    p.record("same", 18, 0.70);
    near(p.rating(), 2.0 / 30, "70 percent threshold");
    p.record("same", 18, 0.775);
    p.record("same", 18, 0.7);
    near(p.rating(), 4.5 / 30, "only personal best counts");
    p.setBase(12);
    near(p.rating(), 12, "weak results do not lower baseline");
    p.record("same", 15, 1);
    p.record("same", 15, 1);
    near(p.rating(), 12.2, "perfect fills one regular and one perfect slot only");
    p.setBase(10);
    near(p.rating(), 10 + 10.0 / 30, "rebase without losing bests");
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    p.setBase(nan);
    p.setBase(-1);
    p.record("", 20, 1);
    p.record("NaN", nan, 1);
    p.record("infinite", std::numeric_limits<double>::infinity(), 1);
    p.record("bad accuracy", 20, nan);
    p.record("percent instead of fraction", 20, 99);
    near(p.rating(), 10 + 10.0 / 30, "invalid inputs ignored");

    Profile many;
    for (int i = 1; i <= 30; ++i) many.record(std::to_string(i), i, 1);
    // Top 27 are [4,30], and the three best perfects are [28,30].
    near(many.rating(), (27 * 17 + 28 + 29 + 30) / 30.0, "top 27 plus three perfects");
}

void testPersistenceAndOfflineLogin() {
    TempDir temp;
    const auto file = temp.path / L"\u6210\u7ee9" / "profile.json";
    Profile original;
    check(!original.load(file), "missing profile");
    check(original.tapStatus().state == TapState::Offline, "fresh profile is offline");
    original.connectTapTap("invalid id with whitespace"); // rejected locally, even with an environment ID
    const auto status = original.tapStatus();
    check(status.state == TapState::Failed && status.qrUrl.empty() && !status.message.empty(),
          "invalid client must not create a QR code or an authorization");
    original.setBase(12.25);
    original.record("人是猫/IN", 16, 1);
    check(original.save(file), "save creates parents");
    original.record("人是猫/HD", 14, 0.99);
    check(original.save(file), "replace existing profile");
    Profile read;
    check(read.load(file), "load valid profile");
    near(read.base(), 12.25, "persisted manual baseline");
    near(read.rating(), original.rating(), "persisted distinct difficulty bests");
    read.record("人是猫/IN", 16, 1);
    near(read.rating(), original.rating(), "loaded key still deduplicates");
    check(read.tapStatus().state == TapState::Offline, "login status not persisted");
    original.disconnectTapTap();
    check(original.tapStatus().state == TapState::Offline, "disconnect");
    near(original.rating(), read.rating(), "disconnect never changes local rating");

    for (const auto* bad : {"{", R"({"version":2,"base":1,"bests":{}})",
             R"({"version":1,"base":1,"bests":{"bad":{"score":1,"perfect":2}}})"}) {
        std::ofstream(file, std::ios::trunc) << bad;
        check(!read.load(file), "reject invalid or unsupported file");
        near(read.rating(), original.rating(), "parse failure preserves in-memory bests");
    }
    check(!read.save(temp.path), "cannot replace a directory with a profile");
}
} // namespace

int main() {
    try {
        testRating();
        testPersistenceAndOfflineLogin();
        std::cout << "profile tests passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "profile tests failed: " << error.what() << '\n';
        return 1;
    }
}
