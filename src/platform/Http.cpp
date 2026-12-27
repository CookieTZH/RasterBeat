#include "rechigros/platform/Http.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <functional>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <system_error>

#if defined(_WIN32)
# include <windows.h>
# include <winhttp.h>
#else
# include <sys/wait.h>
# include <unistd.h>
#endif

namespace rechigros::platform {
namespace {

bool httpScheme(std::string_view url, bool& secure, std::string& host, std::string& path) {
  std::string_view remainder;
  if (url.rfind("https://", 0) == 0) {
    secure = true;
    remainder = url.substr(8);
  } else if (url.rfind("http://", 0) == 0) {
    secure = false;
    remainder = url.substr(7);
  } else {
    return false;
  }
  const std::size_t slash = remainder.find('/');
  const std::string_view authority =
      slash == std::string_view::npos ? remainder : remainder.substr(0, slash);
  if (authority.empty()) return false;
  host.assign(authority.begin(), authority.end());
  path = slash == std::string_view::npos ? "/" : std::string(remainder.substr(slash));
  // Strip a trailing default port; WinHttpConnect takes the port separately.
  if (!host.empty() && host.front() != '[') {
    const std::size_t colon = host.rfind(':');
    if (colon != std::string::npos && host.find(':') == colon) host.erase(colon);
  }
  return !host.empty();
}

// Keeps a URL or path as one shell word on the curl fallback. The URLs come from the
// community service rather than the user, but a quote in a returned download link must not
// turn into a shell separator.
std::string shellQuote(std::string_view value) {
  std::string result(1, '\'');
  for (const char character : value) {
    if (character == '\'') {
      result += "'\\''";
    } else {
      result += character;
    }
  }
  result += '\'';
  return result;
}

#if defined(_WIN32)

std::wstring widen(std::string_view text) {
  if (text.empty()) return {};
  const int needed = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
      nullptr, 0);
  if (needed <= 0) return {};
  std::wstring result(static_cast<std::size_t>(needed), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), needed);
  return result;
}

std::string lastError(const char* action, DWORD code) {
  return std::string(action) + " failed (WinHTTP error " + std::to_string(code) + ")";
}

struct InternetHandle {
  HINTERNET value{};
  InternetHandle() = default;
  explicit InternetHandle(HINTERNET handle) : value(handle) {}
  ~InternetHandle() {
    if (value != nullptr) WinHttpCloseHandle(value);
  }
  InternetHandle(const InternetHandle&) = delete;
  InternetHandle& operator=(const InternetHandle&) = delete;
};

struct HttpRequest {
  InternetHandle session;
  InternetHandle connection;
  InternetHandle request;
};

