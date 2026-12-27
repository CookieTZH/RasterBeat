#include "rechigros/platform/EmbeddedAssets.hpp"

#include <system_error>

namespace rechigros::platform {

bool assetsLookComplete(const std::filesystem::path& directory) {
  std::error_code error;
  return std::filesystem::is_regular_file(directory / "res/respack.json", error)
      && !error
      && std::filesystem::is_regular_file(directory / "app/icon.png", error) && !error;
}

#if !defined(_WIN32)
std::filesystem::path unpackEmbeddedAssets(std::string_view) { return {}; }
#endif

} // namespace rechigros::platform

#if defined(_WIN32)
# ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
# endif
# ifndef NOMINMAX
#  define NOMINMAX
# endif
# include <windows.h>

# include <miniz.h>

# include <cstdint>
# include <fstream>
# include <string>
# include <system_error>

namespace rechigros::platform {
namespace {

constexpr int kEmbeddedAssetsResource = 101;

struct StreamSink {
  std::ofstream* output{};
};

std::size_t writeChunk(void* opaque, mz_uint64, const void* data, std::size_t size) {
  auto* sink = static_cast<StreamSink*>(opaque);
  if (sink == nullptr || sink->output == nullptr) return 0;
  sink->output->write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
  return sink->output->good() ? size : 0;
}

std::filesystem::path localAppDataDirectory() {
  wchar_t buffer[32768];
  const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer,
      static_cast<DWORD>(std::size(buffer)));
  if (length > 0 && length < std::size(buffer)) return std::filesystem::path(buffer);
  std::error_code error;
  const auto temp = std::filesystem::temp_directory_path(error);
  return error ? std::filesystem::path(L".") : temp;
}

bool archivePathIsSafe(std::string_view name) {
  if (name.empty() || name.front() == '/' || name.front() == '\\') return false;
  if (name.find(':') != std::string_view::npos) return false;
  const auto componentUnsafe = [](std::string_view component) {
    return component == ".." || component == ".";
  };
  std::size_t start = 0;
  while (start <= name.size()) {
    const auto end = name.find_first_of("/\\", start);
    const auto component = name.substr(start, end == std::string_view::npos ? name.size() - start
        : end - start);
    if (componentUnsafe(component)) return false;
    if (end == std::string_view::npos) break;
    start = end + 1;
  }
  return true;
}

std::filesystem::path utf8Path(std::string_view text) {
  std::u8string bytes;
  bytes.reserve(text.size());
  for (const char character : text) bytes.push_back(static_cast<char8_t>(character));
  return std::filesystem::path(bytes);
}

} // namespace

std::filesystem::path unpackEmbeddedAssets(std::string_view version) {
  HMODULE module = GetModuleHandleW(nullptr);
  const HRSRC info = FindResourceW(module, MAKEINTRESOURCEW(kEmbeddedAssetsResource), RT_RCDATA);
  if (info == nullptr) return {};
  const DWORD byteCount = SizeofResource(module, info);
  HGLOBAL resource = LoadResource(module, info);
  if (resource == nullptr || byteCount == 0) return {};
  const void* bytes = LockResource(resource);
  if (bytes == nullptr) return {};

  const std::filesystem::path runtimeRoot = localAppDataDirectory() / L"RasterBeat"
      / ("assets-" + std::string(version));
  const std::filesystem::path assetsDirectory = runtimeRoot / L"assets";
  std::error_code error;
  if (assetsLookComplete(assetsDirectory)
      && std::filesystem::is_regular_file(runtimeRoot / L".complete", error) && !error) {
    return assetsDirectory;
  }

  std::filesystem::remove_all(runtimeRoot, error);
  error.clear();
  std::filesystem::create_directories(runtimeRoot, error);
  if (error) return {};

  mz_zip_archive archive{};
  if (!mz_zip_reader_init_mem(&archive, bytes, byteCount, 0)) return {};

  bool ok = true;
  const mz_uint fileCount = mz_zip_reader_get_num_files(&archive);
  for (mz_uint index = 0; index < fileCount && ok; ++index) {
    mz_zip_archive_file_stat state{};
    if (!mz_zip_reader_file_stat(&archive, index, &state)) {
      ok = false;
      break;
    }
    if (state.m_is_directory) continue;
    const std::string name(state.m_filename);
    if (!archivePathIsSafe(name)) {
      ok = false;
      break;
    }
    std::filesystem::path target = runtimeRoot / utf8Path(name);
    std::filesystem::create_directories(target.parent_path(), error);
    if (error) {
      ok = false;
      break;
    }
    std::ofstream output(target, std::ios::binary | std::ios::trunc);
    if (!output) {
      ok = false;
      break;
    }
    StreamSink sink{&output};
    if (!mz_zip_reader_extract_to_callback(&archive, index, writeChunk, &sink, 0)) {
      output.close();
      std::filesystem::remove(target, error);
      ok = false;
      break;
    }
    output.close();
    if (!output) {
      ok = false;
      break;
    }
  }
  mz_zip_reader_end(&archive);
  if (!ok || !assetsLookComplete(assetsDirectory)) {
    std::filesystem::remove_all(runtimeRoot, error);
    return {};
  }

  {
    std::ofstream marker(runtimeRoot / L".complete", std::ios::binary | std::ios::trunc);
    marker << "ok\n";
  }
  return assetsDirectory;
}

} // namespace rechigros::platform
#endif
