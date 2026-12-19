#include "phigros/Records.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

namespace rb::phigros {
namespace {

using Json = nlohmann::json;

int clampScore(int score) noexcept {
    return std::clamp(score, 0, 1000000);
}

double clampAccuracy(double accuracy) noexcept {
    if (!std::isfinite(accuracy)) return 0.0;
    return std::clamp(accuracy, 0.0, 100.0);
}

int difficultyFromKey(std::string_view key) noexcept {
    const std::string lower = toLowerAscii(key);
    if (lower == "ez" || lower == "0") return 0;
    if (lower == "hd" || lower == "1") return 1;
    if (lower == "in" || lower == "2") return 2;
    if (lower == "at" || lower == "3") return 3;
    return -1;
}

bool readFile(const std::filesystem::path& path, std::string& out) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return false;
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::ostringstream buffer;
    buffer << file.rdbuf();
    out = buffer.str();
    if (out.size() >= 3 && static_cast<unsigned char>(out[0]) == 0xEF &&
        static_cast<unsigned char>(out[1]) == 0xBB && static_cast<unsigned char>(out[2]) == 0xBF) {
        out.erase(0, 3);
    }
    return true;
}

bool writeFileAtomically(const std::filesystem::path& target, const std::string& content) {
    std::error_code ec;
    const std::filesystem::path parent = target.parent_path();
    if (!parent.empty()) std::filesystem::create_directories(parent, ec);

    const std::filesystem::path tmp = target.string() + ".tmp";
    {
        std::ofstream file(tmp, std::ios::binary | std::ios::trunc);
        if (file) {
            file.write(content.data(), static_cast<std::streamsize>(content.size()));
            file.flush();
            if (file.good()) {
                file.close();
                std::filesystem::rename(tmp, target, ec);
                if (!ec) return true;
                // Windows rename() refuses to replace an existing file in some
                // implementations: remove the old target and retry.
                std::error_code removeEc;
                std::filesystem::remove(target, removeEc);
                ec.clear();
                std::filesystem::rename(tmp, target, ec);
                if (!ec) return true;
                std::filesystem::remove(tmp, removeEc);
            } else {
                file.close();
            }
        }
        std::error_code cleanupEc;
        std::filesystem::remove(tmp, cleanupEc);
    }

    // Last resort: direct truncating write (non-atomic, but better than losing
    // the result when rename is unavailable).
    std::ofstream direct(target, std::ios::binary | std::ios::trunc);
    if (!direct) return false;
    direct.write(content.data(), static_cast<std::streamsize>(content.size()));
    direct.flush();
    return direct.good();
}

void readRecordObject(const Json& value, DifficultyRecord& out) {
    if (!value.is_object()) return;
    bool played = false;
    auto playedIt = value.find("played");
    if (playedIt != value.end()) {
        if (playedIt->is_boolean()) {
            played = playedIt->get<bool>();
        } else if (playedIt->is_number()) {
            played = playedIt->get<double>() != 0.0;
        } else if (playedIt->is_string()) {
            const std::string text = toLowerAscii(playedIt->get<std::string>());
            played = (text == "true" || text == "1" || text == "yes");
        }
    }
    int score = 0;
    auto scoreIt = value.find("score");
    if (scoreIt != value.end()) {
        if (scoreIt->is_number()) {
            score = clampScore(static_cast<int>(std::llround(scoreIt->get<double>())));
        } else if (scoreIt->is_string()) {
            try {
                score = clampScore(std::stoi(scoreIt->get<std::string>()));
            } catch (...) {
                score = 0;
            }
        }
    }
    double accuracy = 0.0;
    auto accuracyIt = value.find("accuracy");
    if (accuracyIt != value.end()) {
        if (accuracyIt->is_number()) {
            accuracy = clampAccuracy(accuracyIt->get<double>());
        } else if (accuracyIt->is_string()) {
            try {
                accuracy = clampAccuracy(std::stod(accuracyIt->get<std::string>()));
            } catch (...) {
                accuracy = 0.0;
            }
        }
    }
    if (!played) return; // unplayed entries are equivalent to a missing key
    out.played = true;
    out.score = score;
    out.accuracy = accuracy;
}

void readSongObject(const Json& value, SongRecord& out) {
    if (!value.is_object()) return;
    for (auto it = value.begin(); it != value.end(); ++it) {
        const int index = difficultyFromKey(it.key());
        if (index < 0) continue;
        readRecordObject(it.value(), out.difficulty[static_cast<std::size_t>(index)]);
    }
}

} // namespace

const std::vector<DemoSeed>& demoSeeds() {
    static const std::vector<DemoSeed> seeds = {
        {"人是猫", "community-renshimao", Difficulty::IN, 987654, 98.76},
        {"Neon Raster", "neon-raster", Difficulty::IN, 1000000, 100.00},
        {"Signal Horizon", "signal-horizon", Difficulty::IN, 994321, 99.43},
        // Glass Current covers the public 3-song clone (no community packages):
        // `--song "Glass Current" --difficulty in --demo-records` shows a played
        // score there as well.
        {"Glass Current", "glass-current", Difficulty::IN, 987654, 98.76},
        // HD seed: query empty -> matched by id only, so it cannot select the
        // IN song whose title also starts with "Chronologika".
        {"", "community-08-chronologika-hd", Difficulty::HD, 976543, 97.65},
    };
    return seeds;
}

std::string Records::formatScore(int score) {
    const int clamped = clampScore(score);
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%07d", clamped);
    return std::string(buffer);
}

std::string Records::formatAccuracy(double accuracy) {
    const double clamped = clampAccuracy(accuracy);
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%05.2f%%", clamped);
    return std::string(buffer);
}

