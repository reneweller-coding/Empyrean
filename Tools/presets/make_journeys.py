"""make_journeys.py: the journeys Empyrean comes with -- into Core/src/Journeys.inc.

A journey (Core/include/additiv/Journey.h) is presets in a row, each held for a while drawn from a
range and glided into the next; the last one plays on when it is over. After Noctuary's
Tools/make_journeys.py, which stands on its library's measurement. Here every preset is a point in two spaces at once
(19.11.2026; before, in the second alone):
  what it measures -- work/presets/descriptors.json (or its checked-in copy, descriptors.py), what
      additiv_presets --describe hears of a chord of fourteen seconds and the map and the search by example read:
      its brightness, its motion, its width, its noise, each as z-scores over the bank -- two thirds of the distance
      (PARAM_SHARE);
  how it is set -- tilt, brightness, the cloud's width, shimmer, the motion, the envelope, the space, the filter, the
      effects, the conductor's pace, each normalised in its parameter's own (skewed) domain -- the other third: four
      measures do not tell a tuning, a hall or an effect from another, and the parameters do.
A preset the descriptions lack stands on its parameters alone (the run says how many).

For every group, two journeys of twelve:

  <Group> - Journey   twelve presets spread across the group (farthest-point sampling from its
                      medoid, so they are its different faces), ordered as a chain of nearest
                      neighbours, so every glide is a step to something close.
  <Group> - Night     the twelve stillest -- the least measured motion, the darkest, the least noise, and of the
                      parameters the least motion, shimmer, ripple and sync, the slowest attacks and the slowest
                      conductor -- chained the same way: the version for falling asleep.

And twenty-two whole nights across groups (two from the sleep concerts, one each from the visions, the swarms and
currents, the halls and orbits, the harmonic lives, the dreams and phantoms, the weather and growth, the rooms and
topology, the night and illusions, the choruses and mirrors, the deep floors, the stars and gravity, the light and depth, the plasma and voice): twenty-four presets, the stillest few
of every group in a family of groups, chained, timed as the nights.

How long a step stays is the preset's own (19.11.2026, as in Noctuary): what moves by itself -- the motion, the life,
sync and ripple, the streams, shimmer and drift, the conductor's pace, the figures -- is held longest, what stands
still is left soon -- half by the measured motion, half by the parameters (a chord of fourteen seconds does not
show a conductor that changes its notes every few minutes, or a figure). The third that moves least is held 1:30-3:00 (nights 3-6 minutes), the third that moves most
6-10 (nights 10-15), the rest between, never two long or two short ones in a row; the glide grows with the stay.
Before, every step of a journey drew from the same six to twelve minutes, of a night ten to eighteen, of a whole
night twelve to twenty.

A nearest neighbour here is a preset that sounds alike in four measures and is set alike, which is the promise of a
gentle glide, not of a good one. What a glide does was measured (20.11.2026, plan D2,
Tools/presets/journey_transitions.py): at its middle the scale and its root change, and every note that sounds kept
its key and was retuned into the new scale within seconds -- the conductors are not restarted, their chord stays.
Since 20.11.2026 a note that sounds then keeps its pitch until it ends (Engine::setHoldPitch, plan D2b), and the
broken pairs are those measured so (journey_transitions.py --hold-pitch 1); the numbers below are of before.
Between two presets of one scale on different roots a sixth of the register's keys move by a quarter tone or more (in
JI 7-limit, whatever the fifths between the roots: its keys snap), between two scales half of them; a note retuned so
stands against the notes chosen after it, and there the outgoing and the incoming chord rub (measured: a minor second
for more than five seconds in a fifth of the shipped journeys' glides of 19./20.11.2026, in a quarter of those between
two roots of one scale, in 3 % of those within one tuning). So a step between two tunings costs
(tuning_cost): nothing within one tuning, ROOT_COST between the roots of one scale (a little more for every fifth
between them, and ROOT_TRITONE more for a tritone, which rubbed in a third of the glides), SCALE_COST between two
scales; and a pair measured as broken -- more than five seconds of a minor
second between the outgoing and the incoming chord, or a level dip or peak of more than 3 LU --
(Tools/presets/journey_bad_pairs.tsv, written by journey_transitions.py) costs BAD_COST, so the chain and its
untangling go round it where they can.

    python Tools/presets/make_journeys.py [--out FILE]      (FILE: a candidate, instead of Core/src/Journeys.inc)
"""
import math
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "Core" / "src" / "Journeys.inc"
PARAM_SHARE = 1.0 / 3.0   # of the distance's spread, the parameters'; the measures have the rest
# What a step between tunings costs, added to the distance (whose median step between neighbours is about 2):
ROOT_COST = 0.35     # one scale, another root (and ROOT_FIFTH more for each fifth between the two roots)
ROOT_FIFTH = 0.0     # measured: one to five fifths rubbed alike (23 to 27 % of the glides)
ROOT_TRITONE = 6.0   # and roots a tritone apart (34 %): kept apart (the ctest journeys allows none)
SCALE_COST = 0.25    # another scale (or another Purity, key map or A4): 15 % of the glides rubbed
BAD_COST = 0.75      # a pair measured as broken (journey_bad_pairs.tsv), either way round
BAD_PAIRS = pathlib.Path(__file__).resolve().parent / "journey_bad_pairs.tsv"
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import descriptors  # noqa: E402
import make_presets  # noqa: E402
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "family"))
from family_constants import CONCERT_A  # noqa: E402

