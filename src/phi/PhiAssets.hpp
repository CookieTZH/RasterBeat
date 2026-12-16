// PhiAssets.hpp — UI 图标 / 评级 / Mod 图标 / 音效 / 字体的清单与加载接口。
//
// 注意：Phira 的素材是 GPL-3.0 项目资产，本仓库【不得直接拷贝】；
// 这里只固定「需要哪些资源、怎么用」，具体贴图由 RasterBeat 自行绘制或替换。
// 音符、打击特效等贴图仍走 rb::respack::ResourcePack，不在本文件范围内。
//
// 规格来源：phira-reverse/PHIRA_UI_SPEC.md §6.1。
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "PhiUnits.hpp"
#include "render/Texture.hpp"

namespace rb::phi {

/// UI 图标（单色 / 白色为主，绘制时 Fit 进目标矩形并按需染色）。
enum class IconId : std::uint8_t {
    Back, Close, Play, Download, Retry, Resume, Proceed, Menu, Info, Edit, Mod, Settings, Message, Search, Order,
    Filter, Plus, Select, Delete, Export, Question, Language, User, Leaderboard, Medal, Respack, Heart,
    HeartOutline, Star, StarOutline, CloudCheck, CloudNone, Multiplayer, Abstract, Icon, Player,
    // 消息条四色图标（顺序与 MessageKind 一致：Info / Warn / Ok / Error）
    MsgInfo, MsgWarn, MsgOk, MsgError,
};

/// 评级图标。顺序固定为 [F, C, B, A, S, V, FC, φ]，与 RankIndex 对应。
enum class RankId : std::uint8_t { F = 0, C, B, A, S, V, Fc, Phi };
inline constexpr int kRankCount = 8;

/// Mod 图标（assets/mod/*.png）。
enum class ModId : std::uint8_t { Autoplay, FlipX, FadeIn, FadeOut, Nightcore, Rainbow, NoShader };

/// UI 音效。
enum class SfxId : std::uint8_t {
    Button,       ///< 普通按钮
    ButtonLarge,  ///< 大按钮（开始游戏、继续）
    Switch,       ///< 列表 / 标签切换
    Click,        ///< 点击音符
    Drag,         ///< 拖拽音符
    Flick,        ///< 划键音符
    Ending,       ///< 结算 BGM
};

/// 资源提供者。实现者负责从磁盘加载并缓存。
class IAssetProvider {
public:
    virtual ~IAssetProvider() = default;

    /// 取图标贴图；未加载时返回 nullptr（调用方应画占位或跳过）。
    [[nodiscard]] virtual const rb::Texture* icon(IconId id) = 0;
    [[nodiscard]] virtual const rb::Texture* rank(RankId id) = 0;
    [[nodiscard]] virtual const rb::Texture* modIcon(ModId id) = 0;

    /// 播放 UI 音效（可带音量 / 音高）。
    virtual void playSfx(SfxId id, float volume = 1.0f, float pitch = 1.0f) = 0;

    /// 字体是否已就绪（FontId 定义见 PhiUnits.hpp）。Renderer 需扩展字体槽。
    [[nodiscard]] virtual bool hasFont(FontId font) const = 0;
};

/// 图标在资源目录中的建议文件名（不含扩展名），便于批量生成占位图。
[[nodiscard]] constexpr std::string_view iconAssetName(IconId id) noexcept {
    switch (id) {
    case IconId::Back: return "back";
    case IconId::Close: return "close";
    case IconId::Play: return "play";
    case IconId::Download: return "download";
    case IconId::Retry: return "retry";
    case IconId::Resume: return "resume";
    case IconId::Proceed: return "proceed";
    case IconId::Menu: return "menu";
    case IconId::Info: return "info";
    case IconId::Edit: return "edit";
    case IconId::Mod: return "mod";
    case IconId::Settings: return "settings";
    case IconId::Message: return "message";
    case IconId::Search: return "search";
    case IconId::Order: return "order";
    case IconId::Filter: return "filter";
    case IconId::Plus: return "plus";
    case IconId::Select: return "select";
    case IconId::Delete: return "delete";
    case IconId::Export: return "export";
    case IconId::Question: return "question";
    case IconId::Language: return "language";
    case IconId::User: return "user";
    case IconId::Leaderboard: return "leaderboard";
    case IconId::Medal: return "medal";
    case IconId::Respack: return "respack";
    case IconId::Heart: return "heart";
    case IconId::HeartOutline: return "heart_outline";
    case IconId::Star: return "star";
    case IconId::StarOutline: return "star_outline";
    case IconId::CloudCheck: return "cloud_check";
    case IconId::CloudNone: return "cloud_none";
    case IconId::Multiplayer: return "multiplayer";
    case IconId::Abstract: return "abstract";
    case IconId::Icon: return "icon";
    case IconId::Player: return "player";
    case IconId::MsgInfo: return "info";
    case IconId::MsgWarn: return "warn";
    case IconId::MsgOk: return "ok";
    case IconId::MsgError: return "error";
    }
    return "unknown";
}

[[nodiscard]] constexpr std::string_view rankAssetName(RankId id) noexcept {
    switch (id) {
    case RankId::F: return "F";
    case RankId::C: return "C";
    case RankId::B: return "B";
    case RankId::A: return "A";
    case RankId::S: return "S";
    case RankId::V: return "V";
    case RankId::Fc: return "FC";
    case RankId::Phi: return "phi";
    }
    return "F";
}

[[nodiscard]] constexpr std::string_view modAssetName(ModId id) noexcept {
    switch (id) {
    case ModId::Autoplay: return "autoplay";
    case ModId::FlipX: return "flip_x";
    case ModId::FadeIn: return "fade_in";
    case ModId::FadeOut: return "fade_out";
    case ModId::Nightcore: return "nightcore";
    case ModId::Rainbow: return "rainbow";
    case ModId::NoShader: return "no-shader";
    }
    return "autoplay";
}

} // namespace rb::phi