Records Records::load(const std::filesystem::path& prefDir, std::string* loadError) {
    Records records;
    records.directory_ = prefDir;
    if (loadError) loadError->clear();
    if (prefDir.empty()) return records;

    std::string text;
    if (!readFile(records.filePath(), text)) return records; // missing -> empty
    if (text.empty()) return records;

    Json root = Json::parse(text, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        if (loadError) *loadError = "records.json is not valid JSON; starting with empty records";
        return records;
    }

    const Json* table = nullptr;
    auto recordsIt = root.find("records");
    if (recordsIt != root.end() && recordsIt->is_object()) {
        table = &*recordsIt;
    } else if (root.find("version") == root.end()) {
        // Tolerate a bare { songId: { "IN": {...} } } map.
        table = &root;
    }
    if (!table) {
        if (loadError) *loadError = "records.json has no 'records' object; starting with empty records";
        return records;
    }

    for (auto it = table->begin(); it != table->end(); ++it) {
        if (it.key().empty() || !it.value().is_object()) continue;
        SongRecord song;
        readSongObject(it.value(), song);
        bool any = false;
        for (const DifficultyRecord& d : song.difficulty) any = any || d.played;
        if (any) records.records_[it.key()] = song;
    }
    return records;
}

std::filesystem::path Records::filePath() const {
    if (directory_.empty()) return {};
    return directory_ / "records.json";
}

void Records::setDirectory(const std::filesystem::path& prefDir) {
    directory_ = prefDir;
}

bool Records::save() const {
    const std::filesystem::path target = filePath();
    if (target.empty()) return false;

    Json root;
    root["version"] = 1;
    Json table = Json::object();
    // Stable output order (song id ascending) so the file diff is readable.
    std::vector<std::string> songIds;
    songIds.reserve(records_.size());
    for (const auto& [id, song] : records_) songIds.push_back(id);
    std::sort(songIds.begin(), songIds.end());
    for (const std::string& id : songIds) {
        const SongRecord& song = records_.at(id);
        Json songJson = Json::object();
        for (int d = 0; d < kDifficultyCount; ++d) {
            const DifficultyRecord& rec = song.difficulty[static_cast<std::size_t>(d)];
            if (!rec.played) continue;
            songJson[difficultyLabel(difficultyFromIndex(d))] = {
                {"played", true},
                {"score", clampScore(rec.score)},
                {"accuracy", std::round(clampAccuracy(rec.accuracy) * 100.0) / 100.0},
            };
        }
        if (!songJson.empty()) table[id] = std::move(songJson);
    }
    root["records"] = std::move(table);
    const std::string content = root.dump(2) + "\n";
    return writeFileAtomically(target, content);
}

void Records::clear() {
    records_.clear();
    demo_.clear();
}

void Records::set(const std::string& songId, Difficulty difficulty, int score, double accuracy) {
    if (songId.empty()) return;
    const int index = difficultyIndex(difficulty);
    if (index < 0 || index >= kDifficultyCount) return;
    DifficultyRecord& rec = records_[songId].difficulty[static_cast<std::size_t>(index)];
    rec.played = true;
    rec.score = clampScore(score);
    rec.accuracy = clampAccuracy(accuracy);
}

bool Records::recordResult(const std::string& songId, Difficulty difficulty, int score, double accuracy) {
    if (songId.empty()) return false;
    const int index = difficultyIndex(difficulty);
    if (index < 0 || index >= kDifficultyCount) return false;

    // A real result replaces the demo overlay for this song+difficulty.
    auto demoIt = demo_.find(songId);
    if (demoIt != demo_.end()) {
        demoIt->second.difficulty[static_cast<std::size_t>(index)] = DifficultyRecord{};
        bool any = false;
        for (const DifficultyRecord& d : demoIt->second.difficulty) any = any || d.played;
        if (!any) demo_.erase(demoIt);
    }
    set(songId, difficulty, score, accuracy);
    return save();
}

bool Records::seedDemo(const Catalog* catalog, bool persist) {
    for (const DemoSeed& seed : demoSeeds()) {
        std::string songId;
        if (catalog) {
            // Resolve the seed by title / id / substring first (works whatever
            // the package folder is called), then by the fallback song id.
            const int index = catalog->findByQuery(seed.songQuery);
            if (index >= 0) {
                songId = catalog->songs()[static_cast<std::size_t>(index)].id;
            } else if (catalog->indexOfSong(seed.fallbackId) >= 0) {
                songId = seed.fallbackId;
            }
        }
        if (songId.empty()) songId = seed.fallbackId;
        if (songId.empty()) continue;
        const int index = difficultyIndex(seed.difficulty);
        DifficultyRecord rec;
        rec.played = true;
        rec.score = clampScore(seed.score);
        rec.accuracy = clampAccuracy(seed.accuracy);
        demo_[songId].difficulty[static_cast<std::size_t>(index)] = rec;
        if (persist) {
            records_[songId].difficulty[static_cast<std::size_t>(index)] = rec;
        }
    }
    if (persist) return save();
    return true;
}

DifficultyRecord Records::get(const std::string& songId, Difficulty difficulty) const {
    const int index = difficultyIndex(difficulty);
    if (songId.empty() || index < 0 || index >= kDifficultyCount) return {};
    const std::size_t slot = static_cast<std::size_t>(index);
    auto demoIt = demo_.find(songId);
    if (demoIt != demo_.end() && demoIt->second.difficulty[slot].played) {
        return demoIt->second.difficulty[slot];
    }
    auto it = records_.find(songId);
    if (it != records_.end()) return it->second.difficulty[slot];
    return {};
}

bool Records::has(const std::string& songId, Difficulty difficulty) const {
    return get(songId, difficulty).played;
}

} // namespace rb::phigros
