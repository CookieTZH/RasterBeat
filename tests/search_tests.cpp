#include "community/Search.hpp"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <string_view>
#include <vector>

// Internal seams for deterministic parser, redirect and file-publication tests.
namespace rb::community::search_detail {
std::string encode(std::string_view);
bool validFile(std::string_view);
bool validRedirect(std::string_view, std::string_view);
SearchResult parseCharts(std::string_view);
std::vector<SearchItem> tracks(std::string_view, std::string_view);
using Sink = std::function<bool(std::string_view)>;
using Transfer = std::function<std::string(const Sink&)>;
std::string savePackage(const std::filesystem::path&, const Transfer&);
}

namespace fs = std::filesystem;
using namespace rb::community;
using namespace rb::community::search_detail;

static int failures = 0;
#define CHECK(expr) do { if (!(expr)) { std::cerr << __LINE__ << ": " #expr "\n"; ++failures; } } while (false)

// Creates a unique writable temp directory. Returns {} when nothing is writable.
static fs::path makeTempDir() {
    std::vector<fs::path> bases;
    if (const char* env = std::getenv("RB_SEARCH_TEST_TMP"); env != nullptr && *env != '\0') bases.emplace_back(env);
    std::error_code ec;
    const fs::path systemTemp = fs::temp_directory_path(ec);
    if (!ec && !systemTemp.empty()) bases.push_back(systemTemp);
    bases.push_back(fs::current_path() / "build_lead");
    bases.push_back(fs::current_path());
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    for (const auto& base : bases) {
        const fs::path path = base / ("rb-search-" + std::to_string(stamp));
        std::error_code createEc;
        if (fs::create_directory(path, createEc) && !createEc) return path;
    }
    return {};
}

static void testFiles() {
    const auto dir = makeTempDir();
    if (dir.empty()) { CHECK(false); return; }
    const auto out = dir / L"测试.pez";
    const auto part = dir / L"测试.pez.part";
    CHECK(!savePackage(out, [&](const Sink& write) {
        CHECK(fs::exists(part) && !fs::exists(out));
        CHECK(write("PK"));
        return std::string("中断");
    }).empty());
    CHECK(fs::is_empty(dir));
    CHECK(!savePackage(out, [](const Sink& write) {
        CHECK(write(std::string(128, 'x')));
        return std::string{};
    }).empty());
    CHECK(fs::is_empty(dir));

    // A real one-entry ZIP, split inside the local-file signature.
    const std::string hex = "504b03041400000000008256935d0000000000000000000000000100000061"
                            "504b010214001400000000008256935d00000000000000000000000001000000000000000000000080010000000061"
                            "504b050600000000010001002f0000001f0000000000";
    std::string data;
    for (size_t i = 0; i < hex.size(); i += 2)
        data.push_back(static_cast<char>(std::stoi(hex.substr(i, 2), nullptr, 16)));
    const auto transfer = [&](const Sink& write) {
        CHECK(write(std::string_view(data).substr(0, 1)));
        CHECK(write(std::string_view(data).substr(1)));
        return std::string{};
    };
    { std::ofstream existing(part); existing << "busy"; }
    CHECK(!savePackage(out, transfer).empty());
    CHECK(fs::exists(part) && fs::file_size(part) == 4);
    fs::remove(part);
    CHECK(savePackage(out, transfer).empty());
    CHECK(!fs::exists(part));
    CHECK(!savePackage(out, [](const Sink&) { CHECK(false); return std::string{}; }).empty());
    {
        std::ifstream in(out, std::ios::binary);
        const std::string saved{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        CHECK(saved == data);
    }
    fs::remove(out);
    fs::remove(dir);
}

int main() {
    CHECK(encode("猫 +&?#/%") == "%E7%8C%AB%20%2B%26%3F%23%2F%25");
    CHECK(encode("abc-._~012") == "abc-._~012");
    CHECK(!searchCharts(std::string(257, 'a'), true).error.empty());
    CHECK(!searchCharts(std::string("a\0b", 3), false).error.empty());
    const std::string uuid = "fd47a8ce-d12e-4792-b30b-449a26701e55";
    const auto file = "https://phira.5wyxi.com/files/" + uuid;
    const auto cdn = "https://phira-cdn.5wyxi.com/" + uuid;
    CHECK(validFile(file));
    CHECK(!validFile(file + "?url=x"));
    CHECK(!validFile("http://phira.5wyxi.com/files/" + uuid));
    CHECK(!validFile("https://phira.5wyxi.com@example.org/files/" + uuid));
    CHECK(!validFile("https://phira.5wyxi.com.example.org/files/" + uuid));
    CHECK(!validFile("https://phira.5wyxi.com/files/../" + uuid));
    CHECK(!validFile(cdn));
    CHECK(validRedirect(file, cdn + "?sign=abcd&t=123"));
    CHECK(!validRedirect(file, cdn + "?x=1\r\n"));
    CHECK(!validRedirect(file, cdn.substr(0, cdn.size() - 1) + "9"));
    CHECK(!validRedirect(file, "https://phira-cdn.5wyxi.com.example.org/" + uuid));
    CHECK(!validRedirect(file, "http://phira-cdn.5wyxi.com/" + uuid));
    CHECK(!downloadChart({"", "", "", "https://example.org/"}, {}).empty());

    const auto result = parseCharts(R"({"count":4,"results":[
        {"id":63591,"name":"人是猫","level":"IN Lv.12","composer":"A","charter":"B",
         "file":"https://phira.5wyxi.com/files/fd47a8ce-d12e-4792-b30b-449a26701e55"},
        {"id":6,"name":"外部\n链接","file":"https://example.org/fake","composer":null},
        {"id":-1,"name":"无效"},{"id":33,"name":false},null]})");
    CHECK(result.error.empty() && result.items.size() == 2);
    if (result.items.size() == 2) {
        CHECK(result.items[0].title == "人是猫");
        CHECK(result.items[0].detail.find("IN Lv.12") != std::string::npos);
        CHECK(result.items[0].url == "https://phira.moe/chart/63591");
        CHECK(result.items[0].downloadUrl == file);
        CHECK(result.items[1].downloadUrl.empty() && result.items[1].title == "外部 链接");
    }
    CHECK(!parseCharts("not JSON").error.empty());
    CHECK(!parseCharts(R"({"results":{}})").error.empty());
    CHECK(parseCharts(R"({"results":[]})").error.empty());
    const auto hits = tracks("bad\nkey\tGlaciaxion\tSunsetRay\tArt\r\n", "sUNSet");
    CHECK(hits.size() == 1);
    if (!hits.empty()) {
        CHECK(hits.front().title == "Glaciaxion" && hits.front().url.ends_with("#L2"));
        CHECK(hits.front().downloadUrl.empty());
    }
    CHECK(tracks("key\t人是猫\tA\tB", "猫").size() == 1);
    CHECK(tracks("key\tA\tB\tC", "missing").empty());
    testFiles();
    return failures ? 1 : 0;
}