# What is heard, and how much each counts in the distance.
FEATURES = {
    "tilt": 1.5, "brightness": 1.5, "cloud_width": 1.0, "shimmer": 1.0, "drift": 0.5, "inharmonic": 1.0, "odd_even": 0.7,
    "attack": 1.0, "release": 0.7, "depth": 1.0, "far_level": 0.7, "air": 0.8, "presence": 0.5,
    "motion_depth": 1.0, "modal_level": 0.6, "delay_mix": 0.4, "spec_mix": 0.5, "melt_mix": 0.7, "memory_level": 0.4,
    "life_depth": 0.6, "sync_depth": 0.6, "ripple_depth": 0.6, "auto_rate": 0.8, "purity": 0.4,
    # Phases 30 and 31: nought in every preset before them, so their journeys stay as they were
    "harp": 0.6, "thunder": 0.5, "ice": 0.5, "stream_depth": 0.5, "risset": 0.5, "night_arc": 0.4, "chorus": 0.6,
    "mirror": 0.5,
    # Phase 32: the floor beside the foundation
    "pedal": 0.4, "pressure": 0.5, "floor_sub": 0.5, "floor_fifth": 0.4,
    # Phase 33: space
    "star": 0.6, "black_hole": 0.5, "merger": 0.4, "redshift": 0.5,
    # Phase 34: light and depth
    "scintillation": 0.5, "lines": 0.6, "absorption": 0.5, "wreck": 0.5, "sofar": 0.5,
    # Phase 35: plasma and voice
    "magneto": 0.5, "dawn_chorus": 0.4, "throat": 0.6, "throat_sub": 0.4,
}
# The stillness: what moves, brightens or hurries (lower is stiller).
STILL = {"motion_depth": 1.0, "shimmer": 1.0, "brightness": 1.0, "ripple_depth": 1.0, "sync_depth": 0.7, "air": 0.5,
         "attack": -1.0, "auto_rate": -1.0, "tilt": -0.8, "thunder": 0.5, "risset": 0.5, "chorus": 0.3}

# What moves by itself (higher moves more): how long a step is held. The conductor's pace and the figures are
# added in self_motion().
MOTION = {"motion_depth": 1.0, "life_depth": 1.0, "sync_depth": 0.7, "ripple_depth": 0.7, "stream_depth": 0.6,
          "shimmer": 0.5, "drift": 0.5, "risset": 0.5, "night_arc": 0.4, "thunder": 0.3, "chorus": 0.3}
