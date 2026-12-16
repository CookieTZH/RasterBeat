// PhiData.hpp — 界面层需要的数据模型：谱面信息、成绩、玩家、设置、Mod、资源包。
//
// 这些结构只描述「界面要读什么」，与解析 / 存储实现解耦：
//   * 谱面解析仍用 rb::Chart / rb::ChartLibrary；
//   * 判定与结算数据来自 rb::GameSession / rb::PlayResult；
//   * 音符与特效贴图来自 rb::respack::ResourcePack。
//
// 规格来源：phira-reverse/PHIRA_UI_SPEC.md §3、§4.11。
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "PhiAssets.hpp"
#include "PhiUnits.hpp"

namespace rb::phi {

// ---------------------------------------------------------------------------
// 谱面
// ---------------------------------------------------------------------------

/// 曲库 / 歌曲详情页使用的谱面条目。
struct ChartItem {
    std::string id;                  ///< 稳定标识（本地路径哈希或远程 id）
    std::string name;                ///< 曲名
    std::string artist;              ///< 曲师
    std::string charter;             ///< 谱师
    std::string illustrator;         ///< 插画师
    std::string level;               ///< 难度标签文本（"IN Lv.15" / "HD 10"）
    double difficulty = 0.0;         ///< 数值难度（用于排序）
    std::filesystem::path dir;       ///< 谱面目录
    std::filesystem::path chartFile; ///< 谱面文件
    std::filesystem::path audioFile; ///< 音频
    std::filesystem::path coverFile; ///< 插画（可能不存在）
    bool hasIllustration = false;
    bool favorite = false;
};

/// 曲库排序方式（曲库页右上「order」按钮）。
enum class ChartOrder : std::uint8_t { Default, Name, Difficulty, Score, Recent };

/// 曲库筛选（曲库页「filter」按钮）。
struct ChartFilter {
    std::string keyword;             ///< 搜索框关键字（匹配曲名 / 曲师 / 谱师）
    bool favoritesOnly = false;
    bool hasScoreOnly = false;
};

// ---------------------------------------------------------------------------
// 成绩
// ---------------------------------------------------------------------------

/// 评级下标：0..7 = F / C / B / A / S / V / FC / φ。
using RankIndex = int;

/// 单次游玩成绩（结算页与歌曲详情页共用）。
struct Record {
    int score = 0;            ///< 0..1,000,000
    double accuracy = 0.0;    ///< 0..1
    int maxCombo = 0;
    int perfect = 0;
    int good = 0;
    int bad = 0;
    int miss = 0;
    int total = 0;            ///< 判定总数（真实音符数）
    bool fullCombo = false;
    bool allPerfect = false;
    double rks = 0.0;         ///< 单曲 RKS
    std::uint32_t mods = 0;   ///< Mod 位掩码（见 Mods）
    RankIndex rank() const noexcept;  ///< 由 score / fullCombo / allPerfect 推出
};

/// 由判定数计算分数与准确率（prpr/src/judge.rs:215-251）：
///   acc   = (perfect + 0.65 × good) / total
///   score = 全 Perfect ? 1,000,000 : round((0.9 × acc + 0.1 × maxCombo / total) × 1e6)
[[nodiscard]] Record computeRecord(int perfect, int good, int bad, int miss, int maxCombo);

/// 评级规则：φ = 全 Perfect；FC = 无 Bad/Miss；否则按准确率阈值 F/C/B/A/S/V。
[[nodiscard]] RankIndex computeRank(const Record& record) noexcept;

// ---------------------------------------------------------------------------
// Mod
// ---------------------------------------------------------------------------

namespace mods {
inline constexpr std::uint32_t kAutoplay = 1u << 0;
inline constexpr std::uint32_t kFlipX = 1u << 1;
inline constexpr std::uint32_t kFadeIn = 1u << 2;
inline constexpr std::uint32_t kFadeOut = 1u << 3;
inline constexpr std::uint32_t kNightcore = 1u << 4;
inline constexpr std::uint32_t kRainbow = 1u << 5;
inline constexpr std::uint32_t kNoShader = 1u << 6;
} // namespace mods

/// Mod 列表项（Mod 面板）。
struct ModEntry {
    ModId id = ModId::Autoplay;
    std::string name;
    std::string description;
    bool enabled = false;
};

// ---------------------------------------------------------------------------
// 玩家
// ---------------------------------------------------------------------------

struct PlayerInfo {
    std::string name = "Player";
    std::filesystem::path avatarFile;
    double rks = 0.0;
    std::string bio;
    int cleared = 0;      ///< 已通关数
    int fullCombo = 0;
    int allPerfect = 0;
};

// ---------------------------------------------------------------------------
// 设置
// ---------------------------------------------------------------------------

/// 设置页的每一行（行高 0.15，右侧控件 0.26 × 0.1，见 §3.7）。
struct SettingItem {
    enum class Type : std::uint8_t { Toggle, Slider, Choice, Action } type = Type::Toggle;
    std::string id;
    std::string label;
    std::string description;
    bool toggle = false;
    float value = 0.0f;
    float min = 0.0f;
    float max = 1.0f;
    float step = 0.05f;
    std::vector<std::string> choices;
    std::size_t choice = 0;
};

struct Config {
    float musicVolume = 1.0f;
    float sfxVolume = 1.0f;
    float globalSpeed = 1.0f;      ///< 音符流速倍率
    float chartOffset = 0.0f;      ///< 谱面偏移（秒）
    float judgeOffset = 0.0f;      ///< 判定偏移（秒）
    bool preferReducedMotion = false;
    bool showFps = false;
    bool fullscreen = false;
    bool autoplay = false;
    std::string respack;
    std::string language = "zh-CN";
};

// ---------------------------------------------------------------------------
// 资源包
// ---------------------------------------------------------------------------

/// 资源包列表项（资源包页左侧列表 + 右侧预览）。
struct ResPackItem {
    std::string id;
    std::string name;
    std::string author;
    std::string description;
    std::filesystem::path path;
    bool builtin = false;
    bool selected = false;
};

// ---------------------------------------------------------------------------
// 数据访问接口
// ---------------------------------------------------------------------------

/// 界面层通过它读写数据；实现者对接 rb::ChartLibrary、存档文件与配置。
class IDataStore {
public:
    virtual ~IDataStore() = default;

    // 曲库
    [[nodiscard]] virtual const std::vector<ChartItem>& charts() const = 0;
    /// 按关键字 / 筛选 / 排序返回曲库视图。
    [[nodiscard]] virtual std::vector<ChartItem> query(const ChartFilter& filter, ChartOrder order) const = 0;
    /// 导入谱面（目录或 zip），返回导入成功的数量。
    virtual int importCharts(const std::vector<std::filesystem::path>& paths) = 0;
    virtual void setFavorite(const std::string& chartId, bool favorite) = 0;

    // 成绩
    [[nodiscard]] virtual bool recordOf(const std::string& chartId, Record& out) const = 0;
    virtual void saveRecord(const std::string& chartId, const Record& record) = 0;

    // 玩家 / 设置 / 资源包 / Mod
    [[nodiscard]] virtual const PlayerInfo& player() const = 0;
    [[nodiscard]] virtual Config& config() = 0;
    virtual void saveConfig() = 0;
    [[nodiscard]] virtual const std::vector<ResPackItem>& respacks() const = 0;
    virtual void selectRespack(const std::string& id) = 0;
    [[nodiscard]] virtual std::vector<ModEntry> mods() const = 0;
    virtual void setMod(ModId id, bool enabled) = 0;
};

} // namespace rb::phi
