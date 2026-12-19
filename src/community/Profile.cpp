#include "community/Profile.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <fstream>
#include <mutex>
#include <numeric>
#include <stdexcept>
#include <thread>
#include <utility>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>

namespace rb::community {
namespace {
using Json = nlohmann::json;
using Clock = std::chrono::steady_clock;
using Seconds = std::chrono::seconds;

bool validValue(double n) { return std::isfinite(n) && n >= 0 && n <= 100; }

// Keep a fixed number of slots in descending order without allocating in rating().
template<std::size_t N>
void offer(std::array<double, N>& slots, double value) {
    if (value <= slots.back()) return;
    auto pos = std::upper_bound(slots.begin(), slots.end(), value, std::greater<double>{});
    std::move_backward(pos, slots.end() - 1, slots.end());
    *pos = value;
}

std::string formEncode(const std::string& value) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : value) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '.' || c == '_' || c == '~') {
            out += static_cast<char>(c);
        } else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}

// Fixed HTTPS origin, no cookies, redirects or implicit Windows credentials.
// The response is deliberately never included in a diagnostic.
Json post(const wchar_t* path, std::string body) {
    using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    auto check = [](bool ok) {
        if (!ok) throw std::runtime_error("TapTap request failed");
    };
    Handle session(WinHttpOpen(L"RasterBeat", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                               WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0), WinHttpCloseHandle);
    check(session && WinHttpSetTimeouts(session.get(), 4000, 5000, 5000, 5000));
    Handle server(WinHttpConnect(session.get(), L"accounts.tapapis.cn", INTERNET_DEFAULT_HTTPS_PORT, 0),
                  WinHttpCloseHandle);
    check(server != nullptr);
    Handle req(WinHttpOpenRequest(server.get(), L"POST", path, nullptr, WINHTTP_NO_REFERER,
                                   WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE), WinHttpCloseHandle);
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    check(req && WinHttpSetOption(req.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)));
    constexpr wchar_t headers[] = L"Content-Type: application/x-www-form-urlencoded\r\nAccept: application/json\r\n";
    const auto count = static_cast<DWORD>(body.size());
    check(WinHttpSendRequest(req.get(), headers, static_cast<DWORD>(-1), body.data(), count, count, 0));
    check(WinHttpReceiveResponse(req.get(), nullptr));
    DWORD status = 0, size = sizeof(status);
    check(WinHttpQueryHeaders(req.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                              WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX));
    // The authorization_pending response is HTTP 400, not a transport error.
    check(status == 200 || status == 400 || status == 401 || status == 429);
    std::string text;
    char buffer[4096];
    for (;;) {
        DWORD read = 0;
        check(WinHttpReadData(req.get(), buffer, sizeof(buffer), &read));
        if (!read) break;
        check(text.size() + read <= 65536);
        text.append(buffer, read);
    }
    Json response = Json::parse(text);
    check(response.at("data").is_object() && response.at("success").is_boolean());
    check(status == 200 || response.at("success") == false);
    return response;
}

TapStatus offline() { return {TapState::Offline, "TapTap 未连接 · RKS 为本地估算", {}}; }
TapStatus failure(const std::string& error) {
    if (error == "invalid_client" || error == "invalid_request")
        return {TapState::Failed, "请检查 RasterBeat 的 TapTap Client ID 及登录配置", {}};
    if (error == "invalid_grant_code" || error == "invalid_grant" || error == "expired_token")
        return {TapState::Failed, "二维码已失效，请重新连接", {}};
    if (error == "access_denied" || error == "authorization_declined")
        return {TapState::Failed, "TapTap 授权已取消", {}};
    return {TapState::Failed, "TapTap 授权失败，请稍后重试", {}};
}
} // namespace

void Profile::setBase(double value) {
    if (validValue(value)) base_ = value;
}

void Profile::record(const std::string& key, double difficulty, double accuracy) {
    if (key.empty() || !validValue(difficulty) || difficulty == 0 ||
        !std::isfinite(accuracy) || accuracy < 0.7 || accuracy > 1.0) return;
    const double ratio = (accuracy * 100.0 - 55.0) / 45.0;
    auto& best = bests_[key];
    best.score = std::max(best.score, difficulty * ratio * ratio);
    if (accuracy == 1.0) best.perfect = std::max(best.perfect, difficulty);
}

double Profile::rating() const noexcept {
    // This is a local estimate, not a reconstruction of someone else's scores:
    // start with 30 baseline slots; replace only the ones beaten in RasterBeat.
    std::array<double, 27> top{};
    std::array<double, 3> perfect{};
    for (const auto& [key, best] : bests_) {
        offer(top, std::max(0.0, best.score - base_));
        offer(perfect, std::max(0.0, best.perfect - base_));
    }
    double gain = std::accumulate(top.begin(), top.end(), 0.0);
    gain = std::accumulate(perfect.begin(), perfect.end(), gain);
    return base_ + gain / 30.0;
}