TIMINGS = {   # short, middle, long: (dwell, glide)
    "journey": [("1:30-3:00", "0:30-1:00"), ("3:00-6:00", "0:45-1:30"), ("6:00-10:00", "1:00-2:00")],
    "night": [("3:00-6:00", "1:00-2:00"), ("6:00-10:00", "1:30-2:30"), ("10:00-15:00", "2:00-3:30")],
}

WHOLE_NIGHTS = [
    ("Whole Night - Sleep Concert", ["Sleep Concert", "Night Gardens", "Ghosts & Memory", "Choirs", "Strings"]),
    ("Whole Night - Deep Space", ["Deep Space", "Dark Drones", "Melting Spectra", "Resonant Halls", "Shepard & Tides"]),
    ("Whole Night - Living Systems", ["Living Fields", "Turing Gardens", "Synchrony", "Flocks", "Night Gardens", "Reservoir Minds",
                                      "Self-Listening", "Strange Attractors"]),
    ("Whole Night - Tides", ["Waves", "Shepard & Tides", "Ripples", "Pendulums", "Glissandi", "Air & Noise"]),
    ("Whole Night - Lullabies", ["Lullabies", "Cradle", "Slow Breath", "Afterglow", "Twilight Choirs", "Moonlight"]),
    ("Whole Night - Deep Sleep", ["Deep Sleep", "Warm Drones", "Starfield", "Ocean Sleep", "Slow Tides", "Night Rain", "Dream Drift",
                                  "Hypnagogia"]),
    ("Whole Night - Visions", ["Kaleidoscopes", "Spirals", "Ink & Flow", "Feedback Loops", "Raindrops", "Star Streams", "Moire Veils",
                               "Painted Light"]),
    ("Whole Night - Currents & Swarms", ["Currents", "Archipelagos", "Islands", "Chimeras", "Swarms", "Bronze Swells", "Ink Plumes",
                                         "Twin Swarms"]),
    ("Whole Night - Halls & Orbits", ["Cathedral Years", "Planetaria", "Worn Stone", "Growing Halls", "Slow Clocks", "Event Horizons",
                                      "Memory Palaces", "Orbits"]),
    ("Whole Night - Harmonic Lives", ["Turning Years", "Night Ecology", "Breathing Grains", "Aurora Curtains", "Glacier Calving",
                                      "Breath Registers", "Subterranea", "Halo Horizons"]),
    ("Whole Night - Dreams & Phantoms", ["Night Memories", "Breathing In", "Inner Voices", "Temple Winds", "Glass Forests",
                                         "Dreaming Rooms", "Bloch Tides", "Lucid Dreams"]),
    ("Whole Night - Weather & Growth", ["Rain on Water", "Seashores", "Mycelium Nights", "Forest Rain", "Rustling Woods",
                                        "Swarm Rings", "Pine Winds", "Tam-Tam Halls"]),
    ("Whole Night - Rooms & Topology", ["Interference Nights", "Chapel Air", "Halo Rings", "Curtained Rooms",
                                        "Tonnetz Walks", "Standing Waves", "Still Halos", "Stone Halls"]),
    ("Whole Night - Night & Illusions", ["Night Arcs", "Frozen Nights", "Distant Storms", "Endless Ritardando",
                                         "Aeolian Harps", "Singing Lakes", "Fusion Choirs", "Harp Gardens"]),
    ("Whole Night - Chorus & Mirrors", ["Cool Nights", "Cricket Meadows", "Frog Ponds", "Night Concerts", "Lake Nights",
                                        "Mirror Chapels", "Time Mirrors", "Nocturnes"]),
    ("Whole Night - Deep Floors", ["Breathing Floors", "Organ Points", "Low Chapels", "Abyssal Plains", "Sub Abysses",
                                   "Night Pressure", "Cavern Drones", "Undertow"]),
    ("Whole Night - Stars & Gravity", ["Quiet Universe", "Sun Songs", "Red Giants", "Falling Light", "Redshift Halls",
                                       "Cosmic Floors", "Star Choirs", "Distant Mergers"]),
    ("Whole Night - Light & Depth", ["Nebula Glow", "Twinkling Stars", "Ocean Crossings", "Whale Roads", "Derelict Hulls",
                                     "Hydrogen Choirs", "Deep Channels", "Thermal Snaps"]),
    ("Whole Night - Plasma & Voice", ["Monk Drones", "Whistler Nights", "Kargyraa Halls", "Plasma Hiss", "Abyssal Choirs",
                                      "Dawn Choruses", "Vowel Tides", "Giant Throats"]),
    # Phase 38 (02.12.2026)
    ("Whole Night - Worlds & Moons", ["Earthrise", "Lunar Seas", "Kuiper Drift", "Twilight Worlds", "Ice Moons",
                                      "Methane Rain", "Ring Systems", "Martian Winds"]),
    ("Whole Night - Ships & Voyages", ["Cryosleep", "Generation Ships", "Station Nights", "Oort Cloud", "Long Probes",
                                       "Spacewalks", "Ark Gardens", "Solar Sails"]),
    ("Whole Night - Deep Time", ["Last Stars", "Dark Matter", "Lagrange Points", "First Light", "Cosmic Web",
                                 "Planetary Nebulae", "Galactic Core", "Star Nurseries"]),
]

