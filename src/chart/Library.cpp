#include "chart/Library.hpp"

#include "chart/Chart.hpp"

// Only the mz_* zip reader API is used here; skip miniz's zlib-compatible
// aliases (they would add a pile of unused static inline functions).
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#include "miniz.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

namespace rb {
namespace {

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// small text / path helpers
// ---------------------------------------------------------------------------

std::string pathToUtf8(const fs::path& path) {
    const auto u8 = path.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

fs::path utf8ToPath(const std::string& text) {
    return fs::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
}

std::string lowerAscii(std::string text) {
    for (char& ch : text) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return text;
}

std::string trim(std::string_view input) {
    std::size_t begin = 0;
    std::size_t end = input.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(input[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(input[end - 1])) != 0) --end;
    return std::string(input.substr(begin, end - begin));
}

bool endsWith(std::string_view text, std::string_view suffix) {
    return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

const std::vector<std::string>& audioExtPriority() {
    static const std::vector<std::string> exts{".ogg", ".mp3", ".wav", ".flac"};
    return exts;
}

const std::vector<std::string>& imageExtPriority() {
    static const std::vector<std::string> exts{".png", ".jpg", ".jpeg", ".bmp", ".gif"};
    return exts;
}

// JSON files that are known to hold something other than a chart. They are
// ignored when picking the main chart, but can still be selected explicitly
// through info's chart hint.
bool isIgnoredJsonName(const std::string& lowerName) {
    static const char* ignored[] = {"extra.json", "info.json", "meta.json", "manifest.json", "settings.json",
        "config.json", "package.json", "version.json", "chartlist.json"};
    for (const char* name : ignored)
        if (lowerName == name) return true;
    return false;
}

bool samePath(const fs::path& a, const fs::path& b) {
    if (a.empty() || b.empty()) return a.empty() && b.empty();
    std::error_code ec;
    if (fs::exists(a, ec) && fs::exists(b, ec)) {
        std::error_code eqEc;
        if (fs::equivalent(a, b, eqEc) && !eqEc) return true;
    }
    return a.lexically_normal() == b.lexically_normal();
}

// ---------------------------------------------------------------------------
// audio duration probing (header only; never decodes the audio)
// ---------------------------------------------------------------------------

std::uint32_t le32(const unsigned char* p) {
    return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint64_t le64(const unsigned char* p) {
    return static_cast<std::uint64_t>(le32(p)) | (static_cast<std::uint64_t>(le32(p + 4)) << 32);
}

std::uint32_t be32(const unsigned char* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) | static_cast<std::uint32_t>(p[3]);
}

bool readRange(const fs::path& path, std::uint64_t offset, std::size_t length, std::vector<unsigned char>& out) {
    out.clear();
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    in.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!in) return false;
    out.resize(length);
    in.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(length));
    out.resize(static_cast<std::size_t>(in.gcount()));
    return !out.empty();
}

double probeWav(const fs::path& path, std::uint64_t fileSize) {
    std::vector<unsigned char> buf;
    if (!readRange(path, 0, 65536, buf) || buf.size() < 12) return 0.0;
    if (std::memcmp(buf.data(), "RIFF", 4) != 0 || std::memcmp(buf.data() + 8, "WAVE", 4) != 0) return 0.0;
    std::uint32_t byteRate = 0;
    std::uint64_t dataSize = 0;
    std::size_t pos = 12;
    while (pos + 8 <= buf.size()) {
        const unsigned char* chunk = buf.data() + pos;
        const std::uint32_t chunkSize = le32(chunk + 4);
        if (std::memcmp(chunk, "fmt ", 4) == 0 && pos + 8 + 16 <= buf.size()) {
            byteRate = le32(chunk + 8 + 8);
        } else if (std::memcmp(chunk, "data", 4) == 0) {
            dataSize = chunkSize;
            if (dataSize == 0 || dataSize == 0xFFFFFFFFull || pos + 8 + dataSize > fileSize) {
                dataSize = fileSize > pos + 8 ? fileSize - (pos + 8) : 0;
            }
            break;
        }
        const std::size_t advance = 8 + static_cast<std::size_t>(chunkSize) + (chunkSize & 1u);
        if (advance > buf.size() || pos + advance <= pos) break;
        pos += advance;
    }
    if (byteRate == 0 || dataSize == 0) return 0.0;
    return static_cast<double>(dataSize) / static_cast<double>(byteRate);
}

double probeFlac(const fs::path& path) {
    std::vector<unsigned char> buf;
    if (!readRange(path, 0, 65536, buf) || buf.size() < 42) return 0.0;
    if (std::memcmp(buf.data(), "fLaC", 4) != 0) return 0.0;
    const unsigned char* block = buf.data() + 4;
    if ((block[0] & 0x7F) != 0) return 0.0; // STREAMINFO is always the first block
    const std::size_t length = (static_cast<std::size_t>(block[1]) << 16) |
                               (static_cast<std::size_t>(block[2]) << 8) | static_cast<std::size_t>(block[3]);
    if (length < 34 || 8 + 34 > buf.size()) return 0.0;
    const unsigned char* s = buf.data() + 8;
    const std::uint64_t sampleRate = (static_cast<std::uint64_t>(s[10]) << 12) |
                                     (static_cast<std::uint64_t>(s[11]) << 4) | (static_cast<std::uint64_t>(s[12]) >> 4);
    const std::uint64_t totalSamples = (static_cast<std::uint64_t>(s[13] & 0x0F) << 32) |
                                       (static_cast<std::uint64_t>(s[14]) << 24) |
                                       (static_cast<std::uint64_t>(s[15]) << 16) |
                                       (static_cast<std::uint64_t>(s[16]) << 8) | static_cast<std::uint64_t>(s[17]);
    if (sampleRate == 0 || totalSamples == 0) return 0.0;
    return static_cast<double>(totalSamples) / static_cast<double>(sampleRate);
}

double probeOgg(const fs::path& path, std::uint64_t fileSize) {
    std::vector<unsigned char> head;
    if (!readRange(path, 0, 65536, head) || head.size() < 32) return 0.0;
    if (std::memcmp(head.data(), "OggS", 4) != 0) return 0.0;
    const std::size_t segments = head[26];
    if (head.size() < 27 + segments + 16) return 0.0;
    const std::size_t body = 27 + segments;
    // Vorbis identification packet: 0x01 "vorbis" version(4) channels(1) rate(4) ...
    if (head[body] != 0x01 || std::memcmp(head.data() + body + 1, "vorbis", 6) != 0) return 0.0;
    const double sampleRate = static_cast<double>(le32(head.data() + body + 12));
    if (!(sampleRate > 0.0)) return 0.0;
    const std::uint64_t tailLen = std::min<std::uint64_t>(fileSize, 131072);
    std::vector<unsigned char> tail;
    if (!readRange(path, fileSize - tailLen, static_cast<std::size_t>(tailLen), tail) || tail.size() < 28) return 0.0;
    // Walk backwards to the last Ogg page and read its granule position.
    // The loop includes the very last possible header position
    // (tail.size() - 27) instead of stopping one byte early.
    for (std::size_t i = tail.size() - 27;; --i) {
        if (i + 27 <= tail.size() && tail[i] == 'O' && tail[i + 1] == 'g' && tail[i + 2] == 'g' &&
            tail[i + 3] == 'S' && tail[i + 4] == 0) {
            const std::uint64_t granule = le64(tail.data() + i + 6);
            if (granule != 0xFFFFFFFFFFFFFFFFull && granule != 0) {
                const double duration = static_cast<double>(granule) / sampleRate;
                if (duration > 0.0 && duration < 1.0e7) return duration;
            }
        }
        if (i == 0) break;
    }
    return 0.0;
}

double probeMp3(const fs::path& path, std::uint64_t fileSize) {
    std::vector<unsigned char> buf;
    if (!readRange(path, 0, 131072, buf) || buf.size() < 4) return 0.0;
    std::size_t pos = 0;
    std::uint64_t fileBase = 0; // file offset that buf[0] corresponds to
    if (buf.size() >= 10 && std::memcmp(buf.data(), "ID3", 3) == 0) {
        const std::size_t tagSize = (static_cast<std::size_t>(buf[6] & 0x7F) << 21) |
                                    (static_cast<std::size_t>(buf[7] & 0x7F) << 14) |
                                    (static_cast<std::size_t>(buf[8] & 0x7F) << 7) |
                                    static_cast<std::size_t>(buf[9] & 0x7F);
        // ID3v2.4 may append a 10-byte footer (header flag 0x10); the size field
        // itself covers only the tag body. Use 64-bit math so a corrupt tag
        // cannot overflow, and bail out when the tag does not fit in the file.
        const bool hasFooter = buf[3] == 4 && (buf[5] & 0x10) != 0;
        const std::uint64_t tagEnd = 10ull + static_cast<std::uint64_t>(tagSize) + (hasFooter ? 10ull : 0ull);
        if (tagEnd >= fileSize) return 0.0;
        if (tagEnd + 4ull > buf.size()) {
            // Embedded cover art can push the first audio frame past the initial
            // read window: re-read starting at the first frame and remember the
            // base offset, so frame scanning and byte-rate fallback stay correct.
            if (!readRange(path, tagEnd, 131072, buf) || buf.size() < 4) return 0.0;
            fileBase = tagEnd;
            pos = 0;
        } else {
            pos = static_cast<std::size_t>(tagEnd);
        }
    }
    static const int kBitrates[2][16] = {
        {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0},
        {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0}};
    static const int kRates[4] = {44100, 48000, 32000, 0};
    while (pos + 4 <= buf.size()) {
        if (buf[pos] == 0xFF && (buf[pos + 1] & 0xE0) == 0xE0) {
            const unsigned char b1 = buf[pos + 1];
            const unsigned char b2 = buf[pos + 2];
            const unsigned char b3 = buf[pos + 3];
            const int verBits = (b1 >> 3) & 3; // 3 = MPEG1, 2 = MPEG2, 0 = MPEG2.5
            const int layerBits = (b1 >> 1) & 3;
            const int bitrateIdx = (b2 >> 4) & 0xF;
            const int rateIdx = (b2 >> 2) & 3;
            const int channelMode = (b3 >> 6) & 3;
            if (verBits != 1 && layerBits == 1 && bitrateIdx > 0 && bitrateIdx < 15 && rateIdx < 3) {
                const bool mpeg1 = verBits == 3;
                const int bitrate = kBitrates[mpeg1 ? 0 : 1][bitrateIdx] * 1000;
                const int sampleRate = kRates[rateIdx] / (mpeg1 ? 1 : (verBits == 2 ? 2 : 4));
                const int samplesPerFrame = mpeg1 ? 1152 : 576;
                if (bitrate > 0 && sampleRate > 0) {
                    const std::size_t sideInfo = mpeg1 ? (channelMode == 3 ? 17u : 32u) : (channelMode == 3 ? 9u : 17u);
                    const std::size_t xingPos = pos + 4 + sideInfo;
                    if (xingPos + 12 <= buf.size() &&
                        (std::memcmp(buf.data() + xingPos, "Xing", 4) == 0 ||
                            std::memcmp(buf.data() + xingPos, "Info", 4) == 0)) {
                        const std::uint32_t flags = be32(buf.data() + xingPos + 4);
                        if ((flags & 1u) != 0) {
                            const std::uint32_t frames = be32(buf.data() + xingPos + 8);
                            if (frames > 0) return static_cast<double>(frames) * samplesPerFrame / sampleRate;
                        }
                    }
                    const std::uint64_t audioStart = fileBase + static_cast<std::uint64_t>(pos);
                    const std::uint64_t audioBytes = fileSize > audioStart ? fileSize - audioStart : 0;
                    return static_cast<double>(audioBytes) * 8.0 / static_cast<double>(bitrate);
                }
            }
        }
        ++pos;
    }
    return 0.0;
}

// Lightweight audio duration probe for the supported backends. Returns 0 when
// the header cannot be understood; the caller then falls back to chart length.
double probeAudioDuration(const fs::path& path) {
    std::error_code ec;
    const std::uint64_t fileSize = fs::file_size(path, ec);
    if (ec || fileSize == 0) return 0.0;
    const std::string ext = lowerAscii(pathToUtf8(path.extension()));
    double duration = 0.0;
    if (ext == ".wav")
        duration = probeWav(path, fileSize);
    else if (ext == ".flac")
        duration = probeFlac(path);
    else if (ext == ".ogg")
        duration = probeOgg(path, fileSize);
    else if (ext == ".mp3")
        duration = probeMp3(path, fileSize);
    if (!std::isfinite(duration) || duration < 0.05 || duration > 1.0e7) return 0.0;
    return duration;
}

// ---------------------------------------------------------------------------
// package discovery helpers
// ---------------------------------------------------------------------------

bool isPackageCandidate(const fs::path& dir) {
    std::error_code ec;
    for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
         it.increment(ec)) {
        std::error_code sec;
        const auto status = it->symlink_status(sec);
        if (sec || fs::is_symlink(status) || !fs::is_regular_file(status)) continue;
        const std::string lower = lowerAscii(pathToUtf8(it->path().filename()));
        if (lower == "info.txt" || lower == "info.yml" || lower == "info.yaml") return true;
        if (endsWith(lower, ".json")) return true;
    }
    return false;
}

// Pushes candidate package dirs (dirs that contain info or JSON), parents
// before children, skipping hidden dirs, __MACOSX and symlinks.
void collectCandidateDirs(const fs::path& dir, std::vector<fs::path>& out, int depth) {
    if (depth > 8) return;
    if (isPackageCandidate(dir)) out.push_back(dir);
    std::error_code ec;
    std::vector<fs::path> subdirs;
    for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
         it.increment(ec)) {
        const auto& path = it->path();
        std::error_code sec;
        const auto status = it->symlink_status(sec);
        if (sec || fs::is_symlink(status) || !fs::is_directory(status)) continue;
        const std::string name = pathToUtf8(path.filename());
        if (name.empty() || name[0] == '.' || name == "__MACOSX") continue;
        subdirs.push_back(path);
    }
    std::sort(subdirs.begin(), subdirs.end(),
        [](const fs::path& a, const fs::path& b) { return pathToUtf8(a.filename()) < pathToUtf8(b.filename()); });
    for (const auto& sub : subdirs) collectCandidateDirs(sub, out, depth + 1);
}

