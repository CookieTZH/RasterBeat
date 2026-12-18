"""Original playable charts for the RasterBeat demo songs.

The charts are written in the official Phigros chart JSON shape (v3): timing in
1/32-beat ticks, `judgeLineList`, `notesAbove` / `notesBelow`, move / rotate /
alpha / speed events. They are composed here in beat space so every note lands
on the same musical grid as the synthesised audio in asset_synth.py.

Chord / section map (beats are 4/4, 32 ticks per beat):

  Neon Raster   120 BPM, D minor, 72 beats (18 bars)
    intro 8-16 · verse 16-32 · chorus 32-48 · breakdown 48-56 · final 56-68
  Glass Current 140 BPM, A minor, 84 beats (21 bars)
    intro 8-16 · verse 16-32 · build 32-48 · chorus 48-72 · outro 72-80
  Signal Horizon 160 BPM, E minor, 96 beats (24 bars)
    intro 4-8 · verse 8-24 · build 32-48 · chorus 48-64 · break 64-80 · final 80-88

All three charts use two judge lines, at least one speed change, holds, drags
and flicks. `--only charts` in generate_assets.py writes them; the C++ chart
parser is the final authority on whether they load.

Besides chart.json, write_charts() (re)writes each song's info.txt from
asset_common.SONGS: Name / Composer / Illustrator / Charter / Level / Audio /
Image / Chart plus EZRanking / HDRanking / INRanking / ATRanking and
SliceAudioStart. The Phigros-style song-select screen reads those keys; keep
`level` in sync with the IN constant ("IN Lv.<INRanking>"). Community songs
under assets/charts/community-* are NOT produced here but follow the same
info.txt convention (with Song / Picture in place of Audio / Image).
"""

from __future__ import annotations

import json
from pathlib import Path

from asset_common import CHARTS_DIR, SONGS, song_by_id

TICKS_PER_BEAT = 32
TICKS_PER_SECOND_SCALE = 1.875  # officialSeconds = ticks * 1.875 / bpm
HOLD_END = 1_000_000_000_000  # ticks -> treated as "forever" by the parser


def _tick(beat: float) -> int:
    return int(round(beat * TICKS_PER_BEAT))


def _sec(beat: float, bpm: float) -> float:
    return beat * 60.0 / bpm


class ChartBuilder:
    def __init__(self, song: dict, line_count: int = 2):
        self.song = song
        self.bpm = float(song["bpm"])
        self.lines = [
            {"notes": [], "moves": [], "rotates": [], "alphas": [], "speeds": []}
            for _ in range(line_count)
        ]

    # ---- notes -------------------------------------------------------------
    def _note(self, line: int, beat: float, x: float, kind: str, above: bool, hold_beats: float = 0.0, speed: float = 1.0) -> None:
        kind_id = {"tap": 1, "drag": 2, "hold": 3, "flick": 4}[kind]
        self.lines[line]["notes"].append(
            {
                "type": kind_id,
                "time": _tick(beat),
                "holdTime": _tick(hold_beats) if kind == "hold" else 0,
                "positionX": round(float(x), 4),
                "speed": round(float(speed), 4),
                "above": bool(above),
                "beat": float(beat),
                "_kind": kind,
            }
        )

    def tap(self, beat: float, x: float, line: int = 0, above: bool = True, speed: float = 1.0) -> None:
        self._note(line, beat, x, "tap", above, speed=speed)

    def drag(self, beat: float, x: float, line: int = 0, above: bool = True, speed: float = 1.0) -> None:
        self._note(line, beat, x, "drag", above, speed=speed)

    def flick(self, beat: float, x: float, line: int = 0, above: bool = True, speed: float = 1.0) -> None:
        self._note(line, beat, x, "flick", above, speed=speed)

    def hold(self, beat: float, hold_beats: float, x: float, line: int = 0, above: bool = True, speed: float = 1.0) -> None:
        self._note(line, beat, x, "hold", above, hold_beats=hold_beats, speed=speed)

    # ---- line events -------------------------------------------------------
    def move(self, line: int, b0: float, b1: float, x0: float, y0: float, x1: float, y1: float) -> None:
        """Move event; x/y are raw official normalised coordinates (0.5 = stage centre, y up)."""
        self.lines[line]["moves"].append(
            {
                "startTime": _tick(b0),
                "endTime": _tick(b1),
                "start": round(x0, 4),
                "end": round(x1, 4),
                "start2": round(y0, 4),
                "end2": round(y1, 4),
            }
        )

    def rotate(self, line: int, b0: float, b1: float, deg0: float, deg1: float) -> None:
        """Rotation event in *screen-clockwise-positive* degrees.

        The official format winds counter-clockwise; the parser negates the raw
        value, so we store `-deg` here to get the angle we want on screen.
        """
        self.lines[line]["rotates"].append(
            {
                "startTime": _tick(b0),
                "endTime": _tick(b1),
                "start": round(-deg0, 4),
                "end": round(-deg1, 4),
            }
        )

    def alpha(self, line: int, b0: float, b1: float, a0: float, a1: float) -> None:
        self.lines[line]["alphas"].append(
            {"startTime": _tick(b0), "endTime": _tick(b1), "start": round(a0, 4), "end": round(a1, 4)}
        )

    def speed_plan(self, line: int, changes: list[tuple[float, float]]) -> None:
        """Piecewise-constant floor-speed plan.

        `changes` is a sorted list of (start_beat, speed_value); the value stays
        in effect until the next change. Speed 1.0 is the default before the
        first change.
        """
        changes = sorted(changes, key=lambda item: item[0])
        spans: list[tuple[float, float | None, float]] = []
        cur_beat, cur_val = 0.0, 1.0
        for beat, value in changes:
            if beat < cur_beat - 1e-9:
                raise ValueError("speed plan changes must be sorted")
            if beat > cur_beat + 1e-9:
                spans.append((cur_beat, beat, cur_val))
            cur_beat, cur_val = float(beat), float(value)
        spans.append((cur_beat, None, cur_val))
        for i, (b0, b1, value) in enumerate(spans):
            self.lines[line]["speeds"].append(
                {
                    "startTime": _tick(b0),
                    "endTime": HOLD_END if b1 is None else _tick(b1),
                    "value": round(float(value), 4),
                }
            )

    # ---- output / self-check ----------------------------------------------
    def _validate(self) -> dict:
        bpm = self.bpm
        duration = float(self.song["duration"])
        total = 0
        holds = 0
        last_end = 0.0
        kinds: dict[str, int] = {}
        for li, line in enumerate(self.lines):
            notes = sorted(line["notes"], key=lambda n: (n["time"], n["positionX"]))
            seen: dict[tuple[int, float], str] = {}
            for note in notes:
                beat = note["beat"]
                kind = note["_kind"]
                kinds[kind] = kinds.get(kind, 0) + 1
                total += 1
                if kind == "hold":
                    holds += 1
                end_beat = beat + (note["holdTime"] / TICKS_PER_BEAT if kind == "hold" else 0.0)
                end_sec = _sec(end_beat, bpm)
                last_end = max(last_end, end_sec)
                key = (note["time"], round(note["positionX"], 2))
                if key in seen:
                    raise ValueError(f"{self.song['id']}: duplicate note on line {li} at beat {beat}")
                seen[key] = kind
                if note["time"] < 0:
                    raise ValueError(f"{self.song['id']}: negative note time")
                if end_sec > duration - 1.0 + 1e-6:
                    raise ValueError(
                        f"{self.song['id']}: note ending at {end_sec:.2f}s is not <= audio - 1s ({duration - 1.0:.2f}s)"
                    )
            for key in ("moves", "rotates", "alphas"):
                events = line[key]
                events.sort(key=lambda e: e["startTime"])
                for i, ev in enumerate(events):
                    if ev["endTime"] < ev["startTime"]:
                        raise ValueError(f"{self.song['id']}: {key} event ends before it starts")
                    # Events are sorted above, so compare the previous event's
                    # end with this event's start to detect real overlap.
                    if i and events[i - 1]["endTime"] > ev["startTime"] + 1e-9:
                        raise ValueError(f"{self.song['id']}: {key} events overlap")
            speeds = line["speeds"]
            for i, ev in enumerate(speeds):
                if i and ev["startTime"] < speeds[i - 1]["endTime"] and speeds[i - 1]["endTime"] != HOLD_END:
                    raise ValueError(f"{self.song['id']}: speed spans overlap (line {li})")
        if last_end > duration - 1.0 + 1e-6:
            raise ValueError(f"{self.song['id']}: last note end {last_end:.2f}s too late")
        return {
            "notes": total,
            "holds": holds,
            "kinds": kinds,
            "lastEnd": round(last_end, 3),
            "lines": len(self.lines),
        }

    def to_json(self) -> dict:
        meta = self._validate()
        chart_lines = []
        for line in self.lines:
            above, below = [], []
            for note in sorted(line["notes"], key=lambda n: (n["time"], n["positionX"])):
                entry = {
                    "type": note["type"],
                    "time": note["time"],
                    "positionX": note["positionX"],
                    "holdTime": note["holdTime"],
                    "speed": note["speed"],
                    "isFake": False,
                    "size": 1.0,
                    "alpha": 1.0,
                }
                (above if note["above"] else below).append(entry)
            chart_lines.append(
                {
                    "bpm": self.bpm,
                    "notesAbove": above,
                    "notesBelow": below,
                    "judgeLineMoveEvents": line["moves"],
                    "judgeLineRotateEvents": line["rotates"],
                    "judgeLineAlphaEvents": line["alphas"],
                    "speedEvents": line["speeds"],
                }
            )
        doc = {
            "formatVersion": 3,
            "offset": 0,
            "title": self.song["title"],
            "artist": self.song["artist"],
            "charter": self.song["charter"],
            "illustrator": self.song["illustrator"],
            "level": self.song["level"],
            "judgeLineList": chart_lines,
        }
        return {"doc": doc, "stats": meta}


