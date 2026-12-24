#!/usr/bin/env python3
"""Noctuary's near layer in Empyrean: write or check the mirror under Core/near (29.11.2026).

Empyrean's near events are Noctuary's, note for note (Rene, 29.11.2026: "Wie bei Noctuary"): the scheduler (Near.h),
the voice a near event sounds on (Voice), the Near Source's models (Sources, SourcesNear), the voice filter and the
strike, and the three tables -- the 512 near presets, the artists' foreground tables (Auto) and the night guard. They
are not rewritten for Empyrean; they are Noctuary's files, copied byte for byte from its repository into Core/near
(headers under Core/near/ambient, the rest under Core/near/src), namespace ambient. Empyrean builds them as the
library AmbientNear (CMakeLists.txt) beside its own core; Core/near/NearShim.cpp gives the three things of
Noctuary's Params.cpp the voice links against (StackRatios, paramTable, findParam) and nothing else.

Home of record: Noctuary's repository (G:/Tools/VRAudio/AmbientSynth). Change a file there, then run this script
here; never edit the mirror. Empyrean builds alone (its repository is public on its own), so the copies are checked in.

Usage:
  sync_near.py                 copy every file from Noctuary (needs the family folder beside this repository)
  sync_near.py --check         exit 1 and name the files that differ from Noctuary's (or are missing)
  sync_near.py --root DIR      the family folder (default: two levels above this repository's Tools/family)

Line endings are kept as Noctuary has them (a byte copy); the check compares the text with them normalised, so a
checkout that turned LF into CRLF does not fail it. Standard library only.
"""
import argparse
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
#: the headers, from Noctuary's Core/include/ambient into Core/near/ambient
HEADERS = (
    "Near.h", "Clock.h", "Voice.h", "Sources.h", "Filter.h", "CircuitFilter.h", "Oversample.h", "ZPlane.h",
    "Modulation.h", "Params.h", "Dsp.h", "Constants.h", "Simd.h", "Tuning.h", "Cosmos.h", "CycleTable.h", "Effects.h",
)
#: the sources and tables, from Noctuary's Core/src into Core/near/src
SOURCES = (
    "Voice.cpp", "Sources.cpp", "SourcesNear.cpp", "Filter.cpp", "ZPlane.cpp", "ZPlaneBank.inc", "Modulation.cpp",
    "Tuning.cpp", "HarmonicEntropy.inc", "CycleTable.cpp", "Cosmos.cpp", "Clock.cpp",
    "NearPresets.inc", "NearAuto.inc", "NearNight.inc",
)


def pairs(root):
    """Every (Noctuary's file, the mirror's file) pair."""
    home = os.path.join(root, "AmbientSynth", "Core")
    for name in HEADERS:
        yield os.path.join(home, "include", "ambient", name), os.path.join(REPO, "Core", "near", "ambient", name)
    for name in SOURCES:
        yield os.path.join(home, "src", name), os.path.join(REPO, "Core", "near", "src", name)


def text(path):
    """The file's bytes with CRLF turned into LF."""
    with open(path, "rb") as f:
        return f.read().replace(b"\r\n", b"\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--check", action="store_true", help="only compare, exit 1 on a difference")
    ap.add_argument("--root", default=os.path.dirname(REPO), help="the family folder (holds AmbientSynth)")
    args = ap.parse_args()
    bad = []
    for src, dst in pairs(args.root):
        if not os.path.isfile(src):
            raise SystemExit(f"sync_near: {src} not found (is --root the family folder?)")
        if args.check:
            if not os.path.isfile(dst) or text(src) != text(dst):
                bad.append(os.path.relpath(dst, REPO))
            continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if not os.path.isfile(dst) or text(src) != text(dst):
            shutil.copyfile(src, dst)
            print("copied", os.path.relpath(dst, REPO))
    # The shim's copy of the unison stacks (Core/near/NearShim.cpp): the rows as Noctuary's Params.cpp has them.
    head = b"const double StackRatios[NumStacks][6] = {"
    params = text(os.path.join(args.root, "AmbientSynth", "Core", "src", "Params.cpp"))
    rows = params[params.index(head):params.index(b"};", params.index(head)) + 2]
    if rows not in text(os.path.join(REPO, "Core", "near", "NearShim.cpp")):
        bad.append("Core/near/NearShim.cpp (StackRatios: copy the rows from Noctuary's Params.cpp)")
    if args.check:
        if bad:
            print("sync_near: differs from Noctuary's:", *bad, sep="\n  ")
            sys.exit(1)
        print(f"sync_near: {len(HEADERS) + len(SOURCES)} files the same as Noctuary's")
    elif bad:
        print("sync_near: by hand:", *bad, sep="\n  ")


if __name__ == "__main__":
    main()