// Relative, traversal-free hint ("cover.png", "audio/song.ogg"); rejects
// absolute paths, drive letters, ".." components and control characters.
bool isSafeRelativeHint(const std::string& hint) {
    if (hint.empty()) return false;
    if (hint[0] == '/' || hint[0] == '\\') return false;
    if (hint.size() >= 2 && hint[1] == ':') return false;
    std::string component;
    for (std::size_t i = 0; i <= hint.size(); ++i) {
        const char ch = i < hint.size() ? hint[i] : '/';
        if (ch == '/' || ch == '\\') {
            if (component == "..") return false;
            component.clear();
        } else {
            if (static_cast<unsigned char>(ch) < 0x20 || ch == 0x7F) return false;
            component.push_back(ch);
        }
    }
    return true;
}

// Resolves an info/META hint (audio, image, chart) against a package dir.
// Only files inside the package directory are accepted; known extensions are
// required (a missing extension is tried with each candidate extension).
fs::path resolveHintFile(const fs::path& dir, const std::string& rawHint, const std::vector<std::string>& exts) {
    std::string hint = trim(rawHint);
    if (hint.size() >= 2 && ((hint.front() == '"' && hint.back() == '"') || (hint.front() == '\'' && hint.back() == '\'')))
        hint = trim(hint.substr(1, hint.size() - 2));
    if (!isSafeRelativeHint(hint)) return {};
    auto matchesExt = [&](const fs::path& path) {
        const std::string ext = lowerAscii(pathToUtf8(path.extension()));
        for (const auto& wanted : exts)
            if (ext == wanted) return true;
        return false;
    };
    auto tryFile = [&](const std::string& relative) -> fs::path {
        std::error_code ec;
        const fs::path candidate = dir / utf8ToPath(relative);
        const auto status = fs::symlink_status(candidate, ec);
        if (ec || fs::is_symlink(status) || !fs::is_regular_file(status)) return {};
        return candidate;
    };
    const fs::path direct = tryFile(hint);
    if (!direct.empty() && matchesExt(direct)) return direct;
    if (!matchesExt(utf8ToPath(hint))) {
        for (const auto& ext : exts) {
            const fs::path candidate = tryFile(hint + ext);
            if (!candidate.empty()) return candidate;
        }
    }
    return {};
}