# ===========================================================================
# Neon Raster — 120 BPM, D minor, 72 beats
# ===========================================================================

def build_neon_raster() -> ChartBuilder:
    song = song_by_id("neon-raster")
    cb = ChartBuilder(song, line_count=2)
    bs = 60.0 / song["bpm"]  # 0.5 s per beat

    # ---- line choreography -------------------------------------------------
    # Line 0: main line. Centre during intro/verse/breakdown; swings to the left
    # third during the chorus so line 1 can hold the right third.
    moves0 = [
        (0, 8, 0.50, 0.50, 0.50, 0.50),
        (8, 12, 0.50, 0.50, 0.48, 0.50),
        (12, 16, 0.48, 0.50, 0.50, 0.50),
        (16, 20, 0.50, 0.50, 0.45, 0.52),
        (20, 24, 0.45, 0.52, 0.48, 0.50),
        (24, 28, 0.48, 0.50, 0.54, 0.48),
        (28, 32, 0.54, 0.48, 0.43, 0.50),
        (32, 36, 0.43, 0.50, 0.43, 0.50),
        (36, 40, 0.43, 0.50, 0.43, 0.50),
        (40, 44, 0.43, 0.50, 0.43, 0.50),
        (44, 48, 0.43, 0.50, 0.43, 0.50),
        (48, 51, 0.43, 0.50, 0.50, 0.52),
        (51, 55, 0.50, 0.52, 0.52, 0.48),
        (55, 56, 0.52, 0.48, 0.43, 0.50),
        (56, 60, 0.43, 0.50, 0.43, 0.50),
        (60, 64, 0.43, 0.50, 0.43, 0.50),
        (64, 68, 0.43, 0.50, 0.43, 0.50),
        (68, 72, 0.43, 0.50, 0.50, 0.50),
    ]
    for args in moves0:
        cb.move(0, *args)
    rotates0 = [
        (0, 8, 0, 0), (8, 12, 0, -6), (12, 16, -6, 0),
        (16, 20, 0, -6), (20, 24, -6, 0), (24, 28, 0, 5), (28, 32, 5, -4),
        (32, 36, -4, 0), (36, 40, 0, -6), (40, 44, -6, 0), (44, 48, 0, -4),
        (48, 51, -4, 0), (51, 55, 0, 6), (55, 56, 6, -4),
        (56, 60, -4, 0), (60, 64, 0, 4), (64, 68, 4, 0), (68, 72, 0, 0),
    ]
    for args in rotates0:
        cb.rotate(0, *args)

    # Line 1: lower-right partner line, only visible in the two choruses.
    moves1 = [
        (0, 32, 0.57, 0.36, 0.57, 0.36),
        (32, 36, 0.57, 0.36, 0.57, 0.35),
        (36, 40, 0.57, 0.35, 0.57, 0.37),
        (40, 44, 0.57, 0.37, 0.57, 0.35),
        (44, 48, 0.57, 0.35, 0.57, 0.36),
        (48, 56, 0.57, 0.36, 0.57, 0.36),
        (56, 60, 0.57, 0.36, 0.57, 0.35),
        (60, 64, 0.57, 0.35, 0.57, 0.37),
        (64, 68, 0.57, 0.37, 0.57, 0.35),
        (68, 72, 0.57, 0.35, 0.57, 0.36),
    ]
    for args in moves1:
        cb.move(1, *args)
    rotates1 = [
        (0, 32, 0, 0),
        (32, 36, 0, 5), (36, 40, 5, 0), (40, 44, 0, -5), (44, 48, -5, 0),
        (48, 56, 0, 0),
        (56, 60, 0, 5), (60, 64, 5, 0), (64, 68, 0, -5), (68, 72, -5, 0),
    ]
    for args in rotates1:
        cb.rotate(1, *args)
    cb.alpha(1, 0, 32, 0.0, 0.0)
    cb.alpha(1, 32, 48, 1.0, 1.0)
    cb.alpha(1, 48, 56, 0.0, 0.0)
    cb.alpha(1, 56, 72, 1.0, 1.0)

    # Chorus speed-up; both lines share the same plan so notes stay in step.
    speed_changes = [(32, 1.2), (48, 1.0), (56, 1.3), (68, 1.0)]
    cb.speed_plan(0, speed_changes)
    cb.speed_plan(1, speed_changes)

    # ---- intro 8-16: one line, gentle taps / drags -------------------------
    cb.tap(8.0, -2.4)
    cb.tap(8.5, 2.4)
    cb.tap(9.0, -1.2)
    cb.tap(9.5, 1.2)
    cb.drag(10.0, -2.4, above=False)
    cb.drag(10.5, 2.4, above=False)
    cb.tap(11.0, 0.0)
    cb.tap(12.0, -2.8)
    cb.tap(12.5, 2.8)
    cb.hold(13.0, 1.0, -2.0)
    cb.drag(13.5, 2.2)
    cb.tap(14.0, 0.0)
    cb.tap(14.5, 1.8)
    cb.tap(15.0, -1.8)
    cb.flick(15.5, 0.0)

    # ---- verse 16-32: single line, holds and flicks ------------------------
    # bar 16-20
    cb.tap(16.0, -3.0)
    cb.tap(16.5, 3.0)
    cb.tap(17.0, -1.5)
    cb.drag(17.5, -3.0)
    cb.drag(18.0, 3.0)
    cb.tap(18.5, 0.0)
    cb.tap(19.0, 2.0)
    cb.flick(19.5, -2.0)
    # bar 20-24
    cb.hold(20.0, 1.5, -2.5)
    cb.tap(20.5, 2.5)
    cb.tap(21.0, 0.5)
    cb.tap(21.5, -2.0)
    cb.tap(22.0, 2.0)
    cb.drag(22.5, -2.0)
    cb.tap(23.0, 0.0)
    cb.flick(23.5, 2.5)
    # bar 24-28
    cb.tap(24.0, -2.5)
    cb.tap(24.5, 2.5)
    cb.tap(25.0, -2.5)
    cb.tap(25.5, 2.5)
    cb.drag(26.0, -2.5)
    cb.drag(26.5, 2.5)
    cb.hold(27.0, 1.0, 0.0)
    # bar 28-32
    cb.tap(28.0, -3.0)
    cb.tap(28.5, 3.0)
    cb.flick(29.0, -1.5)
    cb.flick(29.5, 1.5)
    cb.tap(30.0, -3.0)
    cb.tap(30.5, 3.0)
    cb.tap(31.0, -1.5)
    cb.tap(31.5, 1.5)

    # ---- chorus 1 32-48: dual line, call and response ----------------------
    # 32-36: A (L, R, L, R ...)
    cb.tap(32.0, -3.5, 0)
    cb.tap(32.5, 3.5, 1)
    cb.tap(33.0, -1.5, 0)
    cb.tap(33.5, 1.5, 1)
    cb.tap(34.0, -3.0, 0)
    cb.tap(34.5, 3.0, 1)
    cb.tap(35.0, -1.0, 0)
    cb.tap(35.5, 1.0, 1)
    # 36-40: B with hold + drag + flick
    cb.tap(36.0, -3.5, 0)
    cb.tap(36.5, 3.5, 1)
    cb.flick(37.0, -1.5, 0)
    cb.tap(37.5, 2.0, 1)
    cb.tap(38.0, -3.0, 0)
    cb.hold(38.0, 1.0, 3.0, 1)
    cb.drag(38.5, -2.0, 0)
    cb.drag(38.5, 2.0, 1)
    cb.tap(39.0, -1.0, 0)
    cb.tap(39.5, 1.0, 1)
    # 40-44: A' (denser, alternating 8ths with chord accents)
    cb.tap(40.0, -3.5, 0)
    cb.tap(40.0, 3.5, 1)
    cb.tap(40.5, -1.5, 0)
    cb.tap(41.0, -3.5, 0)
    cb.tap(41.5, -1.5, 0)
    cb.tap(41.5, 2.0, 1)
    cb.tap(42.0, -3.0, 0)
    cb.tap(42.5, -1.0, 0)
    cb.tap(42.5, 3.0, 1)
    cb.tap(43.0, -3.5, 0)
    cb.tap(43.5, -1.5, 0)
    cb.tap(43.5, 1.0, 1)
    # 44-48: B'
    cb.tap(44.0, -3.5, 0)
    cb.tap(44.5, 3.5, 1)
    cb.flick(45.0, -1.5, 0)
    cb.tap(45.5, 2.0, 1)
    cb.tap(45.5, -3.0, 0)
    cb.tap(46.0, -1.0, 0)
    cb.hold(46.0, 1.0, 3.0, 1)
    cb.tap(46.5, -3.5, 0)
    cb.drag(46.5, 2.0, 1)
    cb.drag(47.0, -2.5, 0)
    cb.tap(47.0, 1.0, 1)
    cb.tap(47.5, -1.0, 0)

    # ---- breakdown 48-56: single line, holds + drags, line swings back ------
    cb.hold(48.0, 1.0, -2.5)
    cb.drag(48.5, 2.5)
    cb.tap(49.5, -1.5)
    cb.tap(50.0, 1.5)
    cb.drag(50.5, -2.5)
    cb.tap(51.0, 0.0)
    cb.flick(51.5, 2.0)
    cb.hold(52.0, 1.5, 1.5)
    cb.tap(52.5, -2.0)
    cb.tap(53.0, -0.5)
    cb.drag(53.5, 2.0)
    cb.tap(54.0, -1.5)
    cb.tap(54.5, 1.5)
    cb.tap(55.0, -2.5)
    cb.flick(55.5, 2.5)

    # ---- final chorus 56-68: dual line, denser, ends on a chord at 67.5 -----
    # 56-60: A''
    cb.tap(56.0, -3.5, 0)
    cb.tap(56.0, 3.5, 1)
    cb.tap(56.5, -1.5, 0)
    cb.tap(57.0, -3.5, 0)
    cb.tap(57.0, 1.5, 1)
    cb.tap(57.5, -1.5, 0)
    cb.tap(58.0, -3.0, 0)
    cb.tap(58.0, 3.0, 1)
    cb.tap(58.5, -1.0, 0)
    cb.tap(59.0, -3.5, 0)
    cb.tap(59.0, 1.0, 1)
    cb.tap(59.5, -1.5, 0)
    # 60-64: B''
    cb.tap(60.0, -3.5, 0)
    cb.tap(60.5, 3.5, 1)
    cb.flick(61.0, -1.5, 0)
    cb.tap(61.5, -3.0, 0)
    cb.tap(61.5, 2.0, 1)
    cb.tap(62.0, -1.0, 0)
    cb.hold(62.0, 1.0, 3.0, 1)
    cb.tap(62.5, -3.5, 0)
    cb.drag(62.5, 2.0, 1)
    cb.drag(63.0, -2.5, 0)
    cb.tap(63.0, 1.0, 1)
    cb.tap(63.5, -1.0, 0)
    cb.flick(63.5, 2.5, 1)
    # 64-68: finale
    cb.tap(64.0, -3.5, 0)
    cb.tap(64.0, 3.5, 1)
    cb.tap(64.5, -1.5, 0)
    cb.tap(65.0, -3.0, 0)
    cb.tap(65.0, 1.5, 1)
    cb.flick(65.5, -1.0, 0)
    cb.hold(66.0, 1.0, -2.5, 0)
    cb.tap(66.0, 3.0, 1)
    cb.tap(66.5, 1.5, 1)
    cb.tap(67.0, -1.0, 0)
    cb.flick(67.0, 2.5, 1)
    cb.tap(67.5, -3.5, 0)
    cb.tap(67.5, 3.5, 1)

    return cb