bool Profile::load(const std::filesystem::path& file) {
    try {
        std::ifstream in(file, std::ios::binary);
        if (!in) return false;
        const Json root = Json::parse(in);
        if (root.at("version") != 1 || !root.at("base").is_number() || !root.at("bests").is_object()) return false;
        const double baseline = root.at("base").get<double>();
        if (!validValue(baseline)) return false;
        decltype(bests_) parsed;
        for (const auto& [key, row] : root.at("bests").items()) {
            if (key.empty() || !row.at("score").is_number() || !row.at("perfect").is_number()) return false;
            Best best{row.at("score").get<double>(), row.at("perfect").get<double>()};
            if (!validValue(best.score) || !validValue(best.perfect) || best.perfect > best.score) return false;
            parsed.emplace(key, best);
        }
        bests_.swap(parsed);
        base_ = baseline;
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

bool Profile::save(const std::filesystem::path& file) const {
    try {
        if (file.filename().empty()) return false;
        Json rows = Json::object();
        for (const auto& [key, best] : bests_)
            rows[key] = {{"score", best.score}, {"perfect", best.perfect}};
        const auto contents = Json{{"version", 1}, {"base", base_}, {"bests", std::move(rows)}}.dump(2);
        if (!file.parent_path().empty()) std::filesystem::create_directories(file.parent_path());
        auto temp = file;
        temp += ".tmp." + std::to_string(GetCurrentProcessId());
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out << contents;
        out.close();
        if (out && MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        std::error_code ec;
        std::filesystem::remove(temp, ec);
    } catch (const std::exception&) {
        return false;
    }
    return false;
}

// One joined worker per active profile. An attempt number invalidates in-flight
// replies on cancel/reconnect, so the UI never waits on a network operation.
struct Profile::Login {
    std::mutex mutex;
    std::condition_variable_any changed;
    std::size_t attempt = 0;
    std::string client;
    TapStatus status = offline();
    std::jthread worker; // destroyed first; requests stop and joins before mutex/condition destruction

    void reset(std::string id, TapStatus next) {
        std::lock_guard lock(mutex);
        ++attempt;
        client = std::move(id);
        status = std::move(next);
        if (!client.empty() && !worker.joinable()) {
            try {
                worker = std::jthread([this](std::stop_token stop) { run(stop); });
            } catch (const std::system_error&) {
                status = {TapState::Failed, "无法启动 TapTap 登录任务", {}};
            }
        }
        changed.notify_all();
    }

    void run(std::stop_token stop) {
        std::unique_lock lock(mutex);
        while (changed.wait(lock, stop, [&] { return status.state == TapState::Requesting; })) {
            if (stop.stop_requested()) break;
            const auto current = attempt;
            const auto id = client;
            lock.unlock();
            TapStatus result;
            try {
                result = authorize(stop, current, id);
            } catch (const std::exception&) {
                result = {TapState::Failed, "TapTap 网络或响应异常，请稍后重试", {}};
            }
            lock.lock();
            if (current == attempt) status = std::move(result);
        }
    }

    // https://developer.taptap.cn/docs/sdk/taptap-login/device-code/
    TapStatus authorize(std::stop_token stop, std::size_t current, const std::string& id) {
        const std::string clientParam = "client_id=" + formEncode(id);
        const auto reply = post(L"/oauth2/v1/device/code", clientParam + "&response_type=device_code&scope=public_profile");
        const auto& data = reply.at("data");
        if (!reply.at("success").get<bool>()) return failure(data.value("error", ""));
        const auto url = data.at("qrcode_url").get<std::string>();
        const auto code = data.at("device_code").get<std::string>();
        const auto ttl = data.at("expires_in").get<long long>();
        const auto interval = data.at("interval").get<long long>();
        if (code.empty() || url.empty() || url.size() > 2000 || url.find('\0') != std::string::npos ||
            ttl < 1 || ttl > 3600 || interval < 1 || interval > ttl) return failure({});
        const auto deadline = Clock::now() + Seconds(ttl);
        auto delay = Seconds(interval);
        const auto params = clientParam + "&grant_type=device_token&secret_type=hmac-sha-1&code=" + formEncode(code);
        std::unique_lock lock(mutex);
        if (current != attempt) return offline();
        status = {TapState::Waiting, "请用 TapTap 手机端扫码并确认授权", url};
        while (!stop.stop_requested()) {
            changed.wait_until(lock, stop, std::min(Clock::now() + delay, deadline), [&] { return current != attempt; });
            if (current != attempt || stop.stop_requested()) return offline();
            if (Clock::now() >= deadline) break;
            lock.unlock();
            const auto token = post(L"/oauth2/v1/token", params);
            const auto& details = token.at("data");
            if (token.at("success").get<bool>()) {
                // No application backend: acknowledge the successful grant, then discard it.
                // Only the developer's backend may consume the grant for user details.
                for (const char* key : {"kid", "mac_key"}) {
                    if (details.at(key).get_ref<const std::string&>().empty()) return failure({});
                }
                return {TapState::Authorized, "TapTap 已授权 · 不同步 Phigros RKS", {}};
            }
            const auto error = details.value("error", "");
            if (error == "slow_down") delay += Seconds(5);
            else if (error != "authorization_pending" && error != "authorization_waiting") return failure(error);
            lock.lock();
            if (current != attempt) return offline();
        }
        return failure("expired_token");
    }
};

void Profile::connectTapTap(const std::string& clientId) {
    std::string id = clientId;
    if (id.empty()) {
        if (const char* configured = std::getenv("RASTERBEAT_TAPTAP_CLIENT_ID")) id = configured;
    }
    if (!login_) login_ = std::make_shared<Login>();
    if (id.empty()) {
        login_->reset({}, {TapState::Failed, "未配置 RasterBeat 的 TapTap Client ID · 可手动设置 RKS", {}});
    } else if (id.size() > 256 || id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._~") != std::string::npos) {
        login_->reset({}, failure("invalid_client"));
    } else {
        login_->reset(std::move(id), {TapState::Requesting, "正在获取 TapTap 授权二维码…", {}});
    }
}

TapStatus Profile::tapStatus() const {
    if (!login_) return offline();
    std::lock_guard lock(login_->mutex);
    return login_->status;
}

void Profile::disconnectTapTap() {
    if (login_) login_->reset({}, offline());
}

} // namespace rb::community
