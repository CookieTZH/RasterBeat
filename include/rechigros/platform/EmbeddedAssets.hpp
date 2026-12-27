#pragma once

#include <filesystem>
#include <string_view>

namespace rechigros::platform {

// Extracts the asset archive embedded in the Windows executable into a per-user, versioned
// directory and returns the `assets` root inside it. Returns an empty path on other platforms
// or when the archive cannot be decoded. The result is cached across launches.
[[nodiscard]] std::filesystem::path unpackEmbeddedAssets(std::string_view version);

// True when `directory` contains the files every install needs before it can draw a frame.
[[nodiscard]] bool assetsLookComplete(const std::filesystem::path& directory);

} // namespace rechigros::platform