# ===========================================================================
# Glass Current — 140 BPM, A minor, 84 beats
# ===========================================================================

def build_glass_current() -> ChartBuilder:
    song = song_by_id("glass-current")
    cb = ChartBuilder(song, line_count=2)

    # ---- line choreography -------------------------------------------------
    moves0 = [
        (0, 8, 0.50, 0.50, 0.50, 0.50),
        (8, 12, 0.50, 0.50, 0.48, 0.50),
        (12, 16, 0.48, 0.50, 0.50, 0.50),
        (16, 20, 0.50, 0.50, 0.46, 0.51),
        (20, 24, 0.46, 0.51, 0.50, 0.49),
        (24, 28, 0.50, 0.49, 0.55, 0.49),
        (28, 32, 0.55, 0.49, 0.44, 0.50),
        (32, 36, 0.44, 0.50, 0.44, 0.49),
        (36, 40, 0.44, 0.49, 0.44, 0.50),
        (40, 44, 0.44, 0.50, 0.44, 0.49),
        (44, 48, 0.44, 0.49, 0.43, 0.50),
        (48, 52, 0.43, 0.50, 0.43, 0.49),
        (52, 56, 0.43, 0.49, 0.43, 0.50),
        (56, 60, 0.43, 0.50, 0.43, 0.49),
        (60, 64, 0.43, 0.49, 0.43, 0.50),
        (64, 68, 0.43, 0.50, 0.43, 0.49),
        (68, 72, 0.43, 0.49, 0.50, 0.50),
        (72, 76, 0.50, 0.50, 0.52, 0.51),
        (76, 80, 0.52, 0.51, 0.50, 0.50),
        (80, 84, 0.50, 0.50, 0.50, 0.50),
    ]
    for args in moves0:
        cb.move(0, *args)
    rotates0 = [
        (0, 8, 0, 0), (8, 12, 0, -5), (12, 16, -5, 0),
        (16, 20, 0, -6), (20, 24, -6, 0), (24, 28, 0, 5), (28, 32, 5, -4),
        (32, 36, -4, 0), (36, 40, 0, -5), (40, 44, -5, 0), (44, 48, 0, -4),
        (48, 52, -4, 0), (52, 56, 0, 5), (56, 60, 5, 0), (60, 64, 0, -5),
        (64, 68, -5, 0), (68, 72, 0, 4), (72, 76, 4, 0), (76, 84, 0, 0),
    ]
    for args in rotates0:
        cb.rotate(0, *args)

    moves1 = [
        (0, 32, 0.57, 0.36, 0.57, 0.36),
        (32, 36, 0.57, 0.36, 0.57, 0.35),
        (36, 40, 0.57, 0.35, 0.57, 0.37),
        (40, 44, 0.57, 0.37, 0.57, 0.35),
        (44, 48, 0.57, 0.35, 0.57, 0.36),
        (48, 52, 0.57, 0.36, 0.57, 0.35),
        (52, 56, 0.57, 0.35, 0.57, 0.37),
        (56, 60, 0.57, 0.37, 0.57, 0.35),
        (60, 64, 0.57, 0.35, 0.57, 0.36),
        (64, 68, 0.57, 0.36, 0.57, 0.37),
        (68, 72, 0.57, 0.37, 0.57, 0.36),
        (72, 84, 0.57, 0.36, 0.57, 0.36),
    ]
    for args in moves1:
        cb.move(1, *args)
    rotates1 = [
        (0, 32, 0, 0),
        (32, 36, 0, 5), (36, 40, 5, 0), (40, 44, 0, -5), (44, 48, -5, 0),
        (48, 52, 0, 5), (52, 56, 5, 0), (56, 60, 0, -5), (60, 64, -5, 0),
        (64, 68, 0, 5), (68, 72, 5, 0), (72, 84, 0, 0),
    ]
    for args in rotates1:
        cb.rotate(1, *args)
    cb.alpha(1, 0, 32, 0.0, 0.0)
    cb.alpha(1, 32, 72, 1.0, 1.0)
    cb.alpha(1, 72, 84, 0.0, 0.0)

    speed_changes = [(32, 1.2), (48, 1.35), (72, 1.0)]
    cb.speed_plan(0, speed_changes)
    cb.speed_plan(1, speed_changes)

    # ---- intro 8-16 --------------------------------------------------------
    cb.tap(8.0, -2.0)
    cb.tap(9.0, 2.0)
    cb.tap(10.0, -1.0)
    cb.drag(10.5, 1.5, above=False)
    cb.tap(11.0, -2.5, above=False)
    cb.hold(12.0, 1.0, -1.5)
    cb.tap(13.0, 1.5)
    cb.tap(13.5, -1.5)
    cb.tap(14.0, 2.5)
    cb.drag(14.5, -2.5)
    cb.tap(15.0, 0.0)
    cb.flick(15.5, 2.0)

    # ---- verse 16-32: single line, flowing 8ths -----------------------------
    # 16-20
    cb.tap(16.0, -2.5)
    cb.tap(16.5, 2.5)
    cb.drag(17.0, 0.0)
    cb.tap(17.5, -1.5)
    cb.hold(18.0, 1.0, -2.0)
    cb.drag(18.5, 2.0)
    cb.tap(19.0, 1.0)
    cb.flick(19.5, -1.5)
    # 20-24
    cb.tap(20.0, -3.0)
    cb.tap(20.5, 3.0)
    cb.tap(21.0, -1.5)
    cb.tap(21.5, 1.5)
    cb.hold(22.0, 1.0, -1.5)
    cb.drag(22.5, 2.0)
    cb.tap(23.0, 0.0)
    cb.flick(23.5, 2.5)
    # 24-28
    cb.tap(24.0, -2.5)
    cb.tap(24.5, 2.5)
    cb.tap(25.0, -2.5)
    cb.tap(25.5, 2.5)
    cb.drag(26.0, -1.5)
    cb.drag(26.5, 1.5)
    cb.tap(27.0, -2.5)
    cb.tap(27.5, 2.5)
    # 28-32
    cb.tap(28.0, -3.0)
    cb.tap(28.5, 3.0)
    cb.flick(29.0, -1.5)
    cb.flick(29.5, 1.5)
    cb.tap(30.0, -3.0)
    cb.tap(30.5, 3.0)
    cb.tap(31.0, -1.5)
    cb.tap(31.5, 1.5)

    # ---- build 32-48: dual line, call and response --------------------------
    # 32-36
    cb.tap(32.0, -3.5, 0)
    cb.tap(32.5, 3.5, 1)
    cb.tap(33.0, -1.5, 0)
    cb.tap(33.5, 1.5, 1)
    cb.hold(34.0, 1.0, -3.0, 0)
    cb.drag(34.5, 3.0, 1)
    cb.tap(35.0, -1.0, 0)
    cb.tap(35.5, 1.0, 1)
    # 36-40
    cb.tap(36.0, -3.5, 0)
    cb.tap(36.5, 3.5, 1)
    cb.flick(37.0, -1.5, 0)
    cb.tap(37.5, -3.0, 0)
    cb.tap(37.5, 2.0, 1)
    cb.tap(38.0, -1.0, 0)
    cb.hold(38.0, 1.0, 3.0, 1)
    cb.drag(38.5, -2.0, 0)
    cb.drag(38.5, 2.0, 1)
    cb.tap(39.0, -3.0, 0)
    cb.tap(39.5, -1.0, 0)
    cb.tap(39.5, 1.0, 1)
    # 40-44
    cb.tap(40.0, -3.5, 0)
    cb.tap(40.0, 3.5, 1)
    cb.tap(40.5, -1.5, 0)
    cb.tap(41.0, -3.0, 0)
    cb.tap(41.5, -1.0, 0)
    cb.tap(41.5, 2.0, 1)
    cb.tap(42.0, -3.5, 0)
    cb.tap(42.5, -1.5, 0)
    cb.tap(42.5, 3.0, 1)
    cb.flick(43.0, -3.0, 0)
    cb.tap(43.5, -1.0, 0)
    cb.tap(43.5, 1.0, 1)
    # 44-48
    cb.tap(44.0, -3.5, 0)
    cb.tap(44.5, -1.5, 0)
    cb.tap(44.5, 3.5, 1)
    cb.tap(45.0, -3.0, 0)
    cb.tap(45.5, -1.0, 0)
    cb.tap(45.5, 2.0, 1)
    cb.hold(46.0, 1.0, -2.5, 0)
    cb.tap(46.0, 3.0, 1)
    cb.drag(46.5, 2.0, 1)
    cb.tap(47.0, -3.5, 0)
    cb.flick(47.0, 3.0, 1)
    cb.tap(47.5, -1.5, 0)
    cb.tap(47.5, 1.0, 1)

    # ---- chorus 48-72: six bars of dual-line streams -------------------------
    # 48-52: A
    cb.tap(48.0, -3.5, 0)
    cb.tap(48.0, 3.5, 1)
    cb.tap(48.5, -1.5, 0)
    cb.tap(49.0, 1.5, 1)
    cb.tap(49.5, -3.0, 0)
    cb.tap(50.0, 3.0, 1)
    cb.tap(50.5, -1.0, 0)
    cb.tap(51.0, 2.0, 1)
    cb.tap(51.5, -3.5, 0)
    cb.tap(51.5, 1.0, 1)
    # 52-56: B
    cb.tap(52.0, -3.5, 0)
    cb.tap(52.5, 3.5, 1)
    cb.flick(53.0, -1.5, 0)
    cb.tap(53.0, 1.5, 1)
    cb.tap(53.5, -3.0, 0)
    cb.tap(54.0, -1.0, 0)
    cb.tap(54.0, 3.0, 1)
    cb.hold(54.5, 1.0, -2.0, 0)
    cb.tap(54.5, 1.0, 1)
    cb.drag(55.0, 3.5, 1)
    cb.tap(55.5, 2.0, 1)
    # 56-60: C
    cb.tap(56.0, -3.5, 0)
    cb.tap(56.0, 3.5, 1)
    cb.tap(56.5, -1.5, 0)
    cb.tap(57.0, -3.0, 0)
    cb.tap(57.5, -1.0, 0)
    cb.tap(57.5, 2.0, 1)
    cb.tap(58.0, -3.5, 0)
    cb.tap(58.5, -1.5, 0)
    cb.tap(58.5, 3.0, 1)
    cb.flick(59.0, -3.0, 0)
    cb.tap(59.5, -1.0, 0)
    cb.tap(59.5, 1.0, 1)
    # 60-64: D
    cb.tap(60.0, -3.5, 0)
    cb.tap(60.5, -1.5, 0)
    cb.tap(60.5, 3.5, 1)
    cb.tap(61.0, -3.0, 0)
    cb.tap(61.5, -1.0, 0)
    cb.tap(61.5, 2.0, 1)
    cb.tap(62.0, -3.5, 0)
    cb.hold(62.0, 1.0, 3.0, 1)
    cb.drag(62.5, -2.0, 0)
    cb.tap(63.0, -1.0, 0)
    cb.tap(63.0, 1.0, 1)
    cb.flick(63.5, -3.0, 0)
    cb.tap(63.5, 3.5, 1)
    # 64-68: E
    cb.tap(64.0, -3.5, 0)
    cb.tap(64.0, 3.5, 1)
    cb.tap(64.5, -1.5, 0)
    cb.tap(65.0, -3.5, 0)
    cb.tap(65.0, 1.5, 1)
    cb.tap(65.5, -1.5, 0)
    cb.hold(66.0, 1.0, -2.5, 0)
    cb.tap(66.0, 3.0, 1)
    cb.drag(66.5, 2.0, 1)
    cb.tap(67.0, -3.0, 0)
    cb.flick(67.0, 3.0, 1)
    cb.tap(67.5, -1.0, 0)
    cb.tap(67.5, 1.0, 1)
    # 68-72: F
    cb.tap(68.0, -3.5, 0)
    cb.tap(68.0, 3.5, 1)
    cb.tap(68.5, -1.5, 0)
    cb.tap(69.0, -3.0, 0)
    cb.tap(69.0, 1.5, 1)
    cb.flick(69.5, -1.0, 0)
    cb.hold(70.0, 1.0, -2.0, 0)
    cb.tap(70.0, 3.0, 1)
    cb.drag(70.5, 2.0, 1)
    cb.tap(71.0, -1.0, 0)
    cb.tap(71.0, 2.5, 1)
    cb.tap(71.5, -3.5, 0)
    cb.tap(71.5, 3.5, 1)

    # ---- outro 72-80: single line, settles down ------------------------------
    cb.tap(72.0, -2.5)
    cb.tap(72.5, 2.5)
    cb.tap(73.0, 0.0)
    cb.drag(73.5, -2.0)
    cb.hold(74.0, 1.0, -1.5)
    cb.tap(75.0, 2.0)
    cb.tap(75.5, -2.0)
    cb.tap(76.0, 2.0)
    cb.drag(76.5, 0.0)
    cb.hold(77.0, 1.5, 1.5)
    cb.tap(78.5, -1.5)
    cb.tap(79.0, 1.5)
    cb.flick(79.5, 0.0)
    cb.tap(80.0, -2.0)

    return cb