fs::path findFirstByExtension(const std::map<std::string, fs::path>& files, const std::vector<std::string>& exts) {
    for (const auto& ext : exts) {
        for (const auto& [lowerName, path] : files) {
            if (endsWith(lowerName, ext)) return path;
        }
    }
    return {};
}

// ---------------------------------------------------------------------------
// building an entry from a package directory
// ---------------------------------------------------------------------------

struct PackageProbe {
    bool ok = false;
    std::string error;
    LibraryEntry entry;
};

bool readTextFile(const fs::path& path, std::uint64_t maxBytes, std::string& out) {
    out.clear();
    std::error_code ec;
    const std::uint64_t size = fs::file_size(path, ec);
    if (ec || size > maxBytes) return false;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.resize(static_cast<std::size_t>(size));
    if (size > 0) {
        in.read(out.data(), static_cast<std::streamsize>(size));
        if (static_cast<std::uint64_t>(in.gcount()) != size) return false;
    }
    return true;
}

std::string entryId(const fs::path& dir, const fs::path& rootBase, const std::string& prefix,
    const std::string& dirName) {
    const fs::path relative = dir.lexically_relative(rootBase);
    std::string relText;
    const auto u8 = relative.generic_u8string();
    relText.assign(reinterpret_cast<const char*>(u8.data()), u8.size());
    if (relText.empty() || relText == "." || relText.rfind("..", 0) == 0) relText = dirName.empty() ? "chart" : dirName;
    return prefix + ":" + relText;
}

