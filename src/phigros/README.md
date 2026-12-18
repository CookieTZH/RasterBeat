# `rb::phigros` — Phigros-style song-select module (T7)

Independent module that renders the Phigros-style song-select screen for
RasterBeat and provides its catalog, records and preview-audio logic. It does
not touch `src/phi/` (the Phira contract line) or the Fluent pages; the App
wires it in from `src/app/SongSelectPage.cpp` and `src/app/App.cpp`.

No original-game assets are used: every icon, the light cone, the play triangle,
the scrim and the transition curtain are self-drawn with `rb::Renderer`
primitives; covers come from the library packages, the avatar is passed to
`init()` (`doc/img/icon.png`), and text uses the system Segoe UI / Microsoft
YaHei fonts loaded by the renderer. No image or font file is added by this
module.

## Files

| File | Purpose |
| :--- | :--- |
| `Catalog.hpp/.cpp` | `LibraryEntry` → `SongItem`; `info.txt`/`info.yml` extended keys (`EZRanking`/`HDRanking`/`INRanking`/`ATRanking`, `SliceAudioStart`, `Illustrator`, `Artist`/`Composer`, `Charter`, `Level`); fallbacks; `Difficulty` (EZ/HD/IN/AT); `SortMode` (Default/Difficulty/Name); query matching. |
| `Records.hpp/.cpp` | `<prefDir>/records.json` persistence + in-memory demo overlay; `recordResult`; `seedDemo` / `demoSeeds`; tolerant/corrupt-safe load; `formatScore` (7 digits) / `formatAccuracy` (`00.00%`). |
| `SongSelectScreen.hpp` | Public API: `Input`, `Action`, `Hotspots`, `SongSelectScreen`. |
| `SongSelectScreen.cpp` | State machine: selection, difficulty/sort, input/hit handling, drag/wheel scrolling, player bar, start transition, intro, preview audio (`rb::AudioEngine` member). |
| `SongSelectDraw.cpp` | All drawing (skewed shapes, blurred background + 0.3s crossfade, cover + scrim, 4 self-drawn difficulty icons + cone beam, credits, avatar, player bar, sort/settings bar, list, detail bar, start button, curtain, intro). |
| `Detail.hpp`, `Layout.cpp` | Internal layout constants/geometry (`1440x780` reference, `k = clamp(h/780, 0.86, 1.30)` for the right cluster), hit testing, easing, preview-window clamping. |
| `tests/phigros_select_smoke.cpp` | Self-test + screenshots (data, layout, interaction, preview audio, 1440×780 / 1280×800 / 1920×1080). |

## Integration

```cpp
#include "phigros/SongSelectScreen.hpp"

rb::phigros::SongSelectScreen screen;
screen.init(prefDir, "doc/img/icon.png", "CookieTZH"); // records.json lives in prefDir
screen.setEntries(library.entries());                  // std::vector<rb::LibraryEntry>
screen.setPreviewEnabled(!screenshotMode);
screen.onEnter(now);                                   // first entry: 1.5s intro + preview start

// per frame
rb::phigros::Input in;
in.mouseX = mouseX; in.mouseY = mouseY;
in.mouseDown = mouseDown; in.mousePressed = pressed; in.mouseReleased = released;
in.wheelY = -wheelY;             // SDL wheel.y is + when scrolling up; screen wants + = later songs
in.escapePressed = escPressed; in.enterPressed = enterPressed;
screen.update(now, dt, in, masterVolume);
screen.draw(renderer, now, renderer.logicalWidth(), renderer.logicalHeight());
const rb::phigros::Action a = screen.takeAction();     // None / Back / Settings / Play
// Back -> Fluent library, Settings -> Settings page,
// Play -> startPlay(action.libraryEntryId, action.difficulty)   (after the 2s curtain)
screen.onLeave();                                      // stops preview audio
```

