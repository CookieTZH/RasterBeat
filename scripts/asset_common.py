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
SONGS = [
    {
        "id": "neon-raster",
        "title": "Neon Raster",
        "artist": "RasterBeat Synth Lab",
        "charter": "RasterBeat",
        "illustrator": "RasterBeat Synth Lab",
        "level": "IN Lv.11",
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
        "illustrator": "RasterBeat Synth Lab",
        "level": "IN Lv.12",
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
        "illustrator": "RasterBeat Synth Lab",
        "level": "IN Lv.14",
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