# ===========================================================================
# Signal Horizon — 160 BPM, E minor, 96 beats
# ===========================================================================

def build_signal_horizon() -> ChartBuilder:
    song = song_by_id("signal-horizon")
    cb = ChartBuilder(song, line_count=2)

    # ---- line choreography --------------------------------------------------
    moves0 = [
        (0, 4, 0.50, 0.50, 0.50, 0.50),
        (4, 8, 0.50, 0.50, 0.47, 0.50),
        (8, 12, 0.47, 0.50, 0.50, 0.50),
        (12, 16, 0.50, 0.50, 0.53, 0.50),
        (16, 20, 0.53, 0.50, 0.50, 0.49),
        (20, 24, 0.50, 0.49, 0.46, 0.51),
        (24, 28, 0.46, 0.51, 0.50, 0.50),
        (28, 32, 0.50, 0.50, 0.44, 0.50),
        (32, 36, 0.44, 0.50, 0.44, 0.49),
        (36, 40, 0.44, 0.49, 0.44, 0.50),
        (40, 44, 0.44, 0.50, 0.44, 0.49),
        (44, 48, 0.44, 0.49, 0.43, 0.50),
        (48, 52, 0.43, 0.50, 0.43, 0.49),
        (52, 56, 0.43, 0.49, 0.43, 0.50),
        (56, 60, 0.43, 0.50, 0.43, 0.49),
        (60, 64, 0.43, 0.49, 0.50, 0.50),
        (64, 68, 0.50, 0.50, 0.50, 0.50),
        (68, 72, 0.50, 0.50, 0.52, 0.48),
        (72, 76, 0.52, 0.48, 0.48, 0.52),
        (76, 80, 0.48, 0.52, 0.43, 0.50),
        (80, 84, 0.43, 0.50, 0.43, 0.49),
        (84, 88, 0.43, 0.49, 0.43, 0.50),
        (88, 92, 0.43, 0.50, 0.50, 0.50),
        (92, 96, 0.50, 0.50, 0.50, 0.50),
    ]
    for args in moves0:
        cb.move(0, *args)
    rotates0 = [
        (0, 4, 0, 0), (4, 8, 0, -4), (8, 12, -4, 0), (12, 16, 0, -5),
        (16, 20, -5, 0), (20, 24, 0, 4), (24, 28, 4, -3), (28, 32, -3, -4),
        (32, 36, -4, 0), (36, 40, 0, -5), (40, 44, -5, 0), (44, 48, 0, -4),
        (48, 52, -4, 0), (52, 56, 0, 5), (56, 60, 5, 0), (60, 64, 0, -4),
        (64, 68, -4, 0), (68, 72, 0, 8), (72, 76, 8, -8), (76, 80, -8, 0),
        (80, 84, 0, -4), (84, 88, -4, 0), (88, 92, 0, 5), (92, 96, 5, 0),
    ]
    for args in rotates0:
        cb.rotate(0, *args)

    moves1 = [
        (0, 32, 0.57, 0.36, 0.57, 0.36),
        (32, 36, 0.57, 0.36, 0.57, 0.35),
        (36, 40, 0.57, 0.35, 0.57, 0.37),
        (40, 44, 0.57, 0.37, 0.57, 0.35),
        (44, 48, 0.57, 0.35, 0.57, 0.36),
        (48, 52, 0.57, 0.36, 0.57, 0.35),
        (52, 56, 0.57, 0.35, 0.57, 0.37),
        (56, 60, 0.57, 0.37, 0.57, 0.35),
        (60, 64, 0.57, 0.35, 0.57, 0.36),
        (64, 80, 0.57, 0.36, 0.57, 0.36),
        (80, 84, 0.57, 0.36, 0.57, 0.35),
        (84, 88, 0.57, 0.35, 0.57, 0.37),
        (88, 92, 0.57, 0.37, 0.57, 0.36),
        (92, 96, 0.57, 0.36, 0.57, 0.36),
    ]
    for args in moves1:
        cb.move(1, *args)
    rotates1 = [
        (0, 32, 0, 0),
        (32, 36, 0, 5), (36, 40, 5, 0), (40, 44, 0, -5), (44, 48, -5, 0),
        (48, 52, 0, 5), (52, 56, 5, 0), (56, 60, 0, -5), (60, 64, -5, 0),
        (64, 80, 0, 0),
        (80, 84, 0, 5), (84, 88, 5, 0), (88, 92, 0, -5), (92, 96, -5, 0),
    ]
    for args in rotates1:
        cb.rotate(1, *args)
    cb.alpha(1, 0, 32, 0.0, 0.0)
    cb.alpha(1, 32, 64, 1.0, 1.0)
    cb.alpha(1, 64, 80, 0.0, 0.0)
    cb.alpha(1, 80, 88, 1.0, 1.0)
    cb.alpha(1, 88, 90, 0.0, 0.0)

    speed_changes = [(32, 1.15), (48, 1.35), (64, 1.0), (80, 1.35), (88, 1.0)]
    cb.speed_plan(0, speed_changes)
    cb.speed_plan(1, speed_changes)

    # ---- intro 4-8: one line, sparse ---------------------------------------
    cb.tap(4.0, -2.0)
    cb.tap(4.5, 2.0)
    cb.tap(5.0, -1.0)
    cb.drag(5.5, 1.0, above=False)
    cb.tap(6.0, -2.5)
    cb.tap(6.5, 2.5, above=False)
    cb.tap(7.0, 0.0)
    cb.flick(7.5, 2.0)

    # ---- verse 8-24: single line, 8th-note drive ----------------------------
    # 8-12
    cb.tap(8.0, -2.5)
    cb.tap(8.5, 2.5)
    cb.tap(9.0, -1.5)
    cb.tap(9.5, 1.5)
    cb.drag(10.0, -2.5)
    cb.tap(10.5, 2.5)
    cb.tap(11.0, -1.5)
    cb.flick(11.5, 1.5)
    # 12-16
    cb.hold(12.0, 1.0, -2.0)
    cb.tap(12.5, 2.0)
    cb.tap(13.0, 0.0)
    cb.tap(13.5, 2.5)
    cb.tap(14.0, -2.5)
    cb.drag(14.5, 0.0)
    cb.tap(15.0, 2.5)
    cb.tap(15.5, -2.5)
    # 16-20
    cb.tap(16.0, -3.0)
    cb.tap(16.5, 3.0)
    cb.tap(17.0, -1.5)
    cb.tap(17.5, 1.5)
    cb.tap(18.0, -3.0)
    cb.tap(18.5, 3.0)
    cb.drag(19.0, -1.5)
    cb.flick(19.5, 1.5)
    # 20-24
    cb.tap(20.0, -3.0)
    cb.tap(20.5, 3.0)
    cb.tap(21.0, -1.5)
    cb.flick(21.5, 1.5)
    cb.tap(22.0, -3.0)
    cb.drag(22.5, 0.0)
    cb.tap(23.0, 3.0)
    cb.flick(23.5, 0.0)

    # ---- build 32-48: dual line, escalating --------------------------------
    # 32-36
    cb.tap(32.0, -3.5, 0)
    cb.tap(32.0, 3.5, 1)
    cb.tap(32.5, -1.5, 0)
    cb.tap(33.0, 1.5, 1)
    cb.tap(33.5, -3.0, 0)
    cb.tap(34.0, 3.0, 1)
    cb.tap(34.5, -1.0, 0)
    cb.tap(35.0, 2.0, 1)
    cb.tap(35.5, -3.5, 0)
    cb.tap(35.5, 1.0, 1)
    # 36-40
    cb.tap(36.0, -3.5, 0)
    cb.tap(36.0, 3.5, 1)
    cb.tap(36.5, -1.5, 0)
    cb.tap(37.0, -3.0, 0)
    cb.tap(37.0, 1.5, 1)
    cb.flick(37.5, -1.0, 0)
    cb.tap(38.0, -3.5, 0)
    cb.tap(38.0, 3.0, 1)
    cb.tap(38.5, -1.5, 0)
    cb.tap(39.0, -3.0, 0)
    cb.tap(39.0, 1.0, 1)
    cb.tap(39.5, -1.0, 0)
    # 40-44
    cb.tap(40.0, -3.5, 0)
    cb.tap(40.0, 3.5, 1)
    cb.tap(40.5, -1.5, 0)
    cb.tap(41.0, -3.0, 0)
    cb.tap(41.0, 1.5, 1)
    cb.drag(41.5, -1.0, 0)
    cb.tap(42.0, -3.5, 0)
    cb.tap(42.0, 3.0, 1)
    cb.tap(42.5, -1.5, 0)
    cb.flick(43.0, -3.0, 0)
    cb.tap(43.0, 2.0, 1)
    cb.tap(43.5, -1.0, 0)
    cb.tap(43.5, 1.0, 1)
    # 44-48
    cb.tap(44.0, -3.5, 0)
    cb.tap(44.0, 3.5, 1)
    cb.tap(44.5, -1.5, 0)
    cb.hold(45.0, 1.0, -2.5, 0)
    cb.tap(45.0, 1.5, 1)
    cb.tap(45.5, 3.0, 1)
    cb.tap(46.0, -3.5, 0)
    cb.drag(46.0, 1.5, 1)
    cb.tap(46.5, -1.5, 0)
    cb.tap(47.0, -3.0, 0)
    cb.tap(47.0, 2.5, 1)
    cb.flick(47.5, -1.0, 0)
    cb.flick(47.5, 3.5, 1)

    # ---- chorus 48-64: dual line, 8th streams with chords --------------------
    # 48-52
    cb.tap(48.0, -3.5, 0)
    cb.tap(48.0, 3.5, 1)
    cb.tap(48.5, -1.5, 0)
    cb.tap(49.0, 1.5, 1)
    cb.tap(49.5, -3.0, 0)
    cb.flick(50.0, -1.0, 0)
    cb.tap(50.0, 3.0, 1)
    cb.tap(50.5, -3.5, 0)
    cb.drag(50.5, 1.0, 1)
    cb.tap(51.0, 2.0, 1)
    cb.tap(51.5, -1.5, 0)
    cb.tap(51.5, 1.0, 1)
    # 52-56
    cb.tap(52.0, -3.5, 0)
    cb.tap(52.0, 3.5, 1)
    cb.tap(52.5, -1.5, 0)
    cb.tap(53.0, -3.0, 0)
    cb.tap(53.0, 1.5, 1)
    cb.tap(53.5, -1.0, 0)
    cb.hold(54.0, 1.0, -2.5, 0)
    cb.tap(54.0, 3.0, 1)
    cb.drag(54.5, 2.0, 1)
    cb.tap(55.0, -3.5, 0)
    cb.flick(55.0, 3.0, 1)
    cb.tap(55.5, -1.5, 0)
    cb.tap(55.5, 1.0, 1)
    # 56-60
    cb.tap(56.0, -3.5, 0)
    cb.tap(56.0, 3.5, 1)
    cb.tap(56.5, -1.5, 0)
    cb.tap(57.0, -3.5, 0)
    cb.tap(57.0, 1.5, 1)
    cb.tap(57.5, -1.5, 0)
    cb.tap(58.0, -3.0, 0)
    cb.tap(58.0, 3.0, 1)
    cb.drag(58.5, -1.0, 0)
    cb.flick(59.0, -3.5, 0)
    cb.tap(59.0, 1.0, 1)
    cb.tap(59.5, -1.5, 0)
    cb.tap(59.5, 2.5, 1)
    # 60-64
    cb.tap(60.0, -3.5, 0)
    cb.tap(60.0, 3.5, 1)
    cb.flick(60.5, -1.5, 0)
    cb.tap(61.0, -3.0, 0)
    cb.tap(61.0, 1.5, 1)
    cb.tap(61.5, -1.0, 0)
    cb.tap(61.5, 3.0, 1)
    cb.hold(62.0, 1.0, -2.5, 0)
    cb.drag(62.0, 2.0, 1)
    cb.tap(62.5, 3.5, 1)
    cb.tap(63.0, -3.5, 0)
    cb.tap(63.0, 1.5, 1)
    cb.tap(63.5, -1.5, 0)
    cb.flick(63.5, 2.5, 1)

    # ---- break 64-80: single line, wide and gentle ----------------------------
    # 64-68
    cb.hold(64.0, 1.5, -2.0)
    cb.drag(64.5, 2.0)
    cb.tap(65.5, 0.0)
    cb.tap(66.0, -2.5)
    cb.tap(66.5, 2.5)
    cb.drag(67.0, 0.0)
    cb.tap(67.5, 2.0)
    # 68-72
    cb.tap(68.0, -2.0)
    cb.tap(68.5, 2.0)
    cb.hold(69.0, 1.0, -1.5)
    cb.tap(69.5, 2.5)
    cb.tap(70.0, 0.0)
    cb.flick(70.5, 2.0)
    cb.tap(71.0, -2.0)
    cb.tap(71.5, 2.0)
    # 72-76
    cb.tap(72.0, -2.5)
    cb.tap(72.5, 2.5)
    cb.drag(73.0, -1.0)
    cb.drag(73.5, 1.0)
    cb.hold(74.0, 1.0, 0.0)
    cb.tap(75.0, -2.5)
    cb.tap(75.5, 2.5)
    # 76-80
    cb.tap(76.0, -3.0)
    cb.tap(76.5, 3.0)
    cb.tap(77.0, -1.5)
    cb.flick(77.5, 1.5)
    cb.tap(78.0, -3.0)
    cb.tap(78.5, 3.0)
    cb.tap(79.0, -1.5)
    cb.tap(79.5, 1.5)

    # ---- final 80-88: dual line, ends on two holds at beat 88 -----------------
    # 80-84
    cb.tap(80.0, -3.5, 0)
    cb.tap(80.0, 3.5, 1)
    cb.tap(80.5, -1.5, 0)
    cb.tap(81.0, -3.5, 0)
    cb.tap(81.0, 1.5, 1)
    cb.tap(81.5, -1.5, 0)
    cb.tap(82.0, -3.0, 0)
    cb.tap(82.0, 3.0, 1)
    cb.drag(82.5, -1.0, 0)
    cb.flick(83.0, -3.5, 0)
    cb.tap(83.0, 1.0, 1)
    cb.tap(83.5, -1.5, 0)
    cb.tap(83.5, 2.5, 1)
    # 84-88
    cb.tap(84.0, -3.5, 0)
    cb.tap(84.0, 3.5, 1)
    cb.tap(84.5, -1.5, 0)
    cb.tap(85.0, -3.0, 0)
    cb.tap(85.0, 1.5, 1)
    cb.flick(85.5, -1.0, 0)
    cb.flick(85.5, 2.5, 1)
    cb.hold(86.0, 2.0, -2.5, 0)
    cb.hold(86.5, 1.5, 2.5, 1)

    return cb


