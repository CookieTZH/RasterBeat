#!/usr/bin/env python3
"""Generate every original demo asset used by RasterBeat.

Usage (from the repository root):

    <python-with-numpy-pillow> scripts/generate_assets.py
    <python-with-numpy-pillow> scripts/generate_assets.py --only music,charts,covers,icons

What it produces
----------------
  assets/icon.png, resources/icon.png       copied from doc/img/icon.png (the
                                            project's own brand icon; never redrawn)
  resources/rasterbeat.ico                  copied from D:\\RasterBeat\\icon\\rasterbeat.ico
                                            (existing vendor icon; never redrawn)
  assets/charts/<id>/audio.ogg              3 original tracks, synthesised by
                                            asset_synth.py and encoded with ffmpeg
  assets/charts/<id>/cover.png              1024x1024 original procedural art
  assets/covers/<id>.png                    the same covers, for the library grid
  assets/charts/<id>/chart.json             original official-Phigros-v3 chart
  assets/charts/<id>/info.txt               metadata sidecar (name / artist /
                                            illustrator / charter / level /
                                            EZRanking / HDRanking / INRanking /
                                            ATRanking / SliceAudioStart)

This script only produces the three ORIGINAL demo songs. Community songs under
assets/charts/community-* are local-only (git-ignored) third-party packages and
are never generated or modified here; they follow the same info.txt keys.
`--only charts` rewrites only the originals' chart.json + info.txt (no audio /
cover re-encode), so it is safe to re-run after tweaking metadata.

Dependencies: numpy + Pillow (for covers) and ffmpeg with libvorbis on PATH or
at C:\\Dev\\Environments\\ffmpeg\\bin\\ffmpeg.exe. The WAV masters are written to
build_assets/wav/ (git-ignored) so the encode step is reproducible.

All audio, artwork and charts are original works created for RasterBeat. No
official Phigros assets and no third-party samples are used.
"""

from __future__ import annotations

import argparse
import shutil
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np

from asset_common import ASSETS, CHARTS_DIR, COVERS_DIR, RESOURCES, ROOT, SAMPLE_RATE, SONGS
from asset_charts import _self_check, write_charts

BUILD_DIR = ROOT / "build_assets"
WAV_DIR = BUILD_DIR / "wav"
FFMPEG_CANDIDATES = [
    Path(r"C:\Dev\Environments\ffmpeg\bin\ffmpeg.exe"),
    Path("ffmpeg"),
]
USB_ICON_DIR = Path(r"D:\RasterBeat\icon")
DOC_ICON = ROOT / "doc" / "img" / "icon.png"


def log(message: str) -> None:
    print(message, flush=True)


# ---------------------------------------------------------------------------
# Icons
# ---------------------------------------------------------------------------

def copy_icons() -> None:
    log("[icons]")
    if not DOC_ICON.exists():
        raise SystemExit(f"missing brand icon: {DOC_ICON}")
    ASSETS.mkdir(parents=True, exist_ok=True)
    RESOURCES.mkdir(parents=True, exist_ok=True)
    for target in (ASSETS / "icon.png", RESOURCES / "icon.png"):
        shutil.copyfile(DOC_ICON, target)
        log(f"  copied doc/img/icon.png -> {target.relative_to(ROOT)} ({target.stat().st_size} bytes)")

    # The .ico files come from the USB project folder. Keep the existing copy
    # in resources/ when the USB folder is not mounted so the build still works.
    ico_pairs = [
        (USB_ICON_DIR / "rasterbeat.ico", RESOURCES / "rasterbeat.ico"),
        (USB_ICON_DIR / "rasterbeat-round.ico", RESOURCES / "rasterbeat-round.ico"),
    ]
    for source, target in ico_pairs:
        if source.exists():
            shutil.copyfile(source, target)
            log(f"  copied {source} -> {target.relative_to(ROOT)} ({target.stat().st_size} bytes)")
        elif target.exists():
            log(f"  {source} not found; keeping existing {target.relative_to(ROOT)} ({target.stat().st_size} bytes)")
        else:
            raise SystemExit(f"missing icon: neither {source} nor {target} exists")


