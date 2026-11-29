"""The conductor at Robert Rich's pace (29.11.2026, after Noctuary's Tools/library/rich_pace.py).

Rich's 159 arhythmic recordings (GranularSynth/Tools/presets/rich_measure.py): a note stands a median 6 .. 7.5 s, 5 .. 8
sound, the harmony moves 7 .. 15 times a minute. This bank held its notes far longer -- Chords mode exchanged a voice every Autoplay "Every", a median 67 s, so a note lived about five minutes. So every preset: Hold 6 .. 10 s, Event Rate and Every 8 / Density s, the second conductor 30 / its Density.
make_presets.py runs paced() on every preset; run this file to bring Core/src/Presets.inc there without regenerating.
"""
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))


def paced(p):
    """
    A preset's conductor at Rich's pace.
    @param[in,out] p  the preset's values, name -> value (strings or numbers)
    @return p
    """
    d = max(1.0, float(p.get("brain_density", 5)))
    d2 = max(1.0, float(p.get("brain2_density", 2)))
    rate = max(2.0, round(8.0 / d, 2))
    p["brain_rate"] = rate
    p["auto_rate"] = rate
    p["brain_hold_min"] = 6.0
    p["brain_hold_max"] = 10.0
    p["brain2_rate"] = max(2.0, round(30.0 / d2, 1))
    return p


def main():
    path = os.path.join(ROOT, "Core", "src", "Presets.inc")
    text = open(path, encoding="utf-8", newline="").read()
    n = [0]

    def fix(m):
        vals = dict(kv.split("=", 1) for kv in m.group(2).split() if "=" in kv)
        paced(vals)
        n[0] += 1
        return m.group(1) + " ".join("%s=%s" % (k, ("%.4g" % v) if isinstance(v, float) else v)
                                     for k, v in vals.items()) + m.group(3)

    text = re.sub(r'(\{ "[^"]+", \d+, ")([^"]*)(")', fix, text)
    if "--check" not in sys.argv:
        open(path, "w", encoding="utf-8", newline="").write(text)
    print("%d presets paced" % n[0])


if __name__ == "__main__":
    main()
