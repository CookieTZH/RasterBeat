#include "respack/ResourcePack.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <system_error>

#include <nlohmann/json.hpp>

namespace rb::respack {
namespace {

namespace fs = std::filesystem;
using json = nlohmann::json;

// C++20 made path::u8string() return char8_t; the rest of the engine uses UTF-8
// std::string. Convert explicitly instead of relying on deprecated u8path().
std::string utf8(const std::filesystem::path& path) {
    const std::u8string text = path.u8string();
    return std::string(text.begin(), text.end());
}

constexpr std::array<const char*, 9> kTextureKeys = {
    "click", "click_mh", "drag", "drag_mh", "flick", "flick_mh", "hold", "hold_mh", "hit_fx"};
constexpr std::array<const char*, 4> kSoundKeys = {"click", "drag", "flick", "ending"};

std::string trim(std::string s) {
    auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
    s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
    return s;
}

// Drop a UTF-8 BOM if present (several packs in the wild carry one).
std::string stripBom(std::string s) {
    if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF &&
        static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF) {
        s.erase(0, 3);
    }
    return s;
}

std::string stripQuotes(std::string s) {
    s = trim(std::move(s));
    if (s.size() >= 2 && ((s.front() == '"' && s.back() == '"') || (s.front() == '\'' && s.back() == '\''))) {
        s = s.substr(1, s.size() - 2);
    }
    return s;
}

bool parseBool(const std::string& raw, bool& out) {
    std::string s;
    for (unsigned char c : trim(raw)) s.push_back(static_cast<char>(std::tolower(c)));
    s = stripQuotes(s);
    if (s == "true" || s == "1" || s == "yes" || s == "on") { out = true; return true; }
    if (s == "false" || s == "0" || s == "no" || s == "off") { out = false; return true; }
    return false;
}

bool parseNumber(const std::string& raw, double& out) {
    const std::string s = stripQuotes(raw);
    if (s.empty()) return false;
    try {
        std::size_t used = 0;
        const double value = std::stod(s, &used);
        if (used != s.size() || !std::isfinite(value)) return false;
        out = value;
        return true;
    } catch (...) {
        return false;
    }
}

// Reject absolute / drive-qualified / parent-escaping relative paths from a
// curated manifest (presets.json) so a manifest cannot point outside its root.
bool isSafeRelativePath(const std::string& text) {
    if (text.empty()) return false;
    if (text[0] == '/' || text[0] == '\\') return false;
    if (text.size() >= 2 && text[1] == ':') return false;
    std::string normalized = text;
    for (char& ch : normalized) {
        if (ch == '\\') ch = '/';
    }
    std::size_t start = 0;
    while (start <= normalized.size()) {
        const std::size_t slash = normalized.find('/', start);
        const std::string component =
            normalized.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
        if (component == "..") return false;
        if (slash == std::string::npos) break;
        start = slash + 1;
    }
    return true;
}

// "0x79FF9F" | "7995295" | "#79FF9F" | 0x79FF9F -> 0x00RRGGBB
bool parseColor(const std::string& raw, std::uint32_t& out) {
    std::string s = stripQuotes(raw);
    if (s.empty()) return false;
    int base = 10;
    if (s.rfind("0x", 0) == 0 || s.rfind("0X", 0) == 0) {
        base = 16;
        s = s.substr(2);
    } else if (s.front() == '#') {
        base = 16;
        s = s.substr(1);
    }
    if (s.empty()) return false;
    try {
        std::size_t used = 0;
        const unsigned long value = std::stoul(s, &used, base);
        if (used != s.size() || value > 0xFFFFFFul) return false;
        out = static_cast<std::uint32_t>(value);
        return true;
    } catch (...) {
        return false;
    }
}

// "[8, 7]" | "[50,50]" | "8, 7" -> two integers.
bool parsePair(const std::string& raw, int& a, int& b) {
    std::string s = trim(raw);
    const auto open = s.find('[');
    const auto close = s.rfind(']');
    if (open != std::string::npos && close != std::string::npos && close > open) {
        s = s.substr(open + 1, close - open - 1);
    }
    const auto comma = s.find(',');
    if (comma == std::string::npos) return false;
    double x = 0, y = 0;
    if (!parseNumber(s.substr(0, comma), x) || !parseNumber(s.substr(comma + 1), y)) return false;
    if (x <= 0 || y <= 0 || x > 4096 || y > 4096) return false;
    a = static_cast<int>(x);
    b = static_cast<int>(y);
    return true;
}

bool readTextFile(const fs::path& path, std::string& out) {
    // Bound the descriptor size: a hostile/corrupt pack must not be able to
    // make the scanner allocate unbounded memory for info.yml / presets.json.
    constexpr std::uintmax_t kMaxDescriptorBytes = 16u * 1024u * 1024u;
    std::error_code ec;
    const std::uintmax_t size = fs::file_size(path, ec);
    if (ec || size > kMaxDescriptorBytes) return false;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    out = stripBom(std::move(out));
    return true;
}

void note(std::vector<std::string>* issues, std::string message) {
    if (issues) issues->push_back(std::move(message));
}

void applyKeyValue(const std::string& key, const std::string& value,
                   RenderConfig& cfg, ResourcePack* meta, std::vector<std::string>* issues) {
    double number = 0.0;
    bool flag = false;
    std::uint32_t color = 0;
    int a = 0, b = 0;

    if (key == "hitFx") {
        if (parsePair(value, a, b)) { cfg.hitFxCols = a; cfg.hitFxRows = b; }
        else note(issues, "hitFx 不是 [cols, rows]，已用默认 8x7：" + value);
    } else if (key == "hitFxDuration") {
        // Reject non-positive / non-finite / absurd values (an infinite
        // duration would keep every hit effect alive forever).
        if (parseNumber(value, number) && number > 0.0 && number <= 60.0) {
            cfg.hitFxDuration = static_cast<float>(number);
        } else {
            note(issues, "hitFxDuration 不是有效秒数，已用默认：" + value);
        }
    } else if (key == "hitFxScale") {
        if (parseNumber(value, number) && number > 0.0 && number <= 10.0) {
            cfg.hitFxScale = static_cast<float>(number);
        } else {
            note(issues, "hitFxScale 不是有效倍率，已用默认：" + value);
        }
    } else if (key == "hitFxRotate") {
        if (parseBool(value, flag)) cfg.hitFxRotate = flag;
    } else if (key == "holdAtlas") {
        if (parsePair(value, a, b)) { cfg.holdAtlasW = a; cfg.holdAtlasH = b; }
        else note(issues, "holdAtlas 不是 [w, h]，已用默认：" + value);
    } else if (key == "holdAtlasMH") {
        if (parsePair(value, a, b)) { cfg.holdAtlasMhW = a; cfg.holdAtlasMhH = b; }
        else note(issues, "holdAtlasMH 不是 [w, h]，已用默认：" + value);
    } else if (key == "holdCompact") {
        if (parseBool(value, flag)) cfg.holdCompact = flag;
    } else if (key == "holdKeepHead") {
        if (parseBool(value, flag)) cfg.holdKeepHead = flag;
    } else if (key == "hideParticles") {
        if (parseBool(value, flag)) cfg.hideParticles = flag;
    } else if (key == "colorPerfect") {
        if (parseColor(value, color)) cfg.colorPerfect = color;
        else note(issues, "colorPerfect 无法解析，已用默认：" + value);
    } else if (key == "colorGood") {
        if (parseColor(value, color)) cfg.colorGood = color;
        else note(issues, "colorGood 无法解析，已用默认：" + value);
    } else if (meta != nullptr && key == "name") {
        meta->name = stripQuotes(value);
    } else if (meta != nullptr && key == "author") {
        meta->author = stripQuotes(value);
    } else if (meta != nullptr && key == "description") {
        meta->description = stripQuotes(value);
    }
    // Unknown keys are ignored on purpose: the community adds fields over time
    // (e.g. line colours, custom fonts) and a pack must never fail to load.
}

void parseLines(const std::string& text, RenderConfig& cfg, ResourcePack* meta,
                std::vector<std::string>* issues) {
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::string stripped = trim(line);
        if (stripped.empty() || stripped.front() == '#' || stripped.front() == '-') continue;
        if (line.front() == ' ' || line.front() == '\t') continue; // top-level keys only
        const auto colon = stripped.find(':');
        if (colon == std::string::npos) continue;
        applyKeyValue(trim(stripped.substr(0, colon)), stripped.substr(colon + 1), cfg, meta, issues);
    }
}