BUILDERS = {
    "neon-raster": build_neon_raster,
    "glass-current": build_glass_current,
    "signal-horizon": build_signal_horizon,
}


def build_chart(song_id: str) -> dict:
    return BUILDERS[song_id]().to_json()


def _ranking_fields(song: dict) -> dict[str, int]:
    """Validate and return the four difficulty constants of a demo song.

    The song-select screen derives its EZ/HD/IN/AT numbers and preview start
    from info.txt; `level` must agree with the IN constant ("IN Lv.<IN>").
    """
    rankings = song["rankings"]
    out = {key: int(rankings[key]) for key in ("EZ", "HD", "IN", "AT")}
    if not (out["EZ"] <= out["HD"] <= out["IN"] <= out["AT"]):
        raise ValueError(f"{song['id']}: rankings must be non-decreasing: {out}")
    expected_level = f"IN Lv.{out['IN']}"
    if song["level"] != expected_level:
        raise ValueError(f"{song['id']}: level {song['level']!r} does not match IN ranking ({expected_level!r})")
    return out


def write_charts(dry_run: bool = False) -> dict[str, dict]:
    """Build and write chart.json + info.txt for every demo song.

    `info.txt` carries the metadata the library and the Phigros-style song
    select screen read: Name / Composer / Illustrator / Charter / Level /
    Audio / Image / Chart plus the four difficulty constants
    (EZRanking / HDRanking / INRanking / ATRanking) and the preview start
    (SliceAudioStart). Community songs under assets/charts/community-* use the
    same keys (with Song / Picture in place of Audio / Image).

    Returns a mapping song id -> validation stats.
    """
    stats: dict[str, dict] = {}
    for song in SONGS:
        built = build_chart(song["id"])
        stats[song["id"]] = built["stats"]
        doc = built["doc"]
        rankings = _ranking_fields(song)
        slice_start = float(song["slice_audio_start"])
        folder = CHARTS_DIR / song["id"]
        if dry_run:
            continue
        folder.mkdir(parents=True, exist_ok=True)
        text = json.dumps(doc, ensure_ascii=False, separators=(",", ":"))
        (folder / "chart.json").write_text(text + "\n", encoding="utf-8")
        info = "\n".join(
            [
                f"Name: {song['title']}",
                f"Composer: {song['artist']}",
                f"Illustrator: {song['illustrator']}",
                f"Charter: {song['charter']}",
                f"Level: {song['level']}",
                "Audio: audio.ogg",
                "Image: cover.png",
                "Chart: chart.json",
                f"EZRanking: {rankings['EZ']}",
                f"HDRanking: {rankings['HD']}",
                f"INRanking: {rankings['IN']}",
                f"ATRanking: {rankings['AT']}",
                f"SliceAudioStart: {slice_start:.1f}",
                "",
            ]
        )
        (folder / "info.txt").write_text(info, encoding="utf-8")
    return stats


