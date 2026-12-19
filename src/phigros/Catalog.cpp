#include "phigros/Catalog.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <unordered_set>

namespace rb::phigros {
namespace {

std::string trimCopy(std::string_view text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin]))) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1]))) --end;
    return std::string(text.substr(begin, end - begin));
}

std::string stripBom(std::string text) {
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF &&
        static_cast<unsigned char>(text[1]) == 0xBB && static_cast<unsigned char>(text[2]) == 0xBF) {
        text.erase(0, 3);
    }
    return text;
}

bool readTextFile(const std::filesystem::path& path, std::string& out) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return false;
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::ostringstream buffer;
    buffer << file.rdbuf();
    out = stripBom(buffer.str());
    return true;
}

// Normalises an info key: lower-case ASCII letters and digits only. Handles
// "EZRanking", "ez_ranking", "EZ Ranking", "slice-audio-start", "SliceAudioStart".
std::string normalizeKey(std::string_view key) {
    std::string out;
    out.reserve(key.size());
    for (const unsigned char ch : key) {
        if (std::isalnum(ch)) {
            out.push_back(static_cast<char>(std::tolower(ch)));
        }
    }
    return out;
}

// Accepts "14", "14.0", " 8 ", "Lv.14" (first numeric token wins). Returns
// false when no finite number can be extracted.
bool parseNumber(const std::string& value, double& out) {
    const std::string text = trimCopy(value);
    if (text.empty()) return false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const unsigned char ch = static_cast<unsigned char>(text[i]);
        if (std::isdigit(ch) || (ch == '-' && i + 1 < text.size() && std::isdigit(static_cast<unsigned char>(text[i + 1]))) ||
            (ch == '+' && i + 1 < text.size() && std::isdigit(static_cast<unsigned char>(text[i + 1])))) {
            char* end = nullptr;
            const double parsed = std::strtod(text.c_str() + i, &end);
            if (end != text.c_str() + i && std::isfinite(parsed)) {
                out = parsed;
                return true;
            }
            return false;
        }
    }
    return false;
}

bool splitInfoLine(const std::string& line, std::string& key, std::string& value) {
    const std::size_t colon = line.find(':');
    const std::size_t equals = line.find('=');
    std::size_t split = std::string::npos;
    if (colon != std::string::npos && equals != std::string::npos) {
        split = std::min(colon, equals);
    } else if (colon != std::string::npos) {
        split = colon;
    } else if (equals != std::string::npos) {
        split = equals;
    }
    if (split == std::string::npos) return false;
    key = normalizeKey(std::string_view(line).substr(0, split));
    value = trimCopy(std::string_view(line).substr(split + 1));
    if (!value.empty() && value.size() >= 2) {
        const char first = value.front();
        const char last = value.back();
        if ((first == '"' && last == '"') || (first == '\'' && last == '\'')) {
            value = value.substr(1, value.size() - 2);
        }
    }
    return !key.empty();
}

// Difficulty token in a level label: "IN  Lv.12" -> IN, "AT Lv.15" -> AT.
// Only the exact EZ / HD / IN / AT tokens are accepted (not words like
// "easy" / "hard", which could appear in a title).
std::optional<Difficulty> difficultyTokenFromLevel(std::string_view value) {
    std::string token;
    for (std::size_t i = 0; i <= value.size(); ++i) {
        const unsigned char ch = i < value.size() ? static_cast<unsigned char>(value[i]) : 0;
        if (std::isalpha(ch)) {
            token.push_back(static_cast<char>(std::tolower(ch)));
            continue;
        }
        if (!token.empty()) {
            Difficulty parsed{};
            if ((token == "ez" || token == "hd" || token == "in" || token == "at") &&
                difficultyFromString(token, parsed)) {
                return parsed;
            }
            token.clear();
        }
        if (i < value.size() && std::isdigit(ch)) break; // numeric part starts: no label before it
    }
    return std::nullopt;
}

