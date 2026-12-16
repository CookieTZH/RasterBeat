// PhiGameView.hpp — 玩法画面：舞台、判定线、音符、打击特效、HUD、暂停与倒计时。
//
// 坐标：全部在「舞台」Phira 单位下（见 PhiUnits::Stage）。
// 判定与计分仍由 rb::GameSession 负责；本接口只管「怎么画、什么时候画」。
//
// 规格来源：phira-reverse/PHIRA_UI_SPEC.md §4。
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "PhiAssets.hpp"
#include "PhiStyle.hpp"
#include "PhiUnits.hpp"
#include "PhiWidgets.hpp"
#include "chart/Chart.hpp"
#include "game/GameSession.hpp"
#include "respack/ResourcePack.hpp"

namespace rb::phi {

// ---------------------------------------------------------------------------
// 度量常量
// ---------------------------------------------------------------------------

/// 音符半宽（单位）= note_scale × 0.13175016；即整宽 ≈ 屏宽的 13.175%。
inline constexpr float kNoteHalfWidth = 0.13175016f;
/// 判定线粗细（单位）。line_reference_y_axis 时为 0.0150 / aspect。
inline constexpr float kLineThickness = 0.0100f;
inline constexpr float kLineThicknessYRef = 0.0150f;
/// 判定线半长 = info.line_length（默认 6.0）× line_length_scale。
inline constexpr float kDefaultLineLength = 6.0f;

/// 音符命中后淡出时长；Bad 判定淡出更久。
inline constexpr float kNoteFadeTime = 0.16f;
inline constexpr float kBadFadeTime = 0.5f;

/// 打击特效尺寸 = hit_fx_scale × note_scale / 5；方块粒子尺寸 = 该值 × 4 / 44；
/// 粒子初速 2.5 × scale、加速度 -6；长条每 0.15s 发射一次。
inline constexpr float kHitFxBaseSize = 1.0f / 5.0f;
inline constexpr float kParticleSizeFactor = 4.0f / 44.0f;
inline constexpr float kParticleSpeed = 2.5f;
inline constexpr float kParticleAccel = -6.0f;
inline constexpr float kHoldFxInterval = 0.15f;

/// 判定窗口（秒）：Perfect / Good / Bad；UP_TOLERANCE；FLICK 判定范围。
inline constexpr double kJudgePerfect = 0.08;
inline constexpr double kJudgeGood = 0.16;
inline constexpr double kJudgeBad = 0.22;
inline constexpr double kUpTolerance = 0.05;
inline constexpr double kFlickRange = 0.8;

/// 状态机时长（prpr/src/scene/game.rs:44-53、180）。
inline constexpr double kBeforeTime = 0.7;    ///< Starting：HUD 自上方滑入
inline constexpr double kWaitTime = 0.5;      ///< 音乐结束后等待
inline constexpr double kAfterTime = 0.7;     ///< Ending：HUD 淡出
inline constexpr double kEndingTail = 0.3;    ///< Ending 尾部
inline constexpr float kPauseClickInterval = 0.7f;  ///< 双击暂停的两次点击间隔
inline constexpr double kResumeRewind = 3.0;  ///< 继续时回退 3 秒
inline constexpr double kResumeCountdown = 3.0;  ///< 倒计时 3 → 1

/// HUD 常量（game.rs:388-549）。eps = 0.02 / aspect；top = -1 / aspect（舞台内 y 向上为负）。
inline constexpr float kHudMargin = 0.03f;
inline constexpr float kHudEpsBase = 0.02f;
inline constexpr float kHudScoreSize = 0.8f;
inline constexpr float kHudAccSize = 0.4f;
inline constexpr float kHudAccOffset = 0.07f;
inline constexpr float kHudComboSize = 1.0f;
inline constexpr float kHudComboLabelSize = 0.4f;
inline constexpr float kHudInfoSize = 0.5f;
inline constexpr float kHudInfoMaxWidth = 0.8f;
inline constexpr float kHudPauseBarWidth = 0.015f;
inline constexpr float kHudPauseBarHeight = 0.048f;   ///< pause_w × 3.2
inline constexpr float kHudPauseHitRadius = 0.05f;
inline constexpr float kHudBarHalfWidth = 0.003f;     ///< 进度条游标半宽

/// 暂停面板（game.rs:554-661）：三个图标，中心 x = -0.17 / 0 / +0.17，图标半边长 0.06。
inline constexpr float kPauseIconHalf = 0.06f;
inline constexpr float kPauseIconSpacing = 0.17f;   ///< s × 2 + w = 0.12 + 0.05
inline constexpr float kPauseDim = 0.6f;

// ---------------------------------------------------------------------------
// 坐标换算（rb::Chart → 舞台单位）
// ---------------------------------------------------------------------------

/// 判定线横坐标：LineState.x 是「相对中心的屏宽偏移」→ 单位 = × 2。
[[nodiscard]] inline float lineXUnit(double lineXScreenWidths) noexcept { return static_cast<float>(lineXScreenWidths * 2.0); }

/// 判定线纵坐标：LineState.y 是「相对中心的屏高偏移，向上为正」→ 单位 = -y × 2 / aspect。
[[nodiscard]] inline float lineYUnit(double lineYScreenHeights, float aspect) noexcept {
    return static_cast<float>(-lineYScreenHeights * 2.0 / aspect);
}

/// 音符横坐标：line.x + positionX × kPgrWidth（屏宽）→ 单位 × 2。
[[nodiscard]] inline float noteXUnit(double lineXScreenWidths, double notePositionX) noexcept {
    return static_cast<float>((lineXScreenWidths + notePositionX * static_cast<double>(rb::kPgrWidth)) * 2.0);
}

/// 音符到判定线的纵向距离（单位）：(floorPosition - 当前 floor) × speed / aspect 的对应换算由实现完成；
/// 这里给出 Phira 的通用形式：dy = (note.floorPosition - line.floorAt(t)) × speed ÷ aspect（半屏高 → 单位）。
[[nodiscard]] inline float noteDistanceUnit(double noteFloor, double lineFloorNow, double speed, float aspect) noexcept {
    return static_cast<float>((noteFloor - lineFloorNow) * speed / aspect);
}

// ---------------------------------------------------------------------------
// 状态
// ---------------------------------------------------------------------------

enum class GameState : std::uint8_t {
    Starting,     ///< 0.7s：HUD 从上方滑入
    BeforeMusic,  ///< 等待音乐起点（回退到负时间时）
    Playing,
    Ending,       ///< track_length + 0.5s 等待 + 0.7s 淡出 + 0.3s 收尾
};

/// 判定线颜色规则（game.rs:1028-1037）：
///   counts = [perfect, good, bad, miss]
///   bad + miss == 0 且开启 AP/FC 指示 → (good == 0 ? color_perfect : color_good)
///   否则 → 白色；最后整体 alpha × res.alpha。
[[nodiscard]] inline Color judgeLineColor(const int counts[4], bool apFcIndicator, Color colorPerfect, Color colorGood) noexcept {
    if (apFcIndicator && counts[2] + counts[3] == 0) {
        return counts[1] == 0 ? colorPerfect : colorGood;
    }
    return Color::white();
}

/// HUD 每帧状态（由 GameSession 填好后交给视图）。
struct HudState {
    int score = 0;               ///< 0..1,000,000，7 位定宽（PGR 数字体）
    int combo = 0;
    double accuracy = 0.0;       ///< 实时准确率 0..1
    int counts[4] = {0, 0, 0, 0};  ///< perfect / good / bad / miss
    double time = 0.0;           ///< 当前播放时间（秒）
    double trackLength = 0.0;
    float hudProgress = 1.0f;    ///< 状态机给出的入场进度 p（0→1）
    bool showAccuracy = true;
    bool autoplay = false;
    std::string songName;
    std::string levelText;
};

// ---------------------------------------------------------------------------
// 视图接口
// ---------------------------------------------------------------------------

/// 玩法画面视图。实现者持有舞台、贴图与特效状态。
class IGameView {
public:
    virtual ~IGameView() = default;