bool openRequest(std::string_view url, bool download, HttpRequest& out, std::string& error) {
  bool secure = false;
  std::string host;
  std::string path;
  if (!httpScheme(url, secure, host, path)) {
    error = "只支持 http/https 地址";
    return false;
  }
  out.session.value = WinHttpOpen(L"ReChigros/1.0 (online chart browser)",
      WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (out.session.value == nullptr) {
    error = lastError("WinHttpOpen", GetLastError());
    return false;
  }
  WinHttpSetTimeouts(out.session.value, 10000, 10000, 30000, 60000);
  if (secure) {
    DWORD protocols = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2;
    WinHttpSetOption(out.session.value, WINHTTP_OPTION_SECURE_PROTOCOLS, &protocols,
        sizeof(protocols));
  }
  const std::wstring wideHost = widen(host);
  out.connection.value = WinHttpConnect(out.session.value, wideHost.c_str(),
      secure ? INTERNET_DEFAULT_HTTPS_PORT : INTERNET_DEFAULT_HTTP_PORT, 0);
  if (out.connection.value == nullptr) {
    error = lastError("WinHttpConnect", GetLastError());
    return false;
  }
  const std::wstring widePath = widen(path);
  out.request.value = WinHttpOpenRequest(out.connection.value, L"GET", widePath.c_str(), nullptr,
      WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
  if (out.request.value == nullptr) {
    error = lastError("WinHttpOpenRequest", GetLastError());
    return false;
  }
  DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
  WinHttpSetOption(out.request.value, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
  const wchar_t* headers = download ? L"Accept: */*\r\n" : L"Accept: application/json\r\n";
  if (!WinHttpAddRequestHeaders(out.request.value, headers, static_cast<DWORD>(-1),
          WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE)) {
    error = lastError("WinHttpAddRequestHeaders", GetLastError());
    return false;
  }
  if (!WinHttpSendRequest(out.request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
          WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
    error = lastError("WinHttpSendRequest", GetLastError());
    return false;
  }
  if (!WinHttpReceiveResponse(out.request.value, nullptr)) {
    error = lastError("WinHttpReceiveResponse", GetLastError());
    return false;
  }
  return true;
}

bool readResponse(const HttpRequest& request, std::string& error,
    const std::function<bool(const char*, std::size_t)>& sink, std::uint64_t* total = nullptr) {
  std::array<char, 64 * 1024> buffer{};
  std::uint64_t received = 0;
  for (;;) {
    DWORD available = 0;
    if (!WinHttpQueryDataAvailable(request.request.value, &available)) {
      error = lastError("WinHttpQueryDataAvailable", GetLastError());
      return false;
    }
    if (available == 0) break;
    while (available > 0) {
      DWORD wanted = std::min<DWORD>(available, static_cast<DWORD>(buffer.size()));
      DWORD read = 0;
      if (!WinHttpReadData(request.request.value, buffer.data(), wanted, &read)) {
        error = lastError("WinHttpReadData", GetLastError());
        return false;
      }
      if (read == 0) break;
      if (!sink(buffer.data(), read)) {
        error = "无法写入下载文件";
        return false;
      }
      received += read;
      available -= read;
    }
  }
  if (total != nullptr) *total = received;
  return true;
}

#endif

} // namespace

HttpResult httpGet(std::string_view url) {
  HttpResult result;
#if defined(_WIN32)
  HttpRequest request;
  if (!openRequest(url, false, request, result.error)) return result;
  DWORD status = 0;
  DWORD statusSize = sizeof(status);
  if (!WinHttpQueryHeaders(request.request.value,
          WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
          &status, &statusSize, WINHTTP_NO_HEADER_INDEX)) {
    result.error = lastError("WinHttpQueryHeaders", GetLastError());
    return result;
  }
  result.status = static_cast<long>(status);
  if (!readResponse(request, result.error,
          [&result](const char* data, std::size_t size) {
            result.body.append(data, size);
            return true;
          })) {
    return result;
  }
#else
  bool secure = false;
  std::string host;
  std::string path;
  if (!httpScheme(url, secure, host, path)) {
    result.error = "只支持 http/https 地址";
    return result;
  }
  const std::string command =
      "curl -fsSL --max-time 90 " + shellQuote(url) + " 2>/dev/null";
  FILE* pipe = popen(command.c_str(), "r");
  if (pipe == nullptr) {
    result.error = "无法启动 curl";
    return result;
  }
  std::array<char, 16 * 1024> buffer{};
  std::size_t count = 0;
  while ((count = std::fread(buffer.data(), 1, buffer.size(), pipe)) > 0) {
    result.body.append(buffer.data(), count);
  }
  const int status = pclose(pipe);
  if (status != 0) {
    result.error = "网络请求失败（请检查网络或安装 curl）";
    result.status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    return result;
  }
  result.status = 200;
#endif
  if (result.status < 200 || result.status >= 300) {
    result.error = "服务器返回 HTTP " + std::to_string(result.status);
    result.ok = false;
    return result;
  }
  result.ok = true;
  return result;
}

bool httpDownload(std::string_view url, const std::filesystem::path& destination,
    std::string& error) {
  std::error_code filesystemError;
  if (!destination.parent_path().empty()) {
    std::filesystem::create_directories(destination.parent_path(), filesystemError);
    if (filesystemError) {
      error = "无法创建下载目录";
      return false;
    }
  }
  const std::filesystem::path temporary = destination.string() + ".part";
#if defined(_WIN32)
  HttpRequest request;
  if (!openRequest(url, true, request, error)) return false;
  DWORD status = 0;
  DWORD statusSize = sizeof(status);
  if (!WinHttpQueryHeaders(request.request.value,
          WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
          &status, &statusSize, WINHTTP_NO_HEADER_INDEX)) {
    error = lastError("WinHttpQueryHeaders", GetLastError());
    return false;
  }
  if (status < 200 || status >= 300) {
    error = "下载失败：服务器返回 HTTP " + std::to_string(status);
    return false;
  }
  std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
  if (!file) {
    error = "无法创建下载文件";
    return false;
  }
  if (!readResponse(request, error, [&file](const char* data, std::size_t size) {
        file.write(data, static_cast<std::streamsize>(size));
        return static_cast<bool>(file);
      })) {
    file.close();
    std::filesystem::remove(temporary, filesystemError);
    return false;
  }
  file.close();
#else
  const std::string command = "curl -fsSL --max-time 300 -o " + shellQuote(temporary.string())
      + " " + shellQuote(url) + " 2>/dev/null";
  const int status = std::system(command.c_str());
  if (status != 0) {
    error = "下载失败（请检查网络或安装 curl）";
    std::filesystem::remove(temporary, filesystemError);
    return false;
  }
#endif
  std::filesystem::rename(temporary, destination, filesystemError);
  if (filesystemError) {
    std::error_code ignored;
    std::filesystem::copy_file(temporary, destination,
        std::filesystem::copy_options::overwrite_existing, ignored);
    std::filesystem::remove(temporary, filesystemError);
  }
  return true;
}

} // namespace rechigros::platform