#: Voyages (Phase 38, 02.12.2026; Rene: "auch gerne mehr (Weltraum-orientierte) Journeys"): a story told by groups in
#: their order -- a preset of each, the nearest to the one before (the first its group's medoid), timed as a journey.
VOYAGES = [
    ("Voyage - Through the Solar System", ["Coronal Rain", "Sun Songs", "Venus Clouds", "Earthrise", "Lunar Seas",
                                           "Martian Winds", "Dust Devils", "Asteroid Belts", "Jovian Storms", "Io Torus",
                                           "Ring Systems", "Ice Moons", "Methane Rain", "Ice Giant Winds",
                                           "Kuiper Drift", "Oort Cloud"]),
    ("Voyage - A Sun's Life", ["Star Nurseries", "Dust Disks", "Binary Suns", "Sun Songs", "Ageing Stars", "Red Giants",
                               "Planetary Nebulae", "White Dwarfs", "Last Stars"]),
    ("Voyage - A Giant's Death", ["Star Nurseries", "Spinning Stars", "Red Giants", "Supernova Remnants",
                                  "Pulsar Beacons", "Magnetars", "Starquakes", "Accretion Disks", "Falling Light",
                                  "Event Horizons", "Einstein Rings", "Mergers"]),
    ("Voyage - The Long Mission", ["Station Nights", "Orbital Dawns", "Spacewalks", "Solar Sails", "Singing Tethers",
                                   "Ion Drives", "Long Probes", "Heliopause", "Generation Ships", "Cryosleep",
                                   "Ark Gardens", "Starship Wakes", "First Contact"]),
    ("Voyage - Deep Time", ["First Light", "Hydrogen Choirs", "Cosmic Web", "Dark Matter", "Galactic Core",
                            "Star Nurseries", "Quasar Jets", "Distant Mergers", "Receding Light", "Last Stars",
                            "Quiet Universe"]),
    ("Voyage - Under the Night Sky", ["Twinkling Stars", "Meteor Showers", "Comet Tails", "Aurora Curtains",
                                      "Radio Auroras", "Whistler Nights", "Dawn Choruses", "Radio Dishes",
                                      "Pulsar Beacons", "Lost Signals"]),
]


