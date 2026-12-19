#include "community/Search.hpp"

#include <nlohmann/json.hpp>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string_view>
#include <utility>

namespace rb::community {
namespace search_detail {

constexpr std::string_view fileBase = "https://phira.5wyxi.com/files/";
constexpr std::string_view cdnBase = "https://phira-cdn.5wyxi.com/";

std::string encode(std::string_view text) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

// Only the public Phira file endpoint is accepted from the caller or chart JSON.
bool validFile(std::string_view url) {
    if (!url.starts_with(fileBase) || url.size() != fileBase.size() + 36) return false;
    const auto uuid = url.substr(fileBase.size());
    for (size_t i = 0; i < uuid.size(); ++i) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (uuid[i] != '-') return false;
        } else if (std::string_view("0123456789abcdefABCDEF").find(uuid[i]) == std::string_view::npos) {
            return false;
        }
    }
    return true;
}

bool validRedirect(std::string_view source, std::string_view location) {
    if (!validFile(source) || !location.starts_with(cdnBase)) return false;
    location.remove_prefix(cdnBase.size());
    if (location.substr(0, 36) != source.substr(fileBase.size())) return false;
    if (location.size() == 36) return true;
    return location[36] == '?' && location.size() <= 2048 &&
           location.substr(37).find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789=&_-.%~") == std::string_view::npos;
}

static std::string display(std::string_view text) {
    // Bound each user-contributed label without splitting a UTF-8 character.
    size_t end = std::min<size_t>(text.size(), 240);
    while (end && end < text.size() && (text[end] & 0xc0) == 0x80) --end;
    std::string value(text.substr(0, end));
    for (char& c : value) if (static_cast<unsigned char>(c) < 32) c = ' ';
    return value;
}

SearchResult parseCharts(std::string_view body) {
    using Json = nlohmann::json;
    const auto data = Json::parse(body, [](int depth, Json::parse_event_t, Json&) { return depth < 16; }, false);
    const auto rows = data.find("results");
    if (rows == data.end() || !rows->is_array()) return {{}, "Phira 返回的搜索数据无效"};
    SearchResult result;
    for (const auto& row : *rows) {
        const auto id = row.find("id");
        if (id == row.end() || !id->is_number_unsigned() || *id == 0 || *id > 2147483647) continue;
        const auto field = [&](const char* key) -> std::string_view {
            const auto it = row.find(key);
            if (it == row.end() || !it->is_string()) return {};
            return it->get_ref<const std::string&>();
        };
        SearchItem item;
        item.title = display(field("name"));
        if (item.title.empty()) continue;
        item.detail = "Phira";
        for (const auto key : {"level", "composer", "charter"}) {
            const auto label = display(field(key));
            if (!label.empty()) item.detail += " · " + label;
        }
        item.url = "https://phira.moe/chart/" + id->dump();
        if (validFile(field("file"))) item.downloadUrl = field("file");
        result.items.push_back(std::move(item));
        if (result.items.size() == 30) break;
    }
    return result;
}

static std::string lowerAscii(std::string_view text) {
    std::string out(text);
    for (char& c : out) if ('A' <= c && c <= 'Z') c += 'a' - 'A';
    return out;
}

std::vector<SearchItem> tracks(std::string_view tsv, std::string_view query) {
    const auto needle = lowerAscii(query);
    std::vector<SearchItem> hits;
    size_t lineNumber = 0;
    while (!tsv.empty() && hits.size() < 12) {
        const auto lineEnd = tsv.find('\n');
        const auto line = tsv.substr(0, lineEnd);
        tsv.remove_prefix(lineEnd == tsv.npos ? tsv.size() : lineEnd + 1);
        ++lineNumber;
        // Community info.tsv: song key, title, composer, illustrator, charters...
        const auto a = line.find('\t');
        if (a == line.npos || !a) continue;
        const auto b = line.find('\t', a + 1);
        if (b == line.npos || b == a + 1) continue;
        const auto c = line.find('\t', b + 1);
        if (c == line.npos || lowerAscii(line.substr(0, c)).find(needle) == line.npos) continue;
        const auto title = display(line.substr(a + 1, b - a - 1));
        const auto artist = display(line.substr(b + 1, c - b - 1));
        hits.push_back({title, "Phigros 社区曲库 · " + artist,
                        "https://github.com/7aGiven/Phigros_Resource/blob/info/info.tsv#L" + std::to_string(lineNumber), {}});
    }
    return hits;
}

} // namespace search_detail

