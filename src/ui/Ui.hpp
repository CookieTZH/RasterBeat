#pragma once

// Fluent 3 immediate-mode controls for RasterBeat.
//
// UiContext is an immediate-mode layer on top of rb::Renderer: call it every
// frame in the same order as drawing. Widgets are identified by a stable string
// id ("library.card.3", "nav.settings", ...); hover/press/selection animations
// and scroll positions are kept in UiContext across frames, keyed by that id.
// IDs must be unique among widgets visible in the same frame.
//
// Per-frame protocol:
//
//   rb::ui::UiInput in = ...;                 // see below; mouse coords are logical window points
//   ui.beginFrame(in, theme);
//   ui.setModalActive(modalOpen);             // true while a dialog is open -> page widgets ignore input
//   ... draw page with renderer + controls ...
//   if (modalOpen) {
//       if (ui.dialog("settings.dialog", dlgRect, [&] { ...dialog content... }))
//           modalOpen = false;                // scrim click / Escape
//   }
//   ui.drawToasts();                          // call last, on top of everything
//   ui.endFrame();
//
// Input model (feed edges, not accumulated state):
//   in.mouseX/mouseY  cursor position in logical pixels (SDL mouse event x/y)
//   in.mouseDown      left button currently held
//   in.mousePressed   left button went down this frame   (SDL_EVENT_MOUSE_BUTTON_DOWN, button == 1)
//   in.mouseReleased  left button went up this frame     (SDL_EVENT_MOUSE_BUTTON_UP, button == 1)
//   in.wheelY         accumulated SDL_MouseWheelEvent.y for this frame (+ = away from user)
//   in.escapePressed  Escape went down this frame
//   in.enterPressed   Return went down this frame
//   in.time / in.dt   seconds; if time <= 0 UiContext falls back to its own steady clock
//
//   Buttons / toggles / nav / cards / segmented fire on RELEASE inside the
//   control: pressing on a button and releasing outside does NOT trigger it.
//   Sliders and the scrollbar thumb keep tracking while the button is held even
//   when the cursor leaves the control, and finish when the button is released.
//   Slider/segmented/toggle return true when the value changed this frame and
//   write the final value back through the reference parameter.
//
// Theme switching: the app owns the Theme; UiContext takes a reference each
// frame. Reduced motion: set Theme::reduceMotion (e.g. from
// platform::systemPrefersReducedMotion()) and every widget transition snaps.
// Motion curves/durations come from src/core/Motion.hpp (Windows 11 reference
// values): hover / existing elements = PointToPoint (0.55,0.55,0,1) 167 ms,
// press = 83 ms, dialog / toast entrance = Enter (0,0,0,1) 250 ms, exit =
// GentleExit (1,0,1,1) 167 ms, scrim fade = Linear 83 ms.

#include "core/Motion.hpp"
#include "render/Renderer.hpp"
#include "ui/Theme.hpp"

#include <functional>
#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <string_view>

namespace rb::ui {

struct UiInput {
    float mouseX = 0.0f;
    float mouseY = 0.0f;
    bool mouseDown = false;     // left button currently held
    bool mousePressed = false;  // left button went down this frame
    bool mouseReleased = false; // left button went up this frame
    float wheelY = 0.0f;        // wheel delta this frame (+ = away from user / scroll up)
    bool escapePressed = false;
    bool enterPressed = false;
    // Seconds. Set time > 0 to drive animations from the app's own clock;
    // otherwise UiContext uses a monotonic internal clock. dt is only used when
    // time <= 0 (the internal clock derives dt itself).
    double time = 0.0;
    double dt = 0.0;
};

enum class ButtonVariant {
    Primary,   // accent fill, textOnAccent text; main call to action
    Secondary, // card fill + subtle border; default
    Subtle,    // transparent until hovered
    IconOnly,  // transparent, icon centred; use for toolbar / close / pause buttons
    Danger,    // danger-tinted text + border; destructive actions
};

struct ButtonOptions {
    ButtonVariant variant = ButtonVariant::Secondary;
    Icon icon = Icon::None;   // optional icon drawn before the label (or centred for IconOnly)
    bool disabled = false;
    float radius = -1.0f;     // < 0 -> theme.radiusMedium
    float iconSize = 0.0f;    // 0 -> auto (18 for IconOnly, 16 with a label)
    float fontSize = 0.0f;    // 0 -> theme.fontBody
};

enum class ToastKind {
    Info,
    Success,
    Warning,
    Error,
};

struct ToastOptions {
    ToastKind kind = ToastKind::Info;
    double duration = 2.6; // seconds visible before sliding out
};

struct DialogOptions {
    float radius = -1.0f;              // < 0 -> theme.radiusXLarge (16)
    bool dismissOnScrimClick = true;
    bool dismissOnEscape = true;
    float appearScaleFrom = 0.94f;     // card scales from this to 1.0 (Direct Entrance 250 ms)
    float appearOffsetY = 8.0f;        // card slides up from below while appearing
    bool drawShadow = true;
};

class UiContext {
public:
    explicit UiContext(Renderer& renderer);
    ~UiContext();
    UiContext(const UiContext&) = delete;
    UiContext& operator=(const UiContext&) = delete;