void parseInfoTextInto(const std::string& text, InfoExtras& extras) {
    std::istringstream stream(text);
    std::string rawLine;
    while (std::getline(stream, rawLine)) {
        if (!rawLine.empty() && rawLine.back() == '\r') rawLine.pop_back();
        const std::string line = trimCopy(rawLine);
        if (line.empty()) continue;
        if (line.front() == '#' || line.front() == ';' || line.rfind("//", 0) == 0) continue;
        if (line == "---" || line == "..." || line == "{}" || line == "info:") continue;

        std::string key;
        std::string value;
        if (!splitInfoLine(line, key, value) || value.empty()) continue;

        auto numberSlot = [&](std::optional<double>& slot) {
            double parsed = 0.0;
            if (!slot.has_value() && parseNumber(value, parsed)) slot = parsed;
        };

        if (key == "ezranking" || key == "ezrank" || key == "ezconstant" || key == "ezdifficulty") {
            numberSlot(extras.ranking[static_cast<int>(Difficulty::EZ)]);
        } else if (key == "hdranking" || key == "hdrank" || key == "hdconstant" || key == "hddifficulty") {
            numberSlot(extras.ranking[static_cast<int>(Difficulty::HD)]);
        } else if (key == "inranking" || key == "inrank" || key == "inconstant" || key == "indifficulty") {
            numberSlot(extras.ranking[static_cast<int>(Difficulty::IN)]);
        } else if (key == "atranking" || key == "atrank" || key == "atconstant" || key == "atdifficulty") {
            numberSlot(extras.ranking[static_cast<int>(Difficulty::AT)]);
        } else if (key == "sliceaudiostart" || key == "sliceaudio" || key == "previewstart" ||
                   key == "previewaudiostart" || key == "previewaudio") {
            if (!extras.sliceAudioStart.has_value()) {
                double parsed = 0.0;
                if (parseNumber(value, parsed)) extras.sliceAudioStart = std::max(0.0, parsed);
            }
        } else if (key == "illustrator" || key == "illustrationartist" || key == "illustrationdesigner" ||
                   key == "illustrationby" || key == "coverartist" || key == "coverillustrator") {
            if (extras.illustrator.empty()) extras.illustrator = value;
        } else if (key == "artist" || key == "composer" || key == "musician" || key == "musicartist" ||
                   key == "musicby") {
            if (extras.artist.empty()) extras.artist = value;
        } else if (key == "charter" || key == "chartauthor" || key == "chartdesigner" || key == "mapper" ||
                   key == "designer") {
            if (extras.charter.empty()) extras.charter = value;
        } else if (key == "level" || key == "difficulty" || key == "difficultyvalue") {
            // "IN  Lv.12" / "IN Lv.15.4" names the real chart difficulty; the
            // first numeric token is the level / constant. A bare number on a
            // `difficulty:` key is the raw chart constant (Phira info.yml).
            const auto label = difficultyTokenFromLevel(value);
            if (!extras.levelDifficulty.has_value() && label.has_value()) {
                extras.levelDifficulty = label;
            }
            double parsed = 0.0;
            if (parseNumber(value, parsed)) {
                const double nonNegative = std::max(0.0, parsed);
                if (key == "difficulty" && !label.has_value() && !extras.chartDifficulty.has_value()) {
                    extras.chartDifficulty = nonNegative;
                }
                if (!extras.level.has_value()) extras.level = nonNegative;
            }
        } else if (key == "name" || key == "title" || key == "songname" || key == "songtitle") {
            if (extras.title.empty()) extras.title = value;
        }
    }
}

} // namespace

const char* difficultyLabel(Difficulty difficulty) noexcept {
    switch (difficulty) {
        case Difficulty::EZ: return "EZ";
        case Difficulty::HD: return "HD";
        case Difficulty::IN: return "IN";
        case Difficulty::AT: return "AT";
    }
    return "EZ";
}

int difficultyIndex(Difficulty difficulty) noexcept {
    return static_cast<int>(difficulty);
}

Difficulty difficultyFromIndex(int index) noexcept {
    switch (index) {
        case 0: return Difficulty::EZ;
        case 1: return Difficulty::HD;
        case 2: return Difficulty::IN;
        case 3: return Difficulty::AT;
        default: return Difficulty::EZ;
    }
}