# ---------------------------------------------------------------------------
# Music
# ---------------------------------------------------------------------------

def find_ffmpeg() -> str:
    for candidate in FFMPEG_CANDIDATES:
        if candidate.name == "ffmpeg":
            found = shutil.which("ffmpeg")
            if found:
                return found
        elif candidate.exists():
            return str(candidate)
    raise SystemExit(
        "ffmpeg not found; install it or edit FFMPEG_CANDIDATES in scripts/generate_assets.py"
    )


def write_wav(path: Path, samples: np.ndarray) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    pcm = np.clip(samples.astype(np.float64), -1.0, 1.0)
    pcm = (pcm * 32767.0).astype("<i2")
    with wave.open(str(path), "wb") as handle:
        handle.setnchannels(2)
        handle.setsampwidth(2)
        handle.setframerate(SAMPLE_RATE)
        handle.writeframes(pcm.tobytes())


def encode_ogg(wav_path: Path, ogg_path: Path, ffmpeg: str) -> None:
    ogg_path.parent.mkdir(parents=True, exist_ok=True)
    command = [
        ffmpeg,
        "-hide_banner",
        "-loglevel", "error",
        "-y",
        "-i", str(wav_path),
        "-c:a", "libvorbis",
        "-b:a", "112k",
        "-ar", str(SAMPLE_RATE),
        "-ac", "2",
        "-map_metadata", "-1",
        str(ogg_path),
    ]
    result = subprocess.run(command, capture_output=True, text=True)
    if result.returncode != 0:
        raise SystemExit(f"ffmpeg failed for {wav_path.name}:\n{result.stderr}")


def generate_music(only_ids: list[str] | None = None) -> None:
    from asset_synth import render_song

    ffmpeg = find_ffmpeg()
    log(f"[music] ffmpeg: {ffmpeg}")
    for song in SONGS:
        if only_ids and song["id"] not in only_ids:
            continue
        wav_path = WAV_DIR / f"{song['id']}.wav"
        ogg_path = CHARTS_DIR / song["id"] / "audio.ogg"
        samples = render_song(song["id"])
        write_wav(wav_path, samples)
        encode_ogg(wav_path, ogg_path, ffmpeg)
        size_kb = ogg_path.stat().st_size / 1024.0
        log(f"  {song['id']}: {samples.shape[0] / SAMPLE_RATE:.2f}s -> {ogg_path.relative_to(ROOT)} ({size_kb:.0f} KB)")


# ---------------------------------------------------------------------------
# Charts + covers
# ---------------------------------------------------------------------------

def generate_charts() -> None:
    log("[charts]")
    stats = write_charts()
    for song in SONGS:
        s = stats[song["id"]]
        log(
            f"  {song['id']}: {s['notes']} notes ({s['holds']} holds) · {s['kinds']} · "
            f"last note ends {s['lastEnd']}s / audio {song['duration']}s"
        )
    log("  self-check:")
    _self_check()


def generate_covers() -> None:
    from asset_covers import write_covers

    log("[covers]")
    write_covers()
    for song in SONGS:
        source = COVERS_DIR / f"{song['id']}.png"
        target = CHARTS_DIR / song["id"] / "cover.png"
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source, target)
        log(f"  {source.relative_to(ROOT)} -> {target.relative_to(ROOT)} ({target.stat().st_size / 1024:.0f} KB)")


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate RasterBeat demo assets (original works only).")
    parser.add_argument(
        "--only",
        default="icons,music,charts,covers",
        help="comma-separated subset of: icons,music,charts,covers (default: all)",
    )
    args = parser.parse_args(argv)
    steps = [s.strip() for s in args.only.split(",") if s.strip()]
    valid = {"icons", "music", "charts", "covers"}
    unknown = [s for s in steps if s not in valid]
    if unknown:
        parser.error(f"unknown step(s): {', '.join(unknown)}")

    log(f"RasterBeat asset generator · repo {ROOT}")
    if "icons" in steps:
        copy_icons()
    if "music" in steps:
        generate_music()
    if "charts" in steps:
        generate_charts()
    if "covers" in steps:
        generate_covers()
    log("done.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