PackageProbe buildEntryFromDir(const fs::path& dir, const fs::path& rootBase, const std::string& prefix, bool readOnly,
    const LibraryLimits& limits) {
    PackageProbe probe;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) {
        probe.error = "谱面目录不存在或不可访问：" + pathToUtf8(dir);
        return probe;
    }

    // Regular files directly inside the package directory, keyed by lower-case name.
    std::map<std::string, fs::path> files;
    for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
         it.increment(ec)) {
        std::error_code sec;
        const auto status = it->symlink_status(sec);
        if (sec || fs::is_symlink(status) || !fs::is_regular_file(status)) continue;
        const std::string lower = lowerAscii(pathToUtf8(it->path().filename()));
        if (lower.empty()) continue;
        files.emplace(lower, it->path()); // emplace keeps the first (alphabetical) match
    }

    // info.txt / info.yml (same key:value syntax).
    ChartMetadata infoMeta;
    for (const char* infoName : {"info.txt", "info.yml", "info.yaml"}) {
        const auto found = files.find(infoName);
        if (found == files.end()) continue;
        std::string text;
        if (readTextFile(found->second, 4ull * 1024ull * 1024ull, text)) infoMeta = parseInfoText(text);
        break;
    }

    // Main chart selection: info chart hint -> chart.json / Chart.json ->
    // first parseable chart JSON (extra.json and friends are skipped).
    std::vector<fs::path> candidates;
    auto addCandidate = [&](const fs::path& path) {
        if (path.empty()) return;
        for (const auto& existing : candidates)
            if (existing == path) return;
        candidates.push_back(path);
    };
    if (!infoMeta.chartHint.empty()) addCandidate(resolveHintFile(dir, infoMeta.chartHint, {".json"}));
    const auto chartJson = files.find("chart.json");
    if (chartJson != files.end()) addCandidate(chartJson->second);
    bool hasIgnoredJson = false;
    for (const auto& [lowerName, path] : files) {
        if (!endsWith(lowerName, ".json")) continue;
        if (lowerName == "chart.json") continue;
        if (isIgnoredJsonName(lowerName)) {
            hasIgnoredJson = true;
            continue;
        }
        addCandidate(path);
    }

    const std::uint64_t chartReadLimit = std::max<std::uint64_t>(64ull * 1024ull * 1024ull, limits.maxFileBytes);
    bool tried = false;
    std::string firstError;
    fs::path chosenChart;
    Chart chart;
    for (const auto& candidate : candidates) {
        std::error_code sizeEc;
        const std::uint64_t size = fs::file_size(candidate, sizeEc);
        tried = true;
        if (sizeEc || size > chartReadLimit) {
            if (firstError.empty()) firstError = "谱面文件过大或无法读取：" + pathToUtf8(candidate.filename());
            continue;
        }
        ChartLoadResult loaded = loadChartFile(candidate);
        if (loaded.ok) {
            chart = std::move(loaded.chart);
            chosenChart = candidate;
            break;
        }
        if (firstError.empty()) firstError = loaded.error;
    }
    if (chosenChart.empty()) {
        if (!tried) {
            probe.error = hasIgnoredJson ? "未找到谱面 JSON 文件（已忽略 extra.json 等非谱面 JSON）" : "未找到谱面 JSON 文件（缺少 chart.json 等）";
        } else {
            probe.error = "谱面解析失败：" + firstError;
        }
        return probe;
    }

    // Metadata: chart's own fields first (RPE META / official roots), then info,
    // then the directory name as a last resort for the title.
    ChartMetadata meta = chart.meta;
    mergeMissingMetadata(meta, infoMeta);
    std::string dirName = pathToUtf8(dir.filename());
    if (dirName.empty()) dirName = pathToUtf8(dir.parent_path().filename());
    if (meta.title.empty()) meta.title = dirName;

    // Audio: chart hint, info hint, then extension priority (.ogg/.mp3/.wav/.flac).
    fs::path audioPath;
    for (const std::string& hint : {chart.meta.audioHint, infoMeta.audioHint}) {
        audioPath = resolveHintFile(dir, hint, audioExtPriority());
        if (!audioPath.empty()) break;
    }
    if (audioPath.empty()) audioPath = findFirstByExtension(files, audioExtPriority());

    // Image: chart hint, info hint, then extension priority
    // (.png/.jpg/.jpeg/.bmp/.gif). A .gif is recorded but never required.
    fs::path imagePath;
    for (const std::string& hint : {chart.meta.imageHint, infoMeta.imageHint}) {
        imagePath = resolveHintFile(dir, hint, imageExtPriority());
        if (!imagePath.empty()) break;
    }
    if (imagePath.empty()) imagePath = findFirstByExtension(files, imageExtPriority());

    LibraryEntry entry;
    entry.directory = dir;
    entry.chartPath = chosenChart;
    entry.audioPath = audioPath;
    entry.imagePath = imagePath;
    entry.meta = std::move(meta);
    entry.formatLabel = chart.formatLabel;
    if (entry.formatLabel.empty())
        entry.formatLabel = chart.rpe ? "RPE" : ("Phigros v" + std::to_string(chart.formatVersion));
    entry.totalNotes = chart.totalNotes;
    entry.fakeNotes = chart.fakeNotes;
    entry.totalJudgements = chart.totalJudgements();
    entry.readOnly = readOnly;
    entry.valid = true;
    entry.error.clear();
    const double audioDuration = audioPath.empty() ? 0.0 : probeAudioDuration(audioPath);
    if (audioDuration > 0.0) {
        entry.duration = audioDuration;
        entry.audioDurationKnown = true;
    } else {
        entry.duration = chart.contentEnd;
        entry.audioDurationKnown = false;
    }
    entry.id = entryId(dir, rootBase, prefix, dirName);

    probe.ok = true;
    probe.entry = std::move(entry);
    return probe;
}

void sortEntries(std::vector<LibraryEntry>& entries) {
    std::stable_sort(entries.begin(), entries.end(), [](const LibraryEntry& a, const LibraryEntry& b) {
        if (a.readOnly != b.readOnly) return !a.readOnly; // user library first
        return a.id < b.id;
    });
}

// ---------------------------------------------------------------------------
// import helpers
// ---------------------------------------------------------------------------