def param_table():
    """key -> (kind, min, max, default, skew) from Core/src/Params.cpp."""
    text = (ROOT / "Core" / "src" / "Params.cpp").read_text(encoding="utf-8")
    text = text.replace("static_cast<float>( ConcertA )", "%.1ff" % CONCERT_A)   # the one default that is a constant's name
    table = {}
    for m in re.finditer(r'\bF\(\s*ParamIdE?::\w+,\s*"(\w+)",\s*"[^"]*",\s*"[^"]*",\s*([-\d.]+)f?,\s*([-\d.]+)f?,\s*([-\d.]+)f?,\s*([-\d.]+)f?', text):
        table[m.group(1)] = ("float", float(m.group(2)), float(m.group(3)), float(m.group(4)), float(m.group(5)))
    for m in re.finditer(r'\bI\(\s*ParamIdE?::\w+,\s*"(\w+)",\s*"[^"]*",\s*"[^"]*",\s*([-\d.]+)f?,\s*([-\d.]+)f?,\s*([-\d.]+)f?', text):
        table[m.group(1)] = ("int", float(m.group(2)), float(m.group(3)), float(m.group(4)), 1.0)
    for m in re.finditer(r'\bC\(\s*ParamIdE?::\w+,\s*"(\w+)",\s*"[^"]*",\s*"[^"]*",\s*\w+,\s*\w+,\s*(\d+)\s*\)', text):
        table[m.group(1)] = ("choice", 0.0, 0.0, float(m.group(2)), 1.0)
    for m in re.finditer(r'\bB\(\s*ParamIdE?::\w+,\s*"(\w+)",\s*"[^"]*",\s*"[^"]*",\s*(true|false)\s*\)', text):
        table[m.group(1)] = ("bool", 0.0, 1.0, 1.0 if m.group(2) == "true" else 0.0, 1.0)
    return table


def norm(table, key, value):
    """A value in its parameter's normalised (skewed) domain, as Params.cpp's toNorm."""
    kind, lo, hi, _, skew = table[key]
    if hi <= lo:
        return 0.0
    x = min(1.0, max(0.0, (value - lo) / (hi - lo)))
    return x if skew == 1.0 else x ** skew


def features(table, params):
    """A preset's point: every feature normalised; an effect or a motion that is off counts as nothing."""
    def get(k):
        return float(params[k]) if k in params else table[k][3]
    out = {}
    for k in FEATURES:
        out[k] = norm(table, k, get(k))
    if get("motion") == 0:
        out["motion_depth"] = 0.0
    if get("life_mode") == 0:
        out["life_depth"] = 0.0
    # A preset made for the hands is played by the conductor in a journey (the instrument keeps it
    # playing), at its own pace: it counts as it is set, not as the stillest.
    return out


def measured(d):
    """A description's features (work/presets/descriptors.json, as make_find.py reads it): brightness, log motion,
    width, noise."""
    return [d[0], math.log(max(d[1], 0.0) + 0.01), d[2], d[3]]


def zscores(rows):
    """Each column centred on the bank's mean and scaled by its spread."""
    n, k = len(rows), len(rows[0])
    mean = [sum(r[i] for r in rows) / n for i in range(k)]
    sd = [math.sqrt(sum((r[i] - mean[i]) ** 2 for r in rows) / n) or 1.0 for i in range(k)]
    return [[(r[i] - mean[i]) / sd[i] for i in range(k)] for r in rows]


def points_of(names, params_points, desc):
    """Every preset's point: the four measures (standardised) and the parameters (weighted, scaled so that they carry
    PARAM_SHARE of the bank's spread). A preset without a description stands on its parameters alone."""
    keys = list(FEATURES)
    prow = [[math.sqrt(FEATURES[k]) * params_points[n][k] for k in keys] for n in names]
    have = [n for n in names if n in desc]
    mz = dict(zip(have, zscores([measured(desc[n]) for n in have]))) if have else {}
    pm = [sum(r[i] for r in prow) / len(prow) for i in range(len(keys))]
    pvar = sum(sum((r[i] - pm[i]) ** 2 for r in prow) / len(prow) for i in range(len(keys))) or 1.0
    # the measures' variance is four (z-scores); the parameters are scaled to PARAM_SHARE of the whole
    scale = math.sqrt(4.0 * PARAM_SHARE / (1.0 - PARAM_SHARE) / pvar)
    out = {}
    for n, r in zip(names, prow):
        m = mz.get(n)
        out[n] = (m if m is not None else [0.0] * 4) + [scale * x for x in r]
    return out, mz


def distance(a, b):
    return math.sqrt(sum((x - y) ** 2 for x, y in zip(a, b)))


