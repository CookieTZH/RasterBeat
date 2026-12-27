#include "rechigros/app/Screens.hpp"

#include "rechigros/app/ScreenCommon.hpp"
#include "rechigros/app/UiLayout.hpp"
#include "rechigros/platform/FileSystem.hpp"
#include "rechigros/render/asset/TextureCache.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#ifndef RECHIGROS_VERSION
# define RECHIGROS_VERSION "dev"
#endif

namespace rechigros::app {
namespace {

constexpr double kHoldBeforeSlide = 0.90;
constexpr double kSlideDuration = 0.50;
constexpr double kRevealDuration = 0.40;
constexpr double kTotalDuration = 2.60;
constexpr double kFadeOutDuration = 0.25;

constexpr float kFirstIcon = 112.0F;
constexpr float kRechigrosIcon = 76.0F;
constexpr float kFirstStartX = (ui::kDesignWidth - kFirstIcon) * 0.5F;
constexpr float kFirstFinalX = 260.5F;
constexpr float kSecondX = 394.5F;

float clamp01(float value) {
  return std::clamp(value, 0.0F, 1.0F);
}

float easeOutCubic(float value) {
  const float inverse = 1.0F - clamp01(value);
  return 1.0F - inverse * inverse * inverse;
}

ui::Color withOpacity(float opacity, std::uint32_t rgb) {
  const auto alpha = static_cast<std::uint32_t>(clamp01(opacity) * 255.0F + 0.5F);
  return (alpha << 24U) | (rgb & 0x00FFFFFFU);
}

void drawIcon(ui::Paint* drawList, const ui::Canvas& canvas, const ui::Box& box,
    const std::uint64_t texture, int textureWidth, int textureHeight, float opacity) {
  if (texture == 0 || textureWidth <= 0 || textureHeight <= 0 || opacity <= 0.0F) return;
  ui::drawImage(drawList, ui::toPixels(canvas, box), texture, textureWidth, textureHeight,
      ui::ImageFit::FitCenter, withOpacity(opacity, 0x00FFFFFFU));
}

} // namespace

void drawSplashScreen(AppContext& context) {
  if (context.splashStartSec < 0.0) context.splashStartSec = context.nowSec;
  const double elapsed = context.nowSec - context.splashStartSec;

  const ui::Canvas canvas = ui::canvas();
  ui::Paint* drawList = ui::paint();
  const ui::Point viewport(canvas.viewport.x, canvas.viewport.y);
  drawList->fillRect(ui::Point(0.0F, 0.0F), viewport, ui::argb(0xFF000000U));

  const float appear = clamp01(static_cast<float>(elapsed / 0.25));
  const float slideProgress = easeOutCubic(
      static_cast<float>((elapsed - kHoldBeforeSlide) / kSlideDuration));
  const float reveal = clamp01(
      static_cast<float>((elapsed - kHoldBeforeSlide - 0.05) / kRevealDuration));

  const float firstX = kFirstStartX + (kFirstFinalX - kFirstStartX) * slideProgress;
  const ui::Box firstBox{firstX, 118.0F, firstX + kFirstIcon, 118.0F + kFirstIcon};
  const ui::Box secondBox{kSecondX, 136.0F, kSecondX + kRechigrosIcon,
      136.0F + kRechigrosIcon};

  const auto firstTexture =
      context.textures.textureFor(platform::assetRoot() / "app/rasterbeat_icon.png", 512);
  drawIcon(drawList, canvas, firstBox, firstTexture, context.textures.width(firstTexture),
      context.textures.height(firstTexture), appear);

  const auto secondTexture =
      context.textures.textureFor(platform::assetRoot() / "app/icon.png", 512);
  drawIcon(drawList, canvas, secondBox, secondTexture, context.textures.width(secondTexture),
      context.textures.height(secondTexture), appear * reveal);

  const ui::Box infoBox{200.0F, 262.0F, 531.0F, 292.0F};
  ui::PanelStyle infoStyle = ui::rectPanel(ui::argb(0xD90A0A12U), ui::argb(0x55FFFFFFU));
  infoStyle.strokeWidthDp = 0.8F;
  ui::drawPanelShape(drawList, canvas, infoBox, infoStyle);

  static const char* const kDots[] = {"", ".", "..", "..."};
  const std::string version = "RasterBeat  v" + std::string(RECHIGROS_VERSION);
  const std::string loading = "正在载入资源" + std::string(kDots[static_cast<int>(elapsed * 2.2) % 4]);
  ui::TextStyle infoStyleText;
  infoStyleText.sizeDp = 12.5F;
  infoStyleText.color = ui::argb(0xE6FFFFFFU);
  infoStyleText.align = ui::HAlign::Center;
  infoStyleText.valign = ui::VAlign::Middle;
  infoStyleText.paddingLeftDp = 12.0F;
  infoStyleText.paddingRightDp = 12.0F;
  ui::drawLabel(drawList, canvas, infoBox,
      version + "   ·   " + loading, infoStyleText, context.nowSec);

  if (elapsed > kTotalDuration - kFadeOutDuration) {
    const float fade = clamp01(
        static_cast<float>((elapsed - (kTotalDuration - kFadeOutDuration)) / kFadeOutDuration));
    drawList->fillRect(ui::Point(0.0F, 0.0F), viewport,
        ui::argb(static_cast<std::uint32_t>(fade * 255.0F + 0.5F) << 24U));
  }

  if (elapsed >= kTotalDuration) navigateTo(context, Screen::Home);
}

} // namespace rechigros::app