* `onEnter(now)` starts the preview; the first `onEnter` per screen instance
  also plays the 1.5s black intro + entrance animation. Later entries (back from
  play / settings) keep selection, difficulty, sort and scroll and skip the
  intro. `skipIntro()` jumps the intro to steady state (before or after
  `onEnter`); it never skips the 2s start→Play curtain.
* `setInstantPlay(true)` makes the start button emit `Play` immediately without
  the 2s transition (automation only). `setPreviewEnabled(false)` stops and
  disables preview audio and never opens an audio device (screenshots/headless).
* Time: animations advance from `dt` accumulated in `update()` (clamped to
  `[0, 0.1]`); `now` is recorded for diagnostics only, so virtual clocks work.
* Actions: `Back` = return button / Escape; `Settings` = settings in the sort
  bar; `Play` = emitted at the end of the 2s start transition (or immediately
  with instant play). `Play` carries `songId` (records key), `libraryEntryId`
  (look up the `LibraryEntry`), `libraryIndex`, `difficulty`, `playable`.
  Preview audio is stopped on the start press, on Settings/Back and in
  `onLeave()`.
* `selectSongByQuery(q)` / `selectSongById(id)` / `selectIndex(i)` select a song
  and scroll the list so the selected row is at the top (clamped); clicking a
  row keeps the current scroll. `setDifficulty(int)` snaps (CLI/screenshots);
  clicking a difficulty cell/icon animates the bottom-bar highlight
  (0.3s fade-out + 0.3s fade-in) while list numbers, the selected row block,
  the icon row and the score update immediately. `setSortMode`/`cycleSortMode`:
  Default → Difficulty → Name; resets scroll to the selected row.
* `recordResult(songIdOrEntryIdOrTitle, difficulty, score, accuracy)` resolves
  the key to the catalog song id, writes + saves `records.json` (and clears the
  demo overlay entry for that song+difficulty). `reloadRecords()` re-reads the
  file (keeps an active demo overlay). `seedDemoRecords(persist=false)` installs
  the demo scores in the in-memory overlay only — it never writes
  `records.json`, so screenshots cannot overwrite real records.

## Data

* `SongItem::id` = LibraryEntry id with `bundled:`/`user:` stripped and `/`→`-`
  (uniquified on collision; `libraryEntryId` is the original id). This id is
  the `records.json` key and `Play::songId`.
* `info.txt` (then `info.yml`/`info.yaml`) is parsed tolerantly: keys are
  case-insensitive and ignore spaces/`_`/`-`; `Key: value` and `Key=value` both
  work; numeric values accept `"14"`, `"14.0"`, `"IN  Lv.12"` (first number).
  Ranking fallback when the four `*Ranking` keys are missing:
  `d = meta.difficulty` (chart META, else `Level` number, else 1);
  `EZ=max(1,d-4), HD=max(2,d-2), IN=d, AT=d+1`. `SliceAudioStart` default 0.
  Missing credits stay empty and their lines are simply not drawn.
* Default order = `LibraryEntry` order (bundled entries sorted by id: community
  packages first, then the originals). Default selection = first song; default
  difficulty = EZ. Name sort is byte-wise title ascending; difficulty sort is
  descending raw ranking of the current difficulty, stable on ties.
* `records.json` (version 1): `{ "records": { "<songId>": { "EZ": {"played":
  true, "score": 987654, "accuracy": 98.76}, ... } } }`; only played
  difficulties are stored. Missing/corrupt/wrong-shape files load as empty
  records (`Records::load(prefDir, &err)` reports the parse error; the file is
  left untouched until the next save). Save writes a temp file and renames it
  over the target (fallbacks for rename failure); never throws.
* Demo seeds (`demoSeeds()`): 人是猫 IN 987654/98.76%, 人是猫 EZ 965432/96.54%,
  Neon Raster HD 1000000/100.00%, Signal Horizon AT 994321/99.43%,
  Glass Current EZ 987654/98.76%, Glass Current IN 987654/98.76%. Songs are
  matched by title/id/substring first (`人是猫` works whatever the folder name
  is), then by fallback id. Everything else stays unplayed (0000000 / 00.00% /
  NEW).