std::string slugify(std::string s) {
    std::string out;
    out.reserve(s.size());
    bool dash = false;
    for (unsigned char c : s) {
        if (std::isalnum(c)) {
            out.push_back(static_cast<char>(std::tolower(c)));
            dash = false;
        } else if (!dash && !out.empty()) {
            out.push_back('-');
            dash = true;
        }
    }
    while (!out.empty() && out.back() == '-') out.pop_back();
    return out.empty() ? "pack" : out;
}

// Merge the optional curated manifest fields that info.yml does not carry
// (slug, preview, licence note). Render parameters always come from info.yml so
// the two sources can never disagree.
void mergeManifestEntry(const json& entry, ResourcePack& pack) {
    if (entry.contains("id") && entry["id"].is_string()) pack.id = entry["id"].get<std::string>();
    if (entry.contains("name") && entry["name"].is_string() && pack.name.empty()) {
        pack.name = entry["name"].get<std::string>();
    }
    if (entry.contains("author") && entry["author"].is_string() && pack.author.empty()) {
        pack.author = entry["author"].get<std::string>();
    }
    if (entry.contains("preview") && entry["preview"].is_string()) {
        const std::string preview = entry["preview"].get<std::string>();
        if (isSafeRelativePath(preview)) {
            pack.previewFile = preview;
        } else {
            pack.issues.push_back("presets.json preview 路径不安全，已忽略：" + preview);
        }
    }
    if (entry.contains("textures") && entry["textures"].is_object()) {
        for (const auto& [key, value] : entry["textures"].items()) {
            auto it = pack.textures.find(key);
            if (it == pack.textures.end()) continue;
            if (value.is_array() && value.size() == 2 && value[0].is_number() && value[1].is_number()) {
                it->second.width = value[0].get<int>();
                it->second.height = value[1].get<int>();
            }
        }
    }
    if (entry.contains("license") && entry["license"].is_string() && pack.description.empty()) {
        pack.description = entry["license"].get<std::string>();
    }
}

} // namespace

