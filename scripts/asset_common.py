"""Shared constants and metadata for the RasterBeat demo-asset generators.

All demo music, artwork and charts are original works synthesised or drawn by
these scripts. No third-party (and in particular no official Phigros) audio,
artwork, fonts, logos or chart data is used.
"""

from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ASSETS = ROOT / "assets"
CHARTS_DIR = ASSETS / "charts"
COVERS_DIR = ASSETS / "covers"
RESOURCES = ROOT / "resources"

SAMPLE_RATE = 44100

# Demo songs. `duration` is the exact audio length in seconds; every song is a
# whole number of bars at its tempo so the charts can sit on the beat grid.
#
# These are the three ORIGINAL demo songs produced by this pipeline (audio,
# cover, chart, info.txt). Community songs live under assets/charts/community-*
# (local-only, git-ignored, not generated here); they carry the same info.txt
# keys so the library and the song-select screen can read every entry alike.
#
# `rankings` are the four difficulty constants written to info.txt as
# EZRanking / HDRanking / INRanking / ATRanking; `level` must stay in sync with
# the IN constant ("IN Lv.<INRanking>"). `slice_audio_start` is the preview
# start in seconds (SliceAudioStart) used by the song-select preview loop.
SONGS = [
    {
        "id": "neon-raster",
        "title": "Neon Raster",
        "artist": "RasterBeat Synth Lab",
        "charter": "RasterBeat",
        "illustrator": "RasterBeat Visual Lab",
        "level": "IN Lv.11",
        "rankings": {"EZ": 4, "HD": 7, "IN": 11, "AT": 12},
        "slice_audio_start": 8.0,
        "bpm": 120.0,
        "duration": 36.0,
        "bars": 18,
        "color": "#ff4fd8",
        "accent": "#45e6ff",
        "tagline": "120 BPM · Synthwave · 霓虹网格",
    },
    {
        "id": "glass-current",
        "title": "Glass Current",
        "artist": "RasterBeat Synth Lab",
        "charter": "RasterBeat",
        "illustrator": "RasterBeat Visual Lab",
        "level": "IN Lv.12",
        "rankings": {"EZ": 5, "HD": 8, "IN": 12, "AT": 13},
        "slice_audio_start": 8.0,
        "bpm": 140.0,
        "duration": 36.0,
        "bars": 21,
        "color": "#57f2d6",
        "accent": "#8c9bff",
        "tagline": "140 BPM · Glass arp · 玻璃洋流",
    },
    {
        "id": "signal-horizon",
        "title": "Signal Horizon",
        "artist": "RasterBeat Synth Lab",
        "charter": "RasterBeat",
        "illustrator": "RasterBeat Visual Lab",
        "level": "IN Lv.14",
        "rankings": {"EZ": 7, "HD": 10, "IN": 14, "AT": 15},
        "slice_audio_start": 8.0,
        "bpm": 160.0,
        "duration": 36.0,
        "bars": 24,
        "color": "#ff8a3d",
        "accent": "#ff4f9a",
        "tagline": "160 BPM · Signal wave · 地平线信号",
    },
]


def song_by_id(song_id: str) -> dict:
    for song in SONGS:
        if song["id"] == song_id:
            return song
    raise KeyError(f"unknown song id: {song_id}")
