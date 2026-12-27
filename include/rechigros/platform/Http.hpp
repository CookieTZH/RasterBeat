#pragma once

#include <filesystem>
#include <string>
#include <string_view>

// Minimal GET/download helpers used by the online chart browser. The implementation uses
// WinHTTP on Windows and the system curl command elsewhere, so no extra library is needed.
namespace rechigros::platform {

struct HttpResult {
  bool ok{};
  long status{};
  std::string body;
  std::string error;
};

[[nodiscard]] HttpResult httpGet(std::string_view url);

// Downloads to a temporary sibling first and replaces the destination only after a complete
// response, so an interrupted transfer never leaves a package that looks installable.
[[nodiscard]] bool httpDownload(std::string_view url, const std::filesystem::path& destination,
    std::string& error);

} // namespace rechigros::platform
