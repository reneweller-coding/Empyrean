"""The presets as their conductor plays them: foundation, highs and loudness, into Tools/presets/played.tsv.

What descriptors.py knows of a preset is a held chord of fourteen seconds; whether it stands on a bass when it PLAYS that
cannot say (Noctuary, 02.01.2027: the rank correlation of its table's share and the played one was 0.23). Per preset the
share of the loudness under 160 Hz, the part over 1.4 kHz in dB of the whole and the LUFS, over the seconds after the first
twenty (additiv_presets --register, K-weighted). make_journeys.py holds its stations to them.

    python Tools/presets/played.py NAMES.txt        the presets of the file, one name a line
    python Tools/presets/played.py --journeys FILE  every preset a Journeys.inc names
    --jobs N  engines at once (3)    --most N  no more than so many this time    --again  measure what is there already

On the card: run it through G:/Tools/Games/gpu_card.py. Kept after every 60 presets, so a run that was stopped goes on.
"""
import argparse
import json
import os
import pathlib
import subprocess
import tempfile
import time

ROOT = pathlib.Path(__file__).resolve().parents[2]
TABLE = ROOT / "Tools" / "presets" / "played.tsv"
EXE = ROOT / "bin" / "msvc" / "additiv_presets.exe"
HEADER = "# Tools/presets/played.py: name, share of the loudness under 160 Hz, dB over 1.4 kHz, LUFS, as the conductor plays it\n"
CHUNK, SECONDS = 60, 55
QUIET = (0x4000 | 0x08000000) if os.name == "nt" else 0   # below normal, no window


def load():
    """name -> (share 0 .. 1, highs dB, LUFS); {} when nothing has been measured."""
    if not TABLE.exists():
        return {}
    rows = (x.split("\t") for x in TABLE.read_text(encoding="utf-8").splitlines() if x and not x.startswith("#"))
    return {r[0]: tuple(float(v) for v in r[1:4]) for r in rows}


def save(table):
    """Writes the table, by name."""
    text = HEADER + "".join("%s\t%.3f\t%.1f\t%.1f\n" % ((n,) + tuple(table[n])) for n in sorted(table))
    part = TABLE.with_suffix(".part")
    part.write_bytes(text.encode("utf-8"))
    os.replace(part, TABLE)


def journeys_names(path):
    """Every preset a Journeys.inc names, sorted."""
    text = pathlib.Path(path).read_text(encoding="utf-8").replace("\\n", "\n")
    return sorted({x.split(" | ")[0] for x in text.split("\n") if x.count(" | ") == 2 and not x.lstrip(' "').startswith("#")})


def measure(names, jobs, exe=EXE):
    """The rows of some presets, from one run of the program."""
    with tempfile.TemporaryDirectory() as tmp:
        wanted, got = os.path.join(tmp, "names.txt"), os.path.join(tmp, "rows.jsonl")
        pathlib.Path(wanted).write_text("\n".join(names) + "\n", encoding="utf-8")
        p = subprocess.run([str(exe), "--names", wanted, "--register", got, "--seconds", str(SECONDS), "--jobs", str(jobs),
                            "--own-gain"], capture_output=True, creationflags=QUIET, env=dict(os.environ, ADDITIV_MUTE="1"))
        if p.returncode != 0:
            raise SystemExit((p.stdout + p.stderr)[-400:].decode("utf-8", "replace"))
        rows = [json.loads(x) for x in pathlib.Path(got).read_text(encoding="utf-8").splitlines()]
    return {r["preset"]: (r["ground"], r["highs"], r["lufs"]) for r in rows}


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("names", nargs="?")
    ap.add_argument("--journeys")
    ap.add_argument("--jobs", type=int, default=3)
    ap.add_argument("--most", type=int, default=0)
    ap.add_argument("--again", action="store_true")
    ap.add_argument("--exe", default=str(EXE), help="another build than the one in bin")
    a = ap.parse_args()
    wanted = journeys_names(a.journeys) if a.journeys else \
        [x.strip() for x in open(a.names, encoding="utf-8") if x.strip()]
    table = load()
    todo = wanted if a.again else [n for n in wanted if n not in table]
    todo = todo[:a.most] if a.most else todo
    print("%d presets, %d to measure" % (len(wanted), len(todo)), flush=True)
    t0 = time.time()
    for k in range(0, len(todo), CHUNK):
        table.update(measure(todo[k:k + CHUNK], a.jobs, os.path.abspath(a.exe)))
        save(table)
        done = min(k + CHUNK, len(todo))
        print("%d of %d, %.1f s each" % (done, len(todo), (time.time() - t0) / done), flush=True)


if __name__ == "__main__":
    main()