namespace {
using namespace search_detail;
using HttpHandle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
using Clock = std::chrono::steady_clock;
constexpr size_t metadataLimit = 2 * 1024 * 1024;
constexpr size_t packageLimit = 128 * 1024 * 1024;

std::string networkError() {
    const auto code = GetLastError();
    if (code == ERROR_WINHTTP_TIMEOUT) return "网络请求超时";
    return "网络请求失败（WinHTTP " + std::to_string(code) + "）";
}

// Callers supply only fixed hosts and ASCII request targets. Automatic redirects
// are disabled even on metadata requests; only a single signed CDN hop is valid.
template<class Sink>
std::string fetch(const wchar_t* host, std::string path, size_t limit, Sink sink,
                  std::string_view packageUrl = {}, const wchar_t* headers = nullptr) {
    HttpHandle session(WinHttpOpen(L"RasterBeat/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle);
    if (!session || !WinHttpSetTimeouts(session.get(), 4000, 5000, 5000, 10000)) return networkError();
    const auto deadline = Clock::now() + std::chrono::seconds(packageUrl.empty() ? 18 : 90);
    for (int hop = 0; hop < 2; ++hop) {
        HttpHandle connection(WinHttpConnect(session.get(), host, INTERNET_DEFAULT_HTTPS_PORT, 0), WinHttpCloseHandle);
        if (!connection) return networkError();
        const std::wstring target(path.begin(), path.end());
        HttpHandle request(WinHttpOpenRequest(connection.get(), L"GET", target.c_str(), nullptr,
                                              WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                              WINHTTP_FLAG_SECURE | WINHTTP_FLAG_ESCAPE_DISABLE), WinHttpCloseHandle);
        DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES;
        if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)) ||
            !WinHttpSendRequest(request.get(), headers, headers ? static_cast<DWORD>(-1) : 0,
                                WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.get(), nullptr)) return networkError();
        DWORD status = 0, bytes = sizeof(status);
        if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 nullptr, &status, &bytes, nullptr)) return networkError();
        if (Clock::now() >= deadline) return "网络请求超时";
        if (!hop && !packageUrl.empty() && (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)) {
            wchar_t location[2200]{};
            bytes = sizeof(location);
            if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_LOCATION, nullptr, location, &bytes, nullptr))
                return "无法读取谱包跳转地址";
            const std::wstring_view redirect(location, bytes / sizeof(wchar_t));
            if (redirect.find_first_not_of(L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:/.?=&_%~-") != redirect.npos)
                return "谱包跳转地址无效";
            const std::string url(redirect.begin(), redirect.end());
            if (!validRedirect(packageUrl, url)) return "谱包跳转地址不受信任";
            host = L"phira-cdn.5wyxi.com";
            path = url.substr(cdnBase.size() - 1);
            continue;
        }
        if (status != 200) return "服务器返回 HTTP " + std::to_string(status);
        std::optional<size_t> expected;
        wchar_t length[32]{};
        bytes = sizeof(length);
        if (WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_CONTENT_LENGTH, nullptr, length, &bytes, nullptr)) {
            const std::wstring_view value(length, bytes / sizeof(wchar_t));
            if (value.empty() || value.find_first_not_of(L"0123456789") != value.npos) return "响应长度无效";
            size_t size = 0;
            for (auto digit : value) {
                size = size * 10 + (digit - L'0');
                if (size > limit) return "下载内容超出大小限制";
            }
            expected = size;
        } else if (GetLastError() != ERROR_WINHTTP_HEADER_NOT_FOUND) return networkError();
        size_t total = 0;
        std::array<char, 32768> buffer;
        for (;;) {
            DWORD received = 0;
            if (!WinHttpReadData(request.get(), buffer.data(), static_cast<DWORD>(buffer.size()), &received))
                return networkError();
            if (Clock::now() >= deadline) return "网络请求超时";
            if (!received) break;
            total += received;
            if (total > limit) return "下载内容超出大小限制";
            if (!sink(std::string_view(buffer.data(), received))) return "无法写入临时谱包";
        }
        if (!total || (expected && *expected != total)) return "下载内容不完整";
        return {};
    }
    return "谱包跳转次数过多";
}

struct TemporaryFile {
    std::filesystem::path path;
    HANDLE handle = INVALID_HANDLE_VALUE;
    ~TemporaryFile() {
        if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
        if (!path.empty()) DeleteFileW(path.c_str());
    }
};