def tuning_of(table, params):
    """What tunes a preset's keys: (scale, root, Purity, key map, A4). The root is left out where it tunes nothing --
    12-TET, or Purity 0 (equal temperament whatever the scale)."""
    def get(k):
        return float(params[k]) if k in params else table[k][3]
    scale, purity = int(get("scale")), round(get("purity"), 2)
    root = -1 if scale == 0 or purity == 0.0 else int(get("root"))
    return (scale, root, purity, int(get("keymap")), round(get("ref_pitch"), 1))


def tuning_cost(ta, tb):
    """What a glide from one tuning into the other costs: nothing within one, ROOT_COST (and ROOT_FIFTH a fifth, and
    ROOT_TRITONE for a tritone) between two roots of one scale, SCALE_COST between two scales."""
    if ta == tb:
        return 0.0
    if ta[0] == tb[0] and ta[2:] == tb[2:]:
        d = (7 * (tb[1] - ta[1])) % 12
        f = min(d, 12 - d)
        return ROOT_COST + ROOT_FIFTH * f + (ROOT_TRITONE if f == 6 else 0.0)
    return SCALE_COST


def bad_pairs():
    """The pairs measured as broken (journey_bad_pairs.tsv: from, to, why), as unordered pairs."""
    out = set()
    if BAD_PAIRS.exists():
        for line in BAD_PAIRS.read_text(encoding="utf-8").splitlines():
            if line and not line.startswith("#") and not line.startswith("from\t"):
                a, b = line.split("\t")[:2]
                out.add(frozenset((a, b)))
    return out


def step_cost(tunings, bad):
    """cost(a, b): what a step costs beyond the distance -- the tunings it crosses and a measured fault."""
    def cost(a, b):
        return tuning_cost(tunings[a], tunings[b]) + (BAD_COST if frozenset((a, b)) in bad else 0.0)
    return cost


def stillness_by_params(f):
    return sum(w * (f[k] if w > 0 else 1.0 - f[k]) * abs(w) for k, w in STILL.items())


def self_motion(table, params, f):
    """How much a preset moves by itself: its motions, the conductor's pace and the figures."""
    def get(k):
        return float(params[k]) if k in params else table[k][3]
    m = sum(w * f[k] for k, w in MOTION.items())
    pace = "auto_rate" if get("auto_mode") == 1 else "brain_rate"
    m += 1.0 - norm(table, pace, get(pace))
    if "figures" in table:   # the figures went on 29.11.2026; the table no longer has them
        m += 0.25 * get("figures")
    return m