bool difficultyFromString(std::string_view text, Difficulty& out) noexcept {
    const std::string lower = toLowerAscii(trimCopy(text));
    if (lower == "ez" || lower == "easy" || lower == "0") {
        out = Difficulty::EZ;
        return true;
    }
    if (lower == "hd" || lower == "hard" || lower == "1") {
        out = Difficulty::HD;
        return true;
    }
    if (lower == "in" || lower == "insane" || lower == "2") {
        out = Difficulty::IN;
        return true;
    }
    if (lower == "at" || lower == "another" || lower == "3") {
        out = Difficulty::AT;
        return true;
    }
    return false;
}

const char* sortModeLabel(SortMode mode) noexcept {
    switch (mode) {
        case SortMode::Default: return "默认";
        case SortMode::Difficulty: return "难度";
        case SortMode::Name: return "名称";
    }
    return "默认";
}

bool sortModeFromString(std::string_view text, SortMode& out) noexcept {
    const std::string lower = toLowerAscii(trimCopy(text));
    if (lower == "default" || lower == "0" || lower == "默认") {
        out = SortMode::Default;
        return true;
    }
    if (lower == "difficulty" || lower == "1" || lower == "难度") {
        out = SortMode::Difficulty;
        return true;
    }
    if (lower == "name" || lower == "2" || lower == "名称") {
        out = SortMode::Name;
        return true;
    }
    return false;
}

SortMode nextSortMode(SortMode mode) noexcept {
    switch (mode) {
        case SortMode::Default: return SortMode::Difficulty;
        case SortMode::Difficulty: return SortMode::Name;
        case SortMode::Name: return SortMode::Default;
    }
    return SortMode::Default;
}