const PackTexture* ResourcePack::texture(const std::string& key) const {
    const auto it = textures.find(key);
    return it == textures.end() ? nullptr : &it->second;
}

const std::string* ResourcePack::sound(const std::string& key) const {
    const auto it = sounds.find(key);
    return it == sounds.end() ? nullptr : &it->second;
}

fs::path ResourcePack::texturePath(const std::string& key) const {
    const PackTexture* t = texture(key);
    return t == nullptr ? fs::path{} : root / fs::path(t->file);
}

fs::path ResourcePack::soundPath(const std::string& key) const {
    const std::string* s = sound(key);
    return s == nullptr ? fs::path{} : root / fs::path(*s);
}

RenderConfig parseInfoYml(const std::string& text, std::vector<std::string>* issues) {
    RenderConfig cfg;
    parseLines(stripBom(text), cfg, nullptr, issues);
    return cfg;
}

void parseInfoYmlMetadata(const std::string& text, ResourcePack& pack) {
    parseLines(stripBom(text), pack.config, &pack, &pack.issues);
}

std::optional<ResourcePack> loadPack(const fs::path& dir) {
    std::error_code ec;
    if (!fs::is_directory(dir, ec) || ec) return std::nullopt;

    ResourcePack pack;
    pack.root = fs::absolute(dir, ec).lexically_normal();
    pack.id = slugify(utf8(dir.filename()));
    pack.name = utf8(dir.filename());

    for (const char* key : kTextureKeys) {
        const fs::path file = dir / (std::string(key) + ".png");
        if (!fs::is_regular_file(file, ec) || ec) continue;
        PackTexture texture;
        texture.file = std::string(key) + ".png";
        pack.textures.emplace(key, std::move(texture));
    }
    for (const char* key : kSoundKeys) {
        for (const char* ext : {".ogg", ".mp3", ".wav"}) {
            const fs::path file = dir / (std::string(key) + ext);
            if (!fs::is_regular_file(file, ec) || ec) continue;
            pack.sounds.emplace(key, std::string(key) + ext);
            break;
        }
    }

    const fs::path infoFile = dir / "info.yml";
    std::string infoText;
    const bool hasInfo = readTextFile(infoFile, infoText);
    if (hasInfo) {
        parseInfoYmlMetadata(infoText, pack);
    } else if (pack.textures.empty()) {
        return std::nullopt;
    } else {
        pack.issues.push_back("缺少 info.yml，图集参数全部使用默认值");
    }

    if (!fs::is_regular_file(dir / fs::path(pack.previewFile), ec) || ec) pack.previewFile.clear();
    if (pack.name.empty()) pack.name = utf8(dir.filename());
    return pack;
}