def timings(names, moving, kind):
    """(dwell, glide) for each of `names`, in their order, by how much each moves by itself."""
    n = len(names)
    rank = sorted(range(n), key=lambda i: moving[names[i]])
    third = max(1, n // 3)
    cls = [1] * n
    for i in rank[:third]:
        cls[i] = 0
    for i in rank[n - third:]:
        cls[i] = 2
    # No two long and no two short ones in a row (the last meets the first: a journey can be played round and round).
    for i in range(n):
        j = (i + 1) % n
        if j != i and cls[i] == cls[j] and cls[j] != 1:
            cls[j] = 1
    return [TIMINGS[kind][c] for c in cls]


def spread(points, names, count):
    """Farthest-point sampling from the medoid: count names, the group's different faces."""
    medoid = min(names, key=lambda n: sum(distance(points[n], points[m]) for m in names))
    chosen = [medoid]
    while len(chosen) < min(count, len(names)):
        best = max((n for n in names if n not in chosen), key=lambda n: min(distance(points[n], points[c]) for c in chosen))
        chosen.append(best)
    return chosen


def chain(points, names, cost=None):
    """The names as a chain of nearest neighbours, from the first; then untangled (2-opt): a journey can be played round and round, and
    the greedy chain's last step back to the first was its longest -- a section turned round wherever that makes the
    whole round shorter, the first staying first. `cost(a, b)` (step_cost), when given, is added to every step: the
    tunings a glide crosses and the pairs measured as broken; it is the same either way round, as 2-opt needs."""
    def d(a, b):
        return distance(points[a], points[b]) + (cost(a, b) if cost else 0.0)
    left = list(names[1:])
    out = [names[0]]
    while left:
        nxt = min(left, key=lambda n: d(out[-1], n))
        out.append(nxt)
        left.remove(nxt)
    better = True
    while better and len(out) > 3:
        better = False
        for i in range(1, len(out) - 1):
            for j in range(i + 1, len(out)):
                a, b, c, e = out[i - 1], out[i], out[j], out[(j + 1) % len(out)]
                if d(a, c) + d(b, e) < d(a, b) + d(c, e) - 1e-9:
                    out[i:j + 1] = reversed(out[i:j + 1])
                    better = True
    return out


def journey(title, names, moving, kind):
    lines = ["# Empyrean journey: <preset> | <dwell m:ss or a range> | <glide m:ss or a range>",
             "# Made by Tools/presets/make_journeys.py from how the presets measure and how they are set; copy it and edit it freely.",
             f"journey {title}", "cyclic off"]
    lines += [f"{n} | {dwell} | {glide}" for n, (dwell, glide) in zip(names, timings(names, moving, kind))]
    return "\n".join(lines) + "\n"


def standardised(values):
    """name -> value, as z-scores over the bank."""
    names = list(values)
    return dict(zip(names, (r[0] for r in zscores([[values[n]] for n in names]))))


TUNINGS = {}   # name -> tuning_of(), filled by measures()


def measures():
    """The bank as the journeys see it: (bank, groups, points, mz, moving, still_score, pstill) -- the bank as
    make_presets builds it, group name -> its presets, every preset's point (points_of), its measured z-scores, how
    much it moves by itself (higher moves more), its stillness (lower is stiller) and the parameters' part of that
    stillness (z-scores). make_night.py reads the same."""
    table = param_table()
    bank = make_presets.build()
    byparams, groups, pmoving, pstill = {}, {}, {}, {}
    for name, g, params, _ in bank:
        p = dict(kv.split("=", 1) for kv in params.split())
        TUNINGS[name] = tuning_of(table, p)
        byparams[name] = features(table, p)
        pmoving[name] = self_motion(table, p, byparams[name])
        pstill[name] = stillness_by_params(byparams[name])
        groups.setdefault(make_presets.GROUPS[g], []).append(name)
    desc = descriptors.load()
    names = [name for name, *_ in bank]
    missing = [n for n in names if n not in desc]
    if missing:
        print(f"the descriptions lack {len(missing)} presets (first: {missing[0]}): they stand on their parameters")
    points, mz = points_of(names, byparams, desc)
    # What moves by itself: the measured motion (the spectrum's change over a quarter of a second to three seconds)
    # and the parameters' (the conductor's pace and the figures, which a chord of fourteen seconds cannot show), half
    # and half. And the stillness: the measured motion, brightness and noise against the parameters' stillness.
    pm, ps = standardised(pmoving), standardised(pstill)
    moving = {n: (0.5 * mz[n][1] + 0.5 * pm[n]) if n in mz else pm[n] for n in names}
    still_score = {n: (0.4 * mz[n][1] + 0.2 * mz[n][0] + 0.1 * mz[n][3] + 0.3 * ps[n]) if n in mz else ps[n]
                   for n in names}
    return bank, groups, points, mz, moving, still_score, ps


def main():
    out = OUT
    if "--out" in sys.argv:
        out = pathlib.Path(sys.argv[sys.argv.index("--out") + 1])
    bank, groups, points, mz, moving, still_score, _ = measures()
    bad = bad_pairs()
    cost = step_cost(TUNINGS, bad)
    print(f"{len(bad)} pairs measured as broken ({BAD_PAIRS.name})")

    def stillness(n):
        return still_score[n]

    # Bohlen-Pierce (scale 9: thirteen steps to the tritave, no octave, no fifth) only where a journey says it is
    # microtonal (30.11.2026): Labyrinths' third step was Tangled Corridors, and Rene, a random journey on: "kaum
    # Praesenz und klingt auch nicht harmonisch". Twelve journeys outside the Microtonal group had such a step.
    def harmonic(n):
        return TUNINGS[n][0] != 9

    journeys = []
    for group in make_presets.GROUPS:
        names = groups[group] if group == "Microtonal" else [n for n in groups[group] if harmonic(n)]
        journeys.append((f"{group} - Journey", journey(f"{group} - Journey", chain(points, spread(points, names, 12), cost), moving, "journey")))
        still = sorted(names, key=lambda n: stillness(n))[:12]
        journeys.append((f"{group} - Night", journey(f"{group} - Night", chain(points, still, cost), moving, "night")))
    for title, family in WHOLE_NIGHTS:
        per = math.ceil(24 / len(family))   # the stillest few of every group in the family
        still = [n for g in family for n in sorted([m for m in groups[g] if harmonic(m) or g == "Microtonal"],
                                                    key=lambda n: stillness(n))[:per]][:24]
        start = min(still, key=lambda n: stillness(n))
        still.remove(start)
        journeys.append((title, journey(title, chain(points, [start] + still, cost), moving, "night")))
    for title, family in VOYAGES:
        picks = []
        for g in family:
            names = [n for n in groups[g] if harmonic(n)] or groups[g]
            if not picks:
                picks.append(spread(points, names, 1)[0])
            else:
                picks.append(min(names, key=lambda n: distance(points[picks[-1]], points[n]) + cost(picks[-1], n)))
        journeys.append((title, journey(title, picks, moving, "journey")))
    # 04.12.2026 (Rene: "ca 128 Weltraum-Journeys pro Synth"): sixty-four themes of space, each a Journey and a Night
    # (Family/tools/space_themes.py: sixteen places, four moods), tagged "# group: Space" for the journey box.
    sys.path.insert(0, "G:/Tools/VRAudio/Family/tools")
    import space_themes as st  # noqa: E402
    clash = st.check_names("empy", {t for t, _ in journeys})
    if clash:
        sys.exit(f"space themes collide with journeys there are: {clash}")

    def tagged(text):
        return text.replace("\njourney ", "\n" + st.GROUP_LINE + "\njourney ", 1)

    for name, mood, pool in st.themes("empy"):
        names = [n for g in pool for n in groups[g] if harmonic(n)]
        cand = st.candidates(names, {n: mz[n][0] if n in mz else 0.0 for n in names}, {n: moving[n] for n in names},
                             {n: mz[n][3] if n in mz else 0.0 for n in names}, mood)
        journeys.append((f"{name} - Journey",
                         st.tag(journey(f"{name} - Journey", chain(points, spread(points, cand, 12), cost), moving, "journey"),
                                        st.region_of("empy", name))))
        still = sorted(cand, key=lambda n: stillness(n))[:12]
        journeys.append((f"{name} - Night",
                         st.tag(journey(f"{name} - Night", chain(points, still, cost), moving, "night"), st.region_of("empy", name))))
    # Every journey under a heading of the journey box (04.12.2026, Rene: "eine noch kleinteiligere Unterteilung"):
    # the themes of space by their region, the voyages under Space too, the whole nights together, every group's two
    # under its family (the whole night that names the group, else a keyword's, Family/tools/space_themes.py).
    families = {g: t.split(" - ", 1)[1] for t, fam in WHOLE_NIGHTS for g in fam}
    retagged = []
    for title, text in journeys:
        if "# group:" not in text:
            if title.startswith("Voyage"):
                cat = "Space: Voyages"
            elif title.startswith("Whole Night"):
                cat = "Whole Nights"
            else:
                cat = st.family_of(title.rsplit(" - ", 1)[0], families)
            text = st.tag(text, cat)
        retagged.append((title, text))
    journeys = retagged
    lines = ["// Generated by Tools/presets/make_journeys.py -- do not edit; edit the script and run it again.",
             "/// The journeys the instrument comes with (Journey.h), each as its file would read.",
             "const char* const Journeys[] = {"]
    for title, text in journeys:
        body = text.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n")
        lines.append(f'    "{body}",')
    lines.append("};")
    out.write_bytes(("\n".join(lines) + "\n").encode("utf-8"))
    print(f"{len(journeys)} journeys -> {out}")


if __name__ == "__main__":
    main()