struct TempDirGuard {
    fs::path path;
    bool active = true;
    ~TempDirGuard() {
        if (!active || path.empty()) return;
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    void release() noexcept { active = false; }
};

bool ensureUserDir(const fs::path& dir, std::string& error) {
    if (dir.empty()) {
        error = "用户曲库目录未配置";
        return false;
    }
    std::error_code ec;
    if (fs::is_directory(dir, ec)) return true;
    fs::create_directories(dir, ec);
    if (ec || !fs::is_directory(dir)) {
        error = "无法创建用户曲库目录：" + pathToUtf8(dir) + "（" + ec.message() + "）";
        return false;
    }
    return true;
}

fs::path makeTempDir(const fs::path& root, std::string& error) {
    static std::uint64_t counter = 0;
    const auto now = static_cast<unsigned long long>(std::chrono::steady_clock::now().time_since_epoch().count());
    std::random_device random;
    for (int attempt = 0; attempt < 32; ++attempt) {
        ++counter;
        std::ostringstream name;
        name << ".importing-" << std::hex << (now & 0xFFFFFFFFFFFFull) << '-' << std::dec << counter << '-'
             << (random() & 0xFFFF);
        const fs::path dir = root / name.str();
        std::error_code ec;
        if (fs::create_directory(dir, ec) && !ec) return dir;
    }
    error = "无法在曲库目录中创建临时目录：" + pathToUtf8(root);
    return {};
}

// Makes a filesystem-safe directory name out of a folder / package name.
// UTF-8 (e.g. Chinese) characters are preserved; the result is bounded to 64
// bytes so root + name stays comfortably within Windows path limits.
std::string sanitizeFolderName(const std::string& raw, const std::string& fallback) {
    std::string text = trim(raw);
    const auto slash = text.find_last_of("/\\");
    if (slash != std::string::npos) text = text.substr(slash + 1);
    std::string out;
    for (unsigned char ch : text) {
        if (ch < 0x20 || ch == 0x7F || ch == '<' || ch == '>' || ch == ':' || ch == '"' || ch == '/' || ch == '\\' ||
            ch == '|' || ch == '?' || ch == '*')
            out.push_back('_');
        else
            out.push_back(static_cast<char>(ch));
    }
    auto trimmable = [](char c) { return c == ' ' || c == '.'; };
    std::size_t begin = 0;
    std::size_t end = out.size();
    while (begin < end && trimmable(out[begin])) ++begin;
    while (end > begin && trimmable(out[end - 1])) --end;
    out = out.substr(begin, end - begin);
    if (out.size() > 64) {
        std::size_t cut = 64;
        while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
        out.resize(cut);
        while (!out.empty() && trimmable(out.back())) out.pop_back();
    }
    if (out.empty()) return fallback;
    std::string upper = out;
    for (char& ch : upper) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    static const char* reserved[] = {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7",
        "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
    for (const char* name : reserved) {
        if (upper == name) {
            out += "_";
            break;
        }
    }
    return out;
}

bool copyTree(const fs::path& src, const fs::path& dst, const LibraryLimits& limits, std::string& error) {
    std::uint64_t total = 0;
    std::size_t count = 0;
    std::function<bool(const fs::path&, const fs::path&, int)> recurse = [&](const fs::path& from, const fs::path& to,
                                                                             int depth) -> bool {
        if (depth > 16) {
            error = "目录嵌套过深，已拒绝导入";
            return false;
        }
        std::error_code ec;
        fs::create_directories(to, ec);
        if (ec) {
            error = "无法创建目录：" + pathToUtf8(to);
            return false;
        }
        for (fs::directory_iterator it(from, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
             it.increment(ec)) {
            const auto& path = it->path();
            std::error_code sec;
            const auto status = it->symlink_status(sec);
            if (sec || fs::is_symlink(status)) continue;
            const std::string name = pathToUtf8(path.filename());
            if (name.empty() || name[0] == '.' || name == "__MACOSX") continue;
            if (fs::is_directory(status)) {
                if (!recurse(path, to / utf8ToPath(name), depth + 1)) return false;
            } else if (fs::is_regular_file(status)) {
                if (++count > limits.maxEntries) {
                    error = "文件数量超过导入上限（" + std::to_string(limits.maxEntries) + " 个）";
                    return false;
                }
                std::error_code sizeEc;
                const std::uint64_t size = fs::file_size(path, sizeEc);
                if (sizeEc) {
                    error = "无法读取文件大小：" + pathToUtf8(path);
                    return false;
                }
                if (size > limits.maxFileBytes) {
                    error = "单个文件超过导入大小上限（" + std::to_string(limits.maxFileBytes) + " 字节）：" + name;
                    return false;
                }
                total += size;
                if (total > limits.maxTotalBytes) {
                    error = "总大小超过导入上限（" + std::to_string(limits.maxTotalBytes) + " 字节）：" + name;
                    return false;
                }
                std::error_code copyEc;
                fs::copy_file(path, to / utf8ToPath(name), fs::copy_options::overwrite_existing, copyEc);
                if (copyEc) {
                    error = "复制文件失败：" + name + "（" + copyEc.message() + "）";
                    return false;
                }
            }
        }
        if (ec) {
            error = "读取源目录失败：" + pathToUtf8(from);
            return false;
        }
        return true;
    };
    return recurse(src, dst, 0);
}

// Finds the shallowest valid package directory inside `root` (root itself
// included). Used for .pez/.zip archives whose package may sit inside one or
// more wrapper folders.
struct LocatedPackage {
    bool found = false;
    fs::path dir;
    std::string error;
};

LocatedPackage locateValidPackage(const fs::path& root, const LibraryLimits& limits) {
    std::vector<fs::path> candidates;
    collectCandidateDirs(root, candidates, 0);
    std::stable_sort(candidates.begin(), candidates.end(), [](const fs::path& a, const fs::path& b) {
        const auto depthA = static_cast<int>(std::distance(a.begin(), a.end()));
        const auto depthB = static_cast<int>(std::distance(b.begin(), b.end()));
        if (depthA != depthB) return depthA < depthB;
        return pathToUtf8(a) < pathToUtf8(b);
    });
    LocatedPackage located;
    bool anyTried = false;
    for (const auto& candidate : candidates) {
        PackageProbe probe = buildEntryFromDir(candidate, candidate, "user", false, limits);
        anyTried = true;
        if (probe.ok) {
            located.found = true;
            located.dir = candidate;
            return located;
        }
        if (located.error.empty()) located.error = probe.error;
    }
    if (!anyTried) located.error = "未找到谱面 JSON 文件（缺少 chart.json 等）";
    return located;
}

struct CommitResult {
    bool ok = false;
    bool renamed = false;
    std::string error;
    std::string finalName;
    fs::path finalDir;
};

// Moves the validated package directory to a unique directory under userRoot,
// cleans up the temporary directory and returns the final name.
CommitResult commitToLibrary(const fs::path& userRoot, const fs::path& tempDir, const fs::path& packageDir,
    const std::string& preferredName) {
    CommitResult result;
    const std::string base = sanitizeFolderName(preferredName, "chart");
    for (int attempt = 1; attempt <= 9999; ++attempt) {
        const std::string name = attempt == 1 ? base : (base + "-" + std::to_string(attempt));
        const fs::path candidate = userRoot / utf8ToPath(name);
        std::error_code existsEc;
        if (!fs::exists(candidate, existsEc)) {
            result.finalName = name;
            result.finalDir = candidate;
            result.renamed = attempt > 1;
            break;
        }
    }
    if (result.finalDir.empty()) {
        result.error = "无法生成唯一的目录名，导入失败";
        return result;
    }
    std::error_code renameEc;
    fs::rename(packageDir, result.finalDir, renameEc);
    if (renameEc) {
        result.error = "无法将谱面移动到曲库目录：" + renameEc.message();
        return result;
    }
    // For archives with a wrapper folder, remove the wrapper; for a plain
    // folder/archive the temp dir itself was renamed and no longer exists.
    std::error_code cleanEc;
    fs::remove_all(tempDir, cleanEc);
    result.ok = true;
    return result;
}

std::string successMessage(const LibraryEntry& entry, bool renamed) {
    std::string message = "已导入「";
    message += entry.meta.title.empty() ? std::string("未命名谱面") : entry.meta.title;
    message += "」";
    const std::string dirName = pathToUtf8(entry.directory.filename());
    if (!dirName.empty()) message += "到曲库目录 " + dirName;
    if (renamed) message += "（已存在同名目录，已自动重命名）";
    if (entry.audioPath.empty()) message += "（未找到音频文件，稍后可补充）";
    message += "。";
    return message;
}

// ---------------------------------------------------------------------------
// zip helpers
// ---------------------------------------------------------------------------

// Windows device names are special even with an extension ("CON.txt", "NUL.log").
bool isWindowsReservedComponent(const std::string& component) {
    std::string base = component;
    const std::size_t dot = base.find('.');
    if (dot != std::string::npos) base.resize(dot);
    std::string upper;
    upper.reserve(base.size());
    for (const unsigned char c : base) upper.push_back(static_cast<char>(std::toupper(c)));
    if (upper == "CON" || upper == "PRN" || upper == "AUX" || upper == "NUL") return true;
    if (upper.size() == 4 && (upper.rfind("COM", 0) == 0 || upper.rfind("LPT", 0) == 0) && upper[3] >= '1' &&
        upper[3] <= '9')
        return true;
    return false;
}

// Validates an archive entry name and converts it to a normalized relative
// path with '/' separators. Rejects absolute paths, drive letters, ".."
// components (including Windows' trailing-space/dot variants), reserved device
// names, colons (drive / ADS), control characters and empty names.
bool normalizeArchivePath(const std::string& raw, std::string& normalized, std::string& reason) {
    normalized.clear();
    if (raw.empty()) {
        reason = "空文件名";
        return false;
    }
    std::string name = raw;
    for (char& ch : name) {
        if (ch == '\\') ch = '/';
        if (static_cast<unsigned char>(ch) < 0x20 || ch == 0x7F) {
            reason = "文件名包含控制字符";
            return false;
        }
    }
    if (name[0] == '/') {
        reason = "绝对路径";
        return false;
    }
    if (name.size() >= 2 && name[1] == ':') {
        reason = "包含盘符";
        return false;
    }
    std::vector<std::string> parts;
    std::string component;
    for (std::size_t i = 0; i <= name.size(); ++i) {
        const char ch = i < name.size() ? name[i] : '/';
        if (ch == '/') {
            if (component == "..") {
                reason = "包含上级目录引用 (..)";
                return false;
            }
            if (!component.empty() && component != ".") {
                // Win32 strips trailing spaces and dots from a path segment, so
                // ".. " / ".. ." would act as ".." after extraction. Reject any
                // segment with that shape instead of only the exact "..".
                const char last = component.back();
                std::string trimmed = component;
                while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '.')) trimmed.pop_back();
                if (trimmed.empty() || trimmed == "." || trimmed == ".." || last == ' ' || last == '.') {
                    reason = "文件名包含 Windows 不安全的结尾空格/点或上级目录引用";
                    return false;
                }
                if (isWindowsReservedComponent(component)) {
                    reason = "文件名使用了 Windows 保留设备名";
                    return false;
                }
                if (component.find(':') != std::string::npos) {
                    reason = "文件名包含冒号";
                    return false;
                }
                parts.push_back(component);
            }
            component.clear();
        } else {
            component.push_back(ch);
        }
    }
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i != 0) normalized += '/';
        normalized += parts[i];
    }
    return true;
}