std::vector<ResourcePack> scanPacks(const fs::path& root, std::vector<std::string>* issues) {
    std::vector<ResourcePack> packs;
    std::vector<fs::path> manifestDirs;
    std::error_code ec;
    if (!fs::is_directory(root, ec) || ec) {
        note(issues, "预设目录不存在：" + utf8(root));
        return packs;
    }

    // Curated manifest first: preserves the designer-chosen order. Loose
    // subdirectories that the manifest does not list are still scanned (a user
    // may simply drop a pack folder into assets/presets/).
    std::string manifestText;
    bool manifestLoaded = false;
    if (readTextFile(root / "presets.json", manifestText)) {
        try {
            const json doc = json::parse(manifestText);
            const json list = doc.contains("presets") ? doc["presets"] : doc;
            if (list.is_array()) {
                for (const auto& entry : list) {
                    if (!entry.is_object() || !entry.contains("dir") || !entry["dir"].is_string()) continue;
                    const std::string dirText = entry["dir"].get<std::string>();
                    if (!isSafeRelativePath(dirText)) {
                        note(issues, "presets.json dir 路径不安全，已忽略：" + dirText);
                        continue;
                    }
                    const fs::path dir = root / fs::path(dirText);
                    auto pack = loadPack(dir);
                    if (!pack) {
                        note(issues, "presets.json 指向的目录不是有效资源包：" + utf8(dir));
                        continue;
                    }
                    mergeManifestEntry(entry, *pack);
                    manifestDirs.push_back(fs::absolute(dir, ec).lexically_normal());
                    packs.push_back(std::move(*pack));
                }
                manifestLoaded = !packs.empty();
                if (!manifestLoaded) note(issues, "presets.json 没有可用条目，回退到目录扫描");
            }
        } catch (const std::exception& e) {
            note(issues, std::string("presets.json 解析失败，回退到目录扫描：") + e.what());
        }
    }

    std::vector<ResourcePack> loose;
    for (fs::directory_iterator it(root, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        std::error_code sec;
        if (!it->is_directory(sec) || sec) continue;
        const fs::path dir = fs::absolute(it->path(), ec).lexically_normal();
        bool listed = false;
        for (const fs::path& manifestDir : manifestDirs) {
            if (manifestDir == dir) {
                listed = true;
                break;
            }
        }
        if (listed) continue;
        auto pack = loadPack(it->path());
        if (pack) loose.push_back(std::move(*pack));
    }
    std::sort(loose.begin(), loose.end(), [](const ResourcePack& a, const ResourcePack& b) {
        return a.id < b.id;
    });
    for (auto& pack : loose) packs.push_back(std::move(pack));
    return packs;
}

IntRect hitFxFrameRect(const RenderConfig& cfg, int imageW, int imageH, int frameIndex) {
    const int cols = std::max(1, cfg.hitFxCols);
    const int rows = std::max(1, cfg.hitFxRows);
    // Never produce a zero-area frame: callers treat a zero-size source rect
    // as "use the whole image", which would draw the entire atlas as one frame.
    const int fw = std::max(1, imageW / cols);
    const int fh = std::max(1, imageH / rows);
    const int index = std::clamp(frameIndex, 0, cols * rows - 1);
    return IntRect{(index % cols) * fw, (index / cols) * fh, fw, fh};
}

UvRect hitFxFrameUv(const RenderConfig& cfg, int imageW, int imageH, int frameIndex) {
    if (imageW <= 0 || imageH <= 0) return {};
    const IntRect r = hitFxFrameRect(cfg, imageW, imageH, frameIndex);
    return UvRect{static_cast<float>(r.x) / imageW, static_cast<float>(r.y) / imageH,
                  static_cast<float>(r.x + r.w) / imageW, static_cast<float>(r.y + r.h) / imageH};
}

int hitFxFrameCount(const RenderConfig& cfg) {
    return std::max(1, cfg.hitFxCols) * std::max(1, cfg.hitFxRows);
}

int hitFxFrameAt(const RenderConfig& cfg, float elapsed) {
    const int count = hitFxFrameCount(cfg);
    if (elapsed <= 0.0f) return 0;
    const float duration = cfg.hitFxDuration > 0.0f ? cfg.hitFxDuration : 0.5f;
    const float progress = elapsed / duration;
    if (progress >= 1.0f) return count - 1;
    return std::clamp(static_cast<int>(progress * count), 0, count - 1);
}

bool hitFxFinished(const RenderConfig& cfg, float elapsed) {
    const float duration = cfg.hitFxDuration > 0.0f ? cfg.hitFxDuration : 0.5f;
    return elapsed >= duration;
}

int holdFrameCount(int atlasW, int atlasH, int imageW, int imageH) {
    if (atlasW <= 0 || atlasH <= 0 || imageW <= 0 || imageH <= 0) return 1;
    return std::max(1, (imageW / atlasW) * (imageH / atlasH));
}

IntRect holdFrameRect(int atlasW, int atlasH, int imageW, int imageH, int frameIndex) {
    if (atlasW <= 0 || atlasH <= 0) return IntRect{0, 0, imageW, imageH};
    const int cols = std::max(1, imageW / atlasW);
    const int index = std::clamp(frameIndex, 0, holdFrameCount(atlasW, atlasH, imageW, imageH) - 1);
    return IntRect{(index % cols) * atlasW, (index / cols) * atlasH, atlasW, atlasH};
}

UvRect holdFrameUv(int atlasW, int atlasH, int imageW, int imageH, int frameIndex) {
    if (imageW <= 0 || imageH <= 0) return {};
    const IntRect r = holdFrameRect(atlasW, atlasH, imageW, imageH, frameIndex);
    return UvRect{static_cast<float>(r.x) / imageW, static_cast<float>(r.y) / imageH,
                  static_cast<float>(r.x + r.w) / imageW, static_cast<float>(r.y + r.h) / imageH};
}

int holdBodyFrameAt(const RenderConfig& cfg, float elapsed, float fps) {
    if (cfg.holdCompact) return 0;
    if (elapsed <= 0.0f || fps <= 0.0f) return 0;
    return static_cast<int>(elapsed * fps);
}

void colorToRgb(std::uint32_t rgb, float out[3]) {
    out[0] = static_cast<float>((rgb >> 16) & 0xFF) / 255.0f;
    out[1] = static_cast<float>((rgb >> 8) & 0xFF) / 255.0f;
    out[2] = static_cast<float>(rgb & 0xFF) / 255.0f;
}

float noteAspectRatio(const PackTexture& texture) {
    if (texture.width <= 0 || texture.height <= 0) return 0.0f;
    return static_cast<float>(texture.width) / static_cast<float>(texture.height);
}

} // namespace rb::respack