def _self_check() -> None:
    """Structural checks that do not need the C++ parser."""
    for song in SONGS:
        built = build_chart(song["id"])
        stats = built["stats"]
        doc = built["doc"]
        bpm = float(song["bpm"])
        rankings = _ranking_fields(song)
        slice_start = float(song["slice_audio_start"])
        assert 0.0 <= slice_start <= song["duration"] - 15.0, (
            f"{song['id']}: SliceAudioStart {slice_start} outside the 15s preview window"
        )
        # Every tick must convert back to an exact beat position, and every note
        # must sit inside its audio's useful window.
        for li, line in enumerate(doc["judgeLineList"]):
            for note in line["notesAbove"] + line["notesBelow"]:
                beat = note["time"] / TICKS_PER_BEAT
                assert abs(beat - round(beat * 4.0) / 4.0) < 1e-9, f"{song['id']}: off-grid note at beat {beat}"
                t = note["time"] * TICKS_PER_SECOND_SCALE / bpm
                assert 0.0 <= t <= song["duration"] - 1.0 + 1e-6, f"{song['id']}: note at {t:.2f}s out of range"
            assert line["speedEvents"], f"{song['id']}: line {li} has no speed events"
            assert line["speedEvents"][-1]["endTime"] == HOLD_END
        assert stats["kinds"].get("tap", 0) > 0
        assert stats["kinds"].get("drag", 0) > 0
        assert stats["kinds"].get("hold", 0) > 0
        assert stats["kinds"].get("flick", 0) > 0
        assert stats["lines"] >= 2
        print(
            f"  {song['id']}: {stats['notes']} notes ({stats['holds']} holds), "
            f"{stats['kinds']}, last note ends {stats['lastEnd']}s of {song['duration']}s, "
            f"EZ/HD/IN/AT={rankings['EZ']}/{rankings['HD']}/{rankings['IN']}/{rankings['AT']}, "
            f"preview {slice_start:.1f}s"
        )


if __name__ == "__main__":
    _self_check()