struct ExtractSink {
    std::ofstream* out = nullptr;
    std::uint64_t written = 0;
    std::uint64_t limit = 0;
    bool failed = false;
};

size_t extractCallback(void* opaque, mz_uint64 /*fileOfs*/, const void* buffer, size_t count) {
    auto* sink = static_cast<ExtractSink*>(opaque);
    if (!sink || sink->failed || !sink->out) return 0;
    if (count > sink->limit - sink->written) {
        sink->failed = true;
        return 0;
    }
    sink->out->write(static_cast<const char*>(buffer), static_cast<std::streamsize>(count));
    if (!*sink->out) {
        sink->failed = true;
        return 0;
    }
    sink->written += count;
    return count;
}

ImportResult importFailure(std::string message) {
    ImportResult result;
    result.ok = false;
    result.message = std::move(message);
    return result;
}

} // namespace

// ---------------------------------------------------------------------------
// ChartLibrary
// ---------------------------------------------------------------------------

ChartLibrary::ChartLibrary(std::filesystem::path userChartsDir, std::filesystem::path bundledChartsDir)
    : userChartsDir_(std::move(userChartsDir)), bundledChartsDir_(std::move(bundledChartsDir)) {
    rescan();
}

const std::vector<LibraryEntry>& ChartLibrary::entries() const noexcept { return entries_; }

const std::vector<LibraryScanIssue>& ChartLibrary::scanIssues() const noexcept { return scanIssues_; }

void ChartLibrary::rescan() {
    entries_.clear();
    scanIssues_.clear();

    auto scanRoot = [&](const fs::path& root, const std::string& prefix, bool readOnly) {
        std::error_code ec;
        if (root.empty() || !fs::is_directory(root, ec)) return;

        // The root itself can be a single chart package (e.g. bundledChartsDir
        // pointing straight at assets/charts/<id>). Still continue into its
        // subdirectories: the user library root is allowed to hold both a loose
        // chart and imported chart subfolders.
        if (isPackageCandidate(root)) {
            PackageProbe self = buildEntryFromDir(root, root, prefix, readOnly, limits_);
            if (self.ok)
                entries_.push_back(std::move(self.entry));
            else
                scanIssues_.push_back({root, self.error});
        }

        // One directory = one package; wrapper directories are descended into.
        std::function<void(const fs::path&, int)> scanDir = [&](const fs::path& dir, int depth) {
            if (depth > 8) return;
            std::error_code iterEc;
            std::vector<fs::path> subdirs;
            for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, iterEc), end;
                 !iterEc && it != end; it.increment(iterEc)) {
                const auto& path = it->path();
                std::error_code sec;
                const auto status = it->symlink_status(sec);
                if (sec || fs::is_symlink(status) || !fs::is_directory(status)) continue;
                const std::string name = pathToUtf8(path.filename());
                if (name.empty() || name[0] == '.' || name == "__MACOSX") continue; // hidden + .importing-*
                subdirs.push_back(path);
            }
            std::sort(subdirs.begin(), subdirs.end(), [](const fs::path& a, const fs::path& b) {
                return pathToUtf8(a.filename()) < pathToUtf8(b.filename());
            });
            for (const auto& sub : subdirs) {
                if (isPackageCandidate(sub)) {
                    PackageProbe probe = buildEntryFromDir(sub, root, prefix, readOnly, limits_);
                    if (probe.ok) {
                        entries_.push_back(std::move(probe.entry));
                    } else {
                        scanIssues_.push_back({sub, probe.error});
                        // A wrapper folder may contain an info.txt/non-chart JSON
                        // at its top level and real chart packages below it; keep
                        // descending so those charts are not lost.
                        scanDir(sub, depth + 1);
                    }
                } else {
                    scanDir(sub, depth + 1);
                }
            }
        };
        scanDir(root, 0);
    };

    scanRoot(userChartsDir_, "user", false);
    if (!bundledChartsDir_.empty() && !samePath(userChartsDir_, bundledChartsDir_))
        scanRoot(bundledChartsDir_, "bundled", true);

    sortEntries(entries_);
    std::sort(scanIssues_.begin(), scanIssues_.end(), [](const LibraryScanIssue& a, const LibraryScanIssue& b) {
        return pathToUtf8(a.directory) < pathToUtf8(b.directory);
    });
}