## Preview audio

Own `rb::AudioEngine` instance (the caller must have initialised SDL's audio
subsystem; `init()` failure is silent and retried on later entries up to 6
times). 15s loop starting at `SliceAudioStart`, 1s fade-in + 1s fade-out at
every loop boundary (and on first entry), volume = `masterVolume * 0.9 *
fade`. Clamping: start is clamped into the audio; loop length is
`min(15s, duration - start)`; if that is shorter than 1.5s the preview restarts
from 0; loops shorter than 0.25s are skipped; missing/undecodable audio stops
the preview silently. Song switches reload and restart at the slice start;
difficulty changes never restart it; Settings/Back/start/onLeave stop it. There
are no click sound effects (no audio assets are added).

## Visual deviations from the design spec (deliberate, for bright covers)

The reference screenshots use dark artwork; the community demo packages include
bright yellow/white covers, which made some spec-exact styling unreadable:

1. **Credits** (`张 卡 斯` / `张卡斯 feat.洛天依`): white text + a soft dark
   shadow (black ~0.72, offset ~1.5–2px) instead of "no shadow". Still no
   outline.
2. **Cover scrim**: a transparent→black(0.56) gradient over the lower ~64% of
   the big cover (top 36% untouched), so the icon row and credits have contrast.
   A soft dark radial backing (~36% at centre, 0 at ~44px) sits under each
   difficulty icon.
3. **Difficulty icons**: unselected icons are 70% white-grey with a thin dark
   outline (hover 94%) instead of 60% with no outline; selected is pure white
   with a cyan glow + cyan-white cone beam (three gradient layers, alpha
   0.60–0.76, ~96px long, 27px half-width at the far end) and a dark backing.
4. **Background**: the blurred cover gets a 0.42 black veil (spec does not
   quantify the blur/veil; `blurTexture` sigma 26).
5. **List rows** start at y=140 instead of 152.5 (12px higher) and rows that
   would be cut by the list viewport edge are omitted, so at 1440×780 /
   1280×800 eight full rows are visible (6 community + Glass Current + Neon
   Raster) and no title is ever sliced in half; Signal Horizon appears on
   scroll. Scroll range is clamped so the last row (and the selected row's
   75px white block) stays fully inside the viewport.
6. **Start button** shows the hollow black play triangle plus a `开始` label
   (the spec's CSS box only describes the triangle; the task asks for `开始`).
7. **Fonts**: system Segoe UI + Microsoft YaHei fallback; the spec's Exo /
   Source Han Sans / Saira metrics are slightly different (text widths, "细体"
   artist line uses Regular instead of weight 100). "NEW" glow is approximated
   with eight low-alpha offset copies (no text-shadow blur in the renderer);
   the icon-row glow uses stacked low-alpha discs.
8. `SELECT`-style hover/press feedback is subtle (row wash 8.5%, button
   lighten/darken, icon hover); the spec does not define hover states.
9. `onEnter` replays the 1.5s intro only on the first entry per screen object
   (returning from play/settings does not replay it); the spec's 1.5s intro is
   implemented as a 0.6s full-black hold + 0.5s linear fade-out with an
   entrance slide/fade (left −46px, right +56px, bottom +22px, 0.6–1.5s).

## Verification

```
cmake --build build --target phigros_select_smoke
ctest --test-dir build -R phigros_select_smoke --output-on-failure
# or directly, from the repository root:
build/phigros_select_smoke.exe --out build_tools/phigros-shots
```

Output: 296 checks, 0 failures, 0 skipped; screenshots in
`build_tools/phigros-shots/` (01–11 at 1440×780, 12–13 at 1280×800,
14 at 1920×1080). Log: `build_tools/phigros-shots/smoke.log`.