std::string toLowerAscii(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (const unsigned char ch : text) {
        out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

bool SongItem::hasDifficulty(Difficulty difficulty) const noexcept {
    const int index = difficultyIndex(difficulty);
    return index >= 0 && index < kDifficultyCount && available[static_cast<std::size_t>(index)];
}

Difficulty SongItem::defaultDifficulty() const noexcept {
    for (int d = 0; d < kDifficultyCount; ++d) {
        if (available[static_cast<std::size_t>(d)]) return difficultyFromIndex(d);
    }
    return Difficulty::IN;
}

int SongItem::displayRanking(Difficulty difficulty) const noexcept {
    const int index = difficultyIndex(difficulty);
    if (index < 0 || index >= kDifficultyCount) return 0;
    const double value = ranking[static_cast<std::size_t>(index)];
    if (!std::isfinite(value) || value <= 0.0) return 0;
    return static_cast<int>(std::floor(value + 1e-6));
}

InfoExtras readInfoExtras(const std::filesystem::path& directory) {
    InfoExtras extras;
    if (directory.empty()) return extras;
    std::error_code ec;
    if (!std::filesystem::is_directory(directory, ec)) return extras;

    std::string text;
    // info.txt is the generated project descriptor; info.yml / info.yaml are the
    // raw community (Phira) source. The raw file's `level:` label and
    // `difficulty:` constant are authoritative for the real chart difficulty and
    // override the generated info.txt values; everything else only fills keys
    // that are still missing.
    if (readTextFile(directory / "info.txt", text)) parseInfoTextInto(text, extras);

    InfoExtras raw;
    bool ymlRead = false;
    for (const char* name : {"info.yml", "info.yaml"}) {
        if (readTextFile(directory / name, text)) {
            parseInfoTextInto(text, raw);
            ymlRead = true;
        }
    }
    if (ymlRead) {
        if (raw.levelDifficulty.has_value()) extras.levelDifficulty = raw.levelDifficulty;
        if (raw.chartDifficulty.has_value()) extras.chartDifficulty = raw.chartDifficulty;
        if (raw.levelDifficulty.has_value() || raw.chartDifficulty.has_value()) extras.rawYml = true;
        // Raw chart constant overrides the generated XXRanking for that
        // difficulty (e.g. info.txt INRanking 12 vs info.yml difficulty 12.8).
        if (raw.chartDifficulty.has_value() && raw.levelDifficulty.has_value()) {
            extras.ranking[static_cast<int>(*raw.levelDifficulty)] = *raw.chartDifficulty;
        }
        if (!extras.sliceAudioStart.has_value()) extras.sliceAudioStart = raw.sliceAudioStart;
        if (extras.illustrator.empty()) extras.illustrator = raw.illustrator;
        if (extras.artist.empty()) extras.artist = raw.artist;
        if (extras.charter.empty()) extras.charter = raw.charter;
        if (extras.title.empty()) extras.title = raw.title;
        if (!extras.level.has_value() && !raw.levelDifficulty.has_value()) extras.level = raw.level;
    }
    return extras;
}

std::string Catalog::songIdForEntry(const std::string& entryId) {
    std::string id = entryId;
    for (const char* prefix : {"bundled:", "user:"}) {
        const std::string p(prefix);
        if (id.rfind(p, 0) == 0) {
            id = id.substr(p.size());
            break;
        }
    }
    // "/" would make the id awkward in JSON keys; keep it readable with '-'.
    std::replace(id.begin(), id.end(), '/', '-');
    return id;
}

void Catalog::setEntries(const std::vector<LibraryEntry>& entries) {
    entries_ = entries;
    songs_.clear();
    songs_.reserve(entries_.size());
    std::unordered_set<std::string> usedIds;

    for (std::size_t i = 0; i < entries_.size(); ++i) {
        const LibraryEntry& entry = entries_[i];
        InfoExtras extras = readInfoExtras(entry.directory);

        SongItem item;
        item.id = songIdForEntry(entry.id);
        if (item.id.empty()) item.id = entry.id;
        if (item.id.empty()) item.id = "song-" + std::to_string(i + 1);
        if (usedIds.count(item.id) != 0) {
            // A user import can share the folder name of a bundled song; fall
            // back to the full library id (always unique), then a numeric suffix.
            const std::string full = entry.id.empty() ? item.id : entry.id;
            if (usedIds.count(full) == 0) {
                item.id = full;
            } else {
                int suffix = 2;
                std::string candidate;
                do {
                    candidate = full + "#" + std::to_string(suffix++);
                } while (usedIds.count(candidate) != 0);
                item.id = candidate;
            }
        }
        usedIds.insert(item.id);

        item.title = !entry.meta.title.empty() ? entry.meta.title : extras.title;
        if (item.title.empty()) item.title = entry.directory.filename().string();
        item.artist = !entry.meta.artist.empty() ? entry.meta.artist : extras.artist;
        if (item.artist.empty()) item.artist = extras.artist;
        item.illustrator = !extras.illustrator.empty() ? extras.illustrator : entry.meta.illustrator;
        if (item.illustrator.empty()) item.illustrator = entry.meta.illustrator;
        item.charter = !extras.charter.empty() ? extras.charter : entry.meta.charter;
        if (item.charter.empty()) item.charter = entry.meta.charter;

        item.coverPath = entry.imagePath;
        item.audioPath = entry.audioPath;
        item.chartPath = entry.chartPath;
        item.libraryEntryId = entry.id;
        item.libraryIndex = static_cast<int>(i);

        // ---- real chart difficulty + its raw constant -----------------------
        // A package ships exactly one chart, so exactly one difficulty is real.
        // Source priority for the difficulty label:
        //   1. info.yml/yaml `level:` (merged into extras.levelDifficulty; raw
        //      wins) or the info.txt `Level:` label,
        //   2. the chart META `level:` label,
        //   3. fallback IN for a bare package.
        // Constant priority: raw info.yml `difficulty:` -> info.txt XXRanking ->
        // info.txt Level number -> META difficulty -> 1.
        Difficulty actual = Difficulty::IN;
        if (extras.levelDifficulty.has_value()) {
            actual = *extras.levelDifficulty;
        } else if (const auto metaLabel = difficultyTokenFromLevel(entry.meta.level)) {
            actual = *metaLabel;
        }
        const std::size_t actualIndex = static_cast<std::size_t>(difficultyIndex(actual));

        double actualRanking = 0.0;
        bool haveRanking = false;
        auto takeRanking = [&](const std::optional<double>& value) {
            if (haveRanking || !value.has_value() || !std::isfinite(*value) || *value <= 0.0) return;
            actualRanking = *value;
            haveRanking = true;
        };
        takeRanking(extras.chartDifficulty);
        takeRanking(extras.ranking[actualIndex]);
        takeRanking(extras.level);
        if (!haveRanking && entry.meta.hasDifficulty && std::isfinite(entry.meta.difficulty) &&
            entry.meta.difficulty > 0.0) {
            actualRanking = entry.meta.difficulty;
            haveRanking = true;
        }
        if (!haveRanking) actualRanking = 1.0;

        item.available = {false, false, false, false};
        item.available[actualIndex] = true;
        item.ranking = {0.0, 0.0, 0.0, 0.0};
        item.ranking[actualIndex] = actualRanking;
        item.sliceAudioStart = extras.sliceAudioStart.has_value() ? *extras.sliceAudioStart : 0.0;
        if (!std::isfinite(item.sliceAudioStart) || item.sliceAudioStart < 0.0) item.sliceAudioStart = 0.0;

        std::error_code ec;
        item.playable = entry.valid && !item.chartPath.empty() && std::filesystem::is_regular_file(item.chartPath, ec);
        songs_.push_back(std::move(item));
    }
}

const SongItem* Catalog::at(int index) const noexcept {
    if (index < 0 || index >= static_cast<int>(songs_.size())) return nullptr;
    return &songs_[static_cast<std::size_t>(index)];
}

int Catalog::indexOfSong(std::string_view songId) const noexcept {
    for (std::size_t i = 0; i < songs_.size(); ++i) {
        if (songs_[i].id == songId) return static_cast<int>(i);
    }
    return -1;
}

int Catalog::findByQuery(std::string_view query) const noexcept {
    const std::string q = toLowerAscii(trimCopy(query));
    if (q.empty()) return -1;

    // 1) exact title / id / library id
    for (std::size_t i = 0; i < songs_.size(); ++i) {
        const SongItem& song = songs_[i];
        if (toLowerAscii(song.title) == q || toLowerAscii(song.id) == q ||
            toLowerAscii(song.libraryEntryId) == q) {
            return static_cast<int>(i);
        }
    }
    // 2) prefix of title / id / library id
    for (std::size_t i = 0; i < songs_.size(); ++i) {
        const SongItem& song = songs_[i];
        const std::string title = toLowerAscii(song.title);
        const std::string id = toLowerAscii(song.id);
        if (title.rfind(q, 0) == 0 || id.rfind(q, 0) == 0) return static_cast<int>(i);
    }
    // 3) substring of title / id / artist / library id
    for (std::size_t i = 0; i < songs_.size(); ++i) {
        const SongItem& song = songs_[i];
        if (toLowerAscii(song.title).find(q) != std::string::npos ||
            toLowerAscii(song.id).find(q) != std::string::npos ||
            toLowerAscii(song.artist).find(q) != std::string::npos ||
            toLowerAscii(song.libraryEntryId).find(q) != std::string::npos) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

std::vector<int> Catalog::order(SortMode mode, Difficulty currentDifficulty) const {
    std::vector<int> indices(songs_.size());
    for (std::size_t i = 0; i < indices.size(); ++i) indices[i] = static_cast<int>(i);
    if (songs_.size() < 2) return indices;

    // Default: strictly the LibraryEntry order. community-* packages sort before
    // the bundled originals by id, so "人是猫" (community-01-renshimao) is first
    // when present; no name pinning is applied.
    if (mode == SortMode::Default) return indices;


    if (mode == SortMode::Difficulty) {
        // Each song ships one real difficulty; when the selected difficulty is not
        // that song's, sort by the song's own real constant instead of an
        // unavailable (zero) slot.
        auto constantFor = [&](int index) {
            const SongItem& song = songs_[static_cast<std::size_t>(index)];
            if (song.hasDifficulty(currentDifficulty)) {
                return song.ranking[static_cast<std::size_t>(difficultyIndex(currentDifficulty))];
            }
            return song.ranking[static_cast<std::size_t>(difficultyIndex(song.defaultDifficulty()))];
        };
        std::stable_sort(indices.begin(), indices.end(), [&](int a, int b) {
            const double ra = constantFor(a);
            const double rb = constantFor(b);
            if (ra != rb) return ra > rb;
            return a < b;
        });
    } else {
        std::stable_sort(indices.begin(), indices.end(), [&](int a, int b) {
            const std::string& ta = songs_[static_cast<std::size_t>(a)].title;
            const std::string& tb = songs_[static_cast<std::size_t>(b)].title;
            if (ta != tb) return ta < tb;
            return a < b;
        });
    }
    return indices;
}

} // namespace rb::phigros
