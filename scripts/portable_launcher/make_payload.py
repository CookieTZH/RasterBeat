"""Build the embedded runtime payload (payload.zip) for the portable launcher.

Usage: python make_payload.py <release_stage_dir> <payload.zip> [--version v0.2.0dev1]

The payload contains everything rasterbeat.exe needs at runtime plus README,
CHANGELOG and third_party licenses. Docs, tests and community charts are not
included (the release stage already excludes community charts).
"""
import os
import sys
import zipfile

TOP_FILES = ["rasterbeat.exe", "SDL3.dll", "README.md", "CHANGELOG.md"]
TOP_DIRS = ["assets", "resources", "third_party"]


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    stage, out = sys.argv[1], sys.argv[2]
    if not os.path.isfile(os.path.join(stage, "rasterbeat.exe")):
        print(f"error: {stage} does not look like a release stage (missing rasterbeat.exe)")
        return 1
    files = []
    for name in TOP_FILES:
        path = os.path.join(stage, name)
        if os.path.isfile(path):
            files.append((name, path))
    for name in TOP_DIRS:
        root = os.path.join(stage, name)
        if not os.path.isdir(root):
            print(f"error: missing directory {root}")
            return 1
        for base, _dirs, names in os.walk(root):
            for fn in sorted(names):
                full = os.path.join(base, fn)
                rel = os.path.relpath(full, stage).replace(os.sep, "/")
                files.append((rel, full))
    files.sort()
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=7) as zf:
        for arc, full in files:
            zf.write(full, arc)
    total = sum(os.path.getsize(p) for _, p in files)
    print(f"payload: {len(files)} files, {total / 1048576:.2f} MB raw -> {os.path.getsize(out) / 1048576:.2f} MB zip")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