    // ------------------------------------------------------------------ frame
    void beginFrame(const UiInput& input, const Theme& theme);
    void endFrame();
    // Call with true before drawing page widgets while a modal dialog is open:
    // page widgets become inert (no hover, no clicks, no wheel). dialog() opens
    // its own input scope for its content; call setModalActive(false) when closed.
    void setModalActive(bool active);
    [[nodiscard]] bool modalActive() const;
    [[nodiscard]] bool inputEnabled() const;

    [[nodiscard]] Renderer& renderer();
    [[nodiscard]] const Theme& theme() const;
    [[nodiscard]] const UiInput& input() const;
    // True when input is enabled and the cursor is inside `rect`. Handy for
    // custom-drawn hover states on top of card()/cardButton().
    [[nodiscard]] bool hovered(const Rect& rect) const;

    // ---------------------------------------------------------------- controls
    // Text button / icon button. Returns true on release inside the button.
    // IconOnly: pass an empty label and ButtonOptions::icon.
    bool button(std::string_view id, const Rect& rect, std::string_view label, const ButtonOptions& options = {});

    // Label + 40x20 pill switch laid out left-to-right inside `rect`; the whole
    // rect is the hit area. `label` may be empty. Returns true when toggled.
    bool toggleSwitch(std::string_view id, const Rect& rect, bool& value, std::string_view label = {},
        bool disabled = false);

    // Horizontal slider inside `rect` (track is inset so the 20 px thumb stays
    // inside; vertical center = rect.centerY). Drag anywhere in the rect; keeps
    // tracking outside while held. step <= 0 = continuous. Returns true if the
    // value changed this frame. `value` is clamped to [min, max].
    bool slider(std::string_view id, const Rect& rect, float& value, float min = 0.0f, float max = 1.0f,
        float step = 0.0f, bool disabled = false);

    // Segmented control (e.g. 深色 / 浅色). `selected` is the index; returns true
    // when the selection changed. Pass {"A", "B", "C"} or a std::span<const
    // std::string_view> for dynamic lists. Selected pill slides with PointToPoint.
    bool segmented(std::string_view id, const Rect& rect, std::initializer_list<std::string_view> options,
        int& selected, bool disabled = false);
    bool segmented(std::string_view id, const Rect& rect, std::span<const std::string_view> options,
        int& selected, bool disabled = false);

    // Sidebar navigation row: icon + label, selected accent bar + tint, hover.
    // `selected` is owned by the app. Returns true when clicked.
    bool navItem(std::string_view id, const Rect& rect, Icon icon, std::string_view label, bool selected,
        bool disabled = false);

    // Non-interactive card surface (fill + 1 px border + soft shadow).
    void card(const Rect& rect, float radius = -1.0f, bool elevated = true);
    // Interactive card background: hover / press / selected states. Returns true
    // when clicked. Draw the card's content yourself afterwards at the same rect
    // (do not call card() again on the same rect).
    bool cardButton(std::string_view id, const Rect& rect, bool selected = false, bool elevated = true,
        float radius = -1.0f);

    // ----------------------------------------------------------------- scrolling
    // beginScroll() updates the wheel / scrollbar drag state for `id`, pushes a
    // clip to `rect`, and returns the current scroll offset (logical px, 0..max).
    // Draw content translated by -scroll, then call endScroll() to pop the clip
    // and draw the scrollbar. Content height is the total height of your rows.
    float beginScroll(std::string_view id, const Rect& rect, float contentHeight, float wheelStep = 56.0f);
    void endScroll();
    // Convenience wrapper:
    //   ui.scrollArea("library.list", listRect, totalHeight, [&](float scrollY) {
    //       for (...) drawRow(listRect.y - scrollY + i * rowH);
    //   });
    template <class F>
    void scrollArea(std::string_view id, const Rect& rect, float contentHeight, F&& content, float wheelStep = 56.0f) {
        const float scrollY = beginScroll(id, rect, contentHeight, wheelStep);
        content(scrollY);
        endScroll();
    }

    // ------------------------------------------------------------------ overlays
    // Modal dialog: animates a scrim over the whole window and a card at `rect`
    // (opacity + scale + slide, Direct Entrance 250 ms; scrim Fade 83 ms), draws
    // the card surface, then calls body() while input is enabled and the whole
    // card body is faded/scaled with the card. Returns true when the user asked
    // to close (scrim click and/or Escape, per options). Call setModalActive(true)
    // before drawing the page while the dialog is open.
    bool dialog(std::string_view id, const Rect& rect, const std::function<void()>& body,
        const DialogOptions& options = {});

    // Toasts: pushToast() queues a message; drawToasts() renders the stack near
    // the bottom-center of the window (last thing in the frame), sliding in with
    // Enter 250 ms and out with GentleExit 167 ms + fade; auto-dismisses after
    // `duration`. No input is consumed.
    void pushToast(std::string_view message, const ToastOptions& options = {});
    void pushToast(std::string_view message, ToastKind kind, double duration = 2.6);
    void drawToasts();                               // bottom-center of the window
    void drawToasts(float centerX, float bottomY);   // custom anchor (bottom edge)
    void clearToasts();

    // Optional tooltip: after hovering `anchor` for ~0.5 s, draws a small pill
    // above it (or below when there is no room). Call while the anchor widget is
    // visible; harmless if input is disabled.
    void tooltip(std::string_view id, const Rect& anchor, std::string_view text);

    // Drop all cached widget/scroll/dialog state (e.g. when switching pages or
    // logging out). Toasts are kept unless clearToasts() is called.
    void resetStates();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace rb::ui