ImportResult ChartLibrary::importFolder(const std::filesystem::path& folder) {
    std::error_code ec;
    if (folder.empty() || !fs::is_directory(folder, ec))
        return importFailure("导入失败：文件夹不存在或不可访问：" + pathToUtf8(folder));
    const fs::path root = folder.lexically_normal();

    // Pick the package directory: the folder itself when it is one, otherwise a
    // single nested package (a folder wrapping exactly one chart package).
    fs::path srcDir;
    const PackageProbe selfProbe = buildEntryFromDir(root, root, "user", false, limits_);
    if (selfProbe.ok) {
        srcDir = root;
    } else {
        std::vector<fs::path> candidates;
        collectCandidateDirs(root, candidates, 0);
        std::vector<fs::path> valid;
        std::string firstError;
        for (const auto& candidate : candidates) {
            if (candidate == root) continue;
            PackageProbe probe = buildEntryFromDir(candidate, candidate, "user", false, limits_);
            if (probe.ok) {
                valid.push_back(candidate);
            } else if (firstError.empty()) {
                firstError = probe.error;
            }
        }
        if (valid.size() == 1) {
            srcDir = valid.front();
        } else if (valid.size() > 1) {
            return importFailure("导入失败：所选文件夹包含多个谱面（" + std::to_string(valid.size()) +
                                 " 个），请分别导入每个谱面包。");
        } else {
            const std::string detail = selfProbe.error.empty() ? firstError : selfProbe.error;
            return importFailure("导入失败：未在所选文件夹中找到有效谱面。" + detail);
        }
    }
    if (samePath(srcDir, userChartsDir_)) return importFailure("导入失败：不能将曲库目录本身导入为谱面。");

    std::string error;
    if (!ensureUserDir(userChartsDir_, error)) return importFailure("导入失败：" + error);
    const fs::path tempDir = makeTempDir(userChartsDir_, error);
    if (tempDir.empty()) return importFailure("导入失败：" + error);
    TempDirGuard guard{tempDir};

    std::string copyError;
    if (!copyTree(srcDir, tempDir, limits_, copyError)) return importFailure("导入失败：" + copyError);

    const PackageProbe probe = buildEntryFromDir(tempDir, tempDir, "user", false, limits_);
    if (!probe.ok) return importFailure("导入失败：复制后的谱面校验未通过：" + probe.error);

    std::string preferred = pathToUtf8(srcDir.filename());
    if (preferred.empty()) preferred = "chart";
    const CommitResult commit = commitToLibrary(userChartsDir_, tempDir, tempDir, preferred);
    if (!commit.ok) return importFailure("导入失败：" + commit.error);
    guard.release();

    rescan();

    auto findEntry = [&](const fs::path& dir) -> const LibraryEntry* {
        const fs::path norm = dir.lexically_normal();
        for (const auto& entry : entries_)
            if (entry.directory.lexically_normal() == norm) return &entry;
        return nullptr;
    };
    const LibraryEntry* found = findEntry(commit.finalDir);
    if (!found) {
        // Should not happen (the package was just validated); build and insert
        // directly so a successful move is never reported as a failure.
        PackageProbe again = buildEntryFromDir(commit.finalDir, userChartsDir_, "user", false, limits_);
        if (!again.ok) return importFailure("导入失败：导入后无法读取谱面：" + again.error);
        entries_.push_back(std::move(again.entry));
        sortEntries(entries_);
        found = findEntry(commit.finalDir);
    }
    if (!found) return importFailure("导入失败：导入后未能登记谱面。");

    ImportResult result;
    result.ok = true;
    result.entry = *found;
    result.renamed = commit.renamed;
    result.message = successMessage(*found, commit.renamed);
    return result;
}