// The unauthenticated GitHub API has a shared hourly quota. Fetch the small
// catalogue once per session interval, not once for every keyword.
std::string searchTracks(const std::string& key, std::vector<SearchItem>& hits) {
    static std::mutex lock;
    static std::string catalogue;
    static Clock::time_point refreshed{};
    const std::lock_guard guard(lock);
    if (catalogue.empty() || Clock::now() - refreshed > std::chrono::hours(1)) {
        std::string body;
        const auto error = fetch(L"api.github.com", "/repos/7aGiven/Phigros_Resource/contents/info.tsv?ref=info",
                                 metadataLimit, [&](std::string_view data) { body.append(data); return true; },
                                 {}, L"Accept: application/vnd.github.raw+json\r\n");
        if (error.empty() && !tracks(body, {}).empty()) {
            catalogue = std::move(body);
            refreshed = Clock::now();
        } else if (catalogue.empty()) return error.empty() ? "曲库数据无效" : error;
    }
    hits = tracks(catalogue, key);
    return {};
}
} // namespace

SearchResult searchCharts(const std::string& query, bool phigros) {
    using namespace search_detail;
    if (query.size() > 256 || query.find('\0') != query.npos) return {{}, "搜索关键词无效或过长"};
    const auto first = query.find_first_not_of(" \t\r\n");
    const auto key = first == query.npos ? std::string{} : query.substr(first, query.find_last_not_of(" \t\r\n") - first + 1);
    const auto terms = key.empty() && phigros ? "Phigros" : key;
    std::string body;
    const auto append = [&](std::string_view data) { body.append(data); return true; };
    SearchResult result;
    result.error = fetch(L"api.phira.cn", "/chart?search=" + encode(terms), metadataLimit, append);
    if (result.error.empty()) result = parseCharts(body);
    if (phigros) {
        std::vector<SearchItem> matches;
        const auto error = searchTracks(key, matches);
        if (error.empty()) {
            // Keep downloadable results visible alongside the separate catalogue.
            const auto at = result.items.begin() + std::min<size_t>(result.items.size(), 3);
            result.items.insert(at, matches.begin(), matches.end());
        } else if (result.items.empty() && result.error.empty()) result.error = "Phigros 社区曲库：" + error;
    }
    if (phigros || !result.error.empty()) {
        const std::string source = phigros ? "Phigros" : "Phira";
        result.items.push_back({"在浏览器搜索 " + source, "社区谱面与曲目信息",
                                "https://www.bing.com/search?q=" + encode(source + " 谱面 " + key), {}});
    }
    return result;
}

namespace search_detail {
using Sink = std::function<bool(std::string_view)>;
using Transfer = std::function<std::string(const Sink&)>;

std::string savePackage(const std::filesystem::path& outputFile, const Transfer& transfer) {
    if (!outputFile.has_filename() || outputFile.native().find(L'\0') != std::wstring::npos) return "谱包保存路径无效";
    std::error_code ec;
    if (std::filesystem::exists(outputFile, ec) || ec) return "目标文件已存在或不可访问";
    if (outputFile.has_parent_path()) std::filesystem::create_directories(outputFile.parent_path(), ec);
    if (ec) return "无法创建谱包保存目录";
    auto part = outputFile;
    part += L".part";
    const auto file = CreateFileW(part.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return "无法创建临时谱包文件";
    TemporaryFile temp{std::move(part), file};
    std::string prefix;
    size_t total = 0;
    const auto error = transfer([&](std::string_view chunk) {
        if (prefix.size() < 4) prefix.append(chunk.substr(0, 4 - prefix.size()));
        total += chunk.size();
        DWORD written = 0;
        return WriteFile(file, chunk.data(), static_cast<DWORD>(chunk.size()), &written, nullptr) && written == chunk.size();
    });
    if (!error.empty()) return error;
    if (total < 52 || prefix != "PK\x03\x04") return "下载内容不是有效的 ZIP 谱包";
    if (!FlushFileBuffers(file)) return "保存谱包失败";
    CloseHandle(file);
    temp.handle = INVALID_HANDLE_VALUE;
    if (!MoveFileW(temp.path.c_str(), outputFile.c_str())) return "无法保存谱包，目标文件可能已存在";
    temp.path.clear();
    return {};
}

} // namespace search_detail

std::string downloadChart(const SearchItem& item, const std::filesystem::path& outputFile) {
    using namespace search_detail;
    if (!validFile(item.downloadUrl)) return "此条目没有可信的 Phira 谱包地址";
    return savePackage(outputFile, [&](const Sink& sink) {
        return fetch(L"phira.5wyxi.com", "/files/" + item.downloadUrl.substr(fileBase.size()), packageLimit,
                     sink, item.downloadUrl);
    });
}

} // namespace rb::community