    /// 绑定谱面与资源包；可重复调用（重试时）。
    virtual void setChart(const rb::Chart& chart, const rb::respack::ResourcePack& pack) = 0;
    /// 绑定判定会话（分数、连击、判定事件来源）。
    virtual void setSession(rb::GameSession* session) = 0;

    [[nodiscard]] virtual Stage stage() const = 0;
    [[nodiscard]] virtual GameState state() const = 0;

    virtual void update(double t, double dt) = 0;
    /// 绘制顺序（§4.2）：
    ///   1. 背景插画（裁剪铺满舞台）+ 压暗；
    ///   2. 谱面层：按判定线顺序绘制，每条线先画线再画其音符；
    ///      音符绘制顺序 Hold → Drag → Click → Flick；
    ///   3. 打击特效与粒子；
    ///   4. 屏幕特效（后处理）；
    ///   5. HUD（分数 / 连击 / 曲名 / 难度 / 进度条 / 暂停键）；
    ///   6. 暂停面板 / 倒计时遮罩。
    virtual void render(ICanvas& canvas, double t) = 0;

    /// 输入：舞台内的触摸坐标需先换算成舞台单位。
    virtual bool touch(const Touch& touch, double t) = 0;

    // --- 暂停 ---
    virtual void pause() = 0;
    /// 继续：时间回退 3 秒 + 3 秒倒计时（倒计时期间全屏遮罩 alpha = 1 - dt/3，数字 size 1.0 居中）。
    virtual void resume() = 0;
    virtual void retry() = 0;
    [[nodiscard]] virtual bool paused() const = 0;
};

// ---------------------------------------------------------------------------
// 屏幕特效（后处理着色器清单，prpr/src/core/effect.rs:10-22）
// ---------------------------------------------------------------------------

enum class ScreenEffect : std::uint8_t {
    Chromatic,   ///< chromatic：色差
    CircleBlur,  ///< circleBlur：圆形模糊
    Fisheye,     ///< fisheye：鱼眼
    Glitch,      ///< glitch：故障
    Grayscale,   ///< grayscale：灰度
    Noise,       ///< noise：噪点
    Pixel,       ///< pixel：像素化
    RadialBlur,  ///< radialBlur：径向模糊
    Shockwave,   ///< shockwave：冲击波
    Vignette,    ///< vignette：暗角
};
inline constexpr int kScreenEffectCount = 10;

/// 屏幕特效参数（强度 0..1，持续时间由谱面事件给出）。
struct ScreenEffectParams {
    ScreenEffect effect = ScreenEffect::Chromatic;
    float intensity = 1.0f;
    float duration = 0.5f;
};

} // namespace rb::phi