ImportResult ChartLibrary::importPackage(const std::filesystem::path& package) {
    std::error_code ec;
    if (package.empty() || !fs::is_regular_file(package, ec))
        return importFailure("导入失败：压缩包不存在或不可访问：" + pathToUtf8(package));
    const std::string packageName = pathToUtf8(package.filename());
    const std::string ext = lowerAscii(pathToUtf8(package.extension()));
    if (ext != ".pez" && ext != ".zip")
        return importFailure("导入失败：仅支持 .pez 或 .zip 压缩包（收到 " + packageName + "）。");

    const std::uint64_t archiveSize = fs::file_size(package, ec);
    if (ec) return importFailure("导入失败：无法读取压缩包：" + packageName);
    if (archiveSize == 0) return importFailure("导入失败：压缩包为空：" + packageName);
    if (archiveSize > limits_.maxTotalBytes)
        return importFailure("导入失败：压缩包体积超过导入大小上限（" + std::to_string(limits_.maxTotalBytes) + " 字节）。");

    // Read the archive into memory (std::ifstream handles non-ASCII paths on
    // Windows; miniz's own file API does not) and let miniz parse it.
    std::vector<unsigned char> archive;
    {
        std::ifstream in(package, std::ios::binary);
        if (!in) return importFailure("导入失败：无法打开压缩包：" + packageName);
        archive.resize(static_cast<std::size_t>(archiveSize));
        in.read(reinterpret_cast<char*>(archive.data()), static_cast<std::streamsize>(archiveSize));
        if (static_cast<std::uint64_t>(in.gcount()) != archiveSize)
            return importFailure("导入失败：读取压缩包失败：" + packageName);
    }

    mz_zip_archive zip;
    std::memset(&zip, 0, sizeof(zip));
    if (mz_zip_reader_init_mem(&zip, archive.data(), archive.size(), 0) == 0)
        return importFailure("导入失败：无法读取压缩包（可能已损坏或不是有效的 .pez/.zip）：" + packageName);
    struct ZipGuard {
        mz_zip_archive* archive;
        ~ZipGuard() {
            if (archive) mz_zip_reader_end(archive);
        }
    } zipGuard{&zip};

    struct ZipFile {
        mz_uint index = 0;
        std::string normalized;
        std::uint64_t size = 0;
    };
    std::vector<ZipFile> entries;
    std::unordered_set<std::string> seenNames;
    std::uint64_t totalDeclared = 0;
    const mz_uint fileCount = mz_zip_reader_get_num_files(&zip);
    if (fileCount == 0) return importFailure("导入失败：压缩包为空。");
    if (fileCount > limits_.maxEntries)
        return importFailure("导入失败：压缩包内文件数量超过上限（" + std::to_string(limits_.maxEntries) + " 个）。");

    for (mz_uint i = 0; i < fileCount; ++i) {
        mz_zip_archive_file_stat stat;
        if (mz_zip_reader_file_stat(&zip, i, &stat) == 0)
            return importFailure("导入失败：无法读取压缩包目录（压缩包可能已损坏）：" + packageName);
        const std::string rawName(stat.m_filename);
        std::string normalized;
        std::string reason;
        if (!normalizeArchivePath(rawName, normalized, reason))
            return importFailure("导入失败：压缩包包含不安全的路径（疑似路径穿越或非法文件名：" + reason + "），已拒绝导入：" +
                                 rawName + "。");
        if (stat.m_is_directory) continue; // directory entries are recreated from file paths
        if (normalized.empty())
            return importFailure("导入失败：压缩包包含非法文件名：" + rawName + "。");
        // Reject duplicate entries (case-insensitively, matching Windows) that
        // would otherwise silently overwrite each other during extraction.
        {
            std::string key = lowerAscii(normalized);
            if (!seenNames.insert(key).second)
                return importFailure("导入失败：压缩包包含重复文件：" + rawName + "。");
        }
        if (stat.m_is_encrypted)
            return importFailure("导入失败：压缩包包含加密文件，暂不支持：" + rawName + "。");
        if (!stat.m_is_supported)
            return importFailure("导入失败：压缩包包含不支持的压缩方式（仅支持 store / deflate）：" + rawName + "。");
        if (stat.m_uncomp_size > limits_.maxFileBytes)
            return importFailure("导入失败：压缩包内单个文件超过解压大小上限（" + std::to_string(limits_.maxFileBytes) +
                                 " 字节）：" + rawName + "。");
        totalDeclared += stat.m_uncomp_size;
        if (totalDeclared > limits_.maxTotalBytes)
            return importFailure("导入失败：压缩包解压后总大小超过上限（" + std::to_string(limits_.maxTotalBytes) +
                                 " 字节）。");
        entries.push_back({i, normalized, stat.m_uncomp_size});
        if (entries.size() > limits_.maxEntries)
            return importFailure("导入失败：压缩包内文件数量超过上限（" + std::to_string(limits_.maxEntries) + " 个）。");
    }
    if (entries.empty()) return importFailure("导入失败：压缩包内没有文件。");

    std::string error;
    if (!ensureUserDir(userChartsDir_, error)) return importFailure("导入失败：" + error);
    const fs::path tempDir = makeTempDir(userChartsDir_, error);
    if (tempDir.empty()) return importFailure("导入失败：" + error);
    TempDirGuard guard{tempDir};

    // Extract one file at a time: the write callback enforces the real size
    // limits (a lying central directory cannot write more than allowed) and
    // miniz verifies the CRC32.
    std::uint64_t totalWritten = 0;
    for (const auto& file : entries) {
        fs::path target = tempDir;
        {
            std::size_t start = 0;
            while (start < file.normalized.size()) {
                const std::size_t slash = file.normalized.find('/', start);
                const std::string component =
                    file.normalized.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
                if (!component.empty()) target /= utf8ToPath(component);
                if (slash == std::string::npos) break;
                start = slash + 1;
            }
        }
        std::error_code dirEc;
        fs::create_directories(target.parent_path(), dirEc);
        if (dirEc) return importFailure("导入失败：无法创建解压目录：" + pathToUtf8(target.parent_path()));
        std::ofstream out(target, std::ios::binary | std::ios::trunc);
        if (!out) return importFailure("导入失败：无法写入解压文件：" + pathToUtf8(target));
        ExtractSink sink;
        sink.out = &out;
        sink.limit = std::min<std::uint64_t>(limits_.maxFileBytes,
            limits_.maxTotalBytes > totalWritten ? limits_.maxTotalBytes - totalWritten : 0ull);
        const bool extracted = mz_zip_reader_extract_to_callback(&zip, file.index, &extractCallback, &sink, 0) != 0;
        out.flush();
        out.close();
        if (!extracted || sink.failed || sink.written != file.size) {
            if (sink.failed && sink.written >= sink.limit && sink.limit < limits_.maxFileBytes)
                return importFailure("导入失败：压缩包解压后总大小超过上限（" + std::to_string(limits_.maxTotalBytes) +
                                     " 字节）。");
            if (sink.failed && sink.written >= sink.limit)
                return importFailure("导入失败：解压文件超过大小上限：" + file.normalized + "。");
            return importFailure("导入失败：解压失败或文件已损坏：" + file.normalized + "。");
        }
        totalWritten += sink.written;
        if (totalWritten > limits_.maxTotalBytes)
            return importFailure("导入失败：压缩包解压后总大小超过上限（" + std::to_string(limits_.maxTotalBytes) +
                                 " 字节）。");
    }

    const LocatedPackage located = locateValidPackage(tempDir, limits_);
    if (!located.found)
        return importFailure("导入失败：压缩包内未找到有效谱面。" + located.error);

    std::string preferred = pathToUtf8(package.stem());
    if (preferred.empty()) preferred = "chart";
    const CommitResult commit = commitToLibrary(userChartsDir_, tempDir, located.dir, preferred);
    if (!commit.ok) return importFailure("导入失败：" + commit.error);
    guard.release();

    rescan();

    auto findEntry = [&](const fs::path& dir) -> const LibraryEntry* {
        const fs::path norm = dir.lexically_normal();
        for (const auto& entry : entries_)
            if (entry.directory.lexically_normal() == norm) return &entry;
        return nullptr;
    };
    const LibraryEntry* found = findEntry(commit.finalDir);
    if (!found) {
        PackageProbe again = buildEntryFromDir(commit.finalDir, userChartsDir_, "user", false, limits_);
        if (!again.ok) return importFailure("导入失败：导入后无法读取谱面：" + again.error);
        entries_.push_back(std::move(again.entry));
        sortEntries(entries_);
        found = findEntry(commit.finalDir);
    }
    if (!found) return importFailure("导入失败：导入后未能登记谱面。");

    ImportResult result;
    result.ok = true;
    result.entry = *found;
    result.renamed = commit.renamed;
    result.message = successMessage(*found, commit.renamed);
    return result;
}

ChartLoadResult ChartLibrary::loadChart(const LibraryEntry& entry) const {
    ChartLoadResult result;
    if (entry.chartPath.empty()) {
        result.ok = false;
        result.error = "条目没有谱面文件 (entry has no chart file)";
        return result;
    }
    if (!entry.valid) {
        result.ok = false;
        result.error = "条目无效 (invalid entry)：" + (entry.error.empty() ? std::string("未知原因") : entry.error);
        return result;
    }
    return loadChartFile(entry.chartPath);
}

} // namespace rb
