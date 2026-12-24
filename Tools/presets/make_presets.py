"""make_presets.py: the factory bank -- 64 groups of 64 presets -- into Core/src/Presets.inc.

Every group is a recipe: the ranges its sound lives in, drawn by a seeded die, so the bank is the
same on every run. A preset names only what it changes (Presets.h). The four macros mean the same
in every preset: 1 the motion, 2 the brightness (the cutoff where a filter is on), 3 the air, 4 the
space; the mod wheel opens the brightness too, pressure lifts the presence.

The first sixteen groups are the sounds; the second sixteen (the living systems, 12.10.2026) each
start from one of them and put one of the systems in front: the living landscape, the sync, the
flock, the ripple, the melt, the spectral echo, the modal hall, the memory, the attractors, the
reservoir, what the instrument hears, the field, the dispersion, beating lattices. Phase 10 was
added to the first sixteen too, drawn after everything else, so what they had stays as it was.

The third sixteen are sleep concerts (12.10.2026): each again from one of the first sixteen's
sounds, made slow, dark and without anything sudden (sleepy()), and moved by modulations made
for the night -- a breath of five to seven a minute, tides of minutes, a smooth wander, chaos
over half an hour, Kuramoto in step, slow Lenia, the night deepening while the harmony stands
(Root Age), calming answers to what is heard, a reservoir with a long memory.

The fourth sixteen are visions (13.10.2026): the animated pictures of the living landscape
(KaleidoscopeEnhanced's transforms), the spectral comb, Stretch and Shift, each group with one in
front. Phase 13 was added to the first forty-eight too, drawn after everything else.

Then the swarms and currents (Phase 16), the halls and orbits (Phase 17), and the harmonics' lives
(Phase 26, 15.10.2026): registers that overblow, seasons of overtone families, avalanches on a rice
pile, subharmonics pumped from below, grains, the horizon and breathers -- sixteen groups, and the new
means in the groups before where they fit, drawn after everything else (the conductor's floor too).

Levelling: Tools/presets (additiv_presets) renders every preset and writes its loudness; run this script again and
every preset's master_gain brings it to the bank's common level. Since 0.26.0 (16.10.2026) the level is the one heard
as the panel plays a preset -- its conductor on, the chord filled at once, 45 seconds for the halls, the floor and the
conductor's density to build up (additiv_presets --played --seconds 45 --jobs 16, 6 hours for the bank) --, not the
fixed chord with the conductor off: played minus chord spread -2.6 .. +6.4 dB (5 .. 95 %), up to +25 dB, so presets
sounded up to that much louder or softer than their neighbours. TARGET_DB keeps the bank's median gain where it was.

    additiv_presets --played --seconds 45 --jobs 16 --out work/presets/levels_played.json
    # then the loud ones (above -12 LUFS at 0 dB) again at the gain this script gave them, the soft clip out of the way
    additiv_presets --played --own-gain --seconds 45 --jobs 16 --names LOUD.txt --out work/presets/levels_played.json
    python Tools/presets/make_presets.py            # the bank, levelled if the levels are there
"""
import rich_pace   # 29.11.2026: the conductor at Rich's pace
import json
import pathlib
import random
import sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "family"))
from family_constants import PLAYED_LUFS  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parents[2]
OUT = ROOT / "Core" / "src" / "Presets.inc"
LEVELS = ROOT / "work" / "presets" / "levels_played.json"
# The bank's common loudness as played (LUFS, ITU-R BS.1770, the loudest three seconds): -18.0 for the measuring chord
# until 0.26.0; -16.8 as played keeps the median gain (the played level's median is 1.2 dB above the chord's).
TARGET_DB = PLAYED_LUFS

# Choice indices, in the order of the tables in Core/src/Params.cpp.
SCALE = {"12-TET": 0, "JI Major": 1, "JI Minor": 2, "JI 7-limit": 3, "Pythagorean": 4, "JI Pentatonic": 5, "Harmonic": 6,
         "Subharmonic": 7, "Slendro": 8, "Bohlen-Pierce": 9, "Otonality": 10, "Timbre": 12}
MOTION = {"None": 0, "Random": 1, "Wave": 2, "Pendulum": 3, "Breathe": 4, "Glissando": 5, "Aurora": 6}
LAND = {"Aurora": 0, "Shepard": 1, "Tides": 2, "Rain": 3, "Choir": 4}
FILTER = {"Off": 0, "LP 6": 1, "LP 12": 2, "LP 24": 3, "HP 12": 4, "BP 12": 5, "Notch": 6, "Peak": 7, "Formant": 8}
LFO = {"Sine": 0, "Triangle": 1, "Ramp Up": 2, "Ramp Down": 3, "Square": 4, "Random": 5, "Steps": 6}
ENV = {"Swell": 0, "Pulse": 1, "Bloom": 2, "Flicker": 3, "Wobble": 4, "Rise In": 5, "Fall In": 6, "Saw Up": 7}

GROUPS = ["Sleep Concert", "Choirs", "Glass", "Bells", "Strings", "Organs", "Air & Noise", "Deep Space",
          "Glissandi", "Pendulums", "Waves", "Shepard & Tides", "Shimmer", "Dark Drones", "Microtonal", "Keys",
          "Living Fields", "Turing Gardens", "Synchrony", "Flocks", "Ripples", "Melting Spectra", "Spectral Cascades",
          "Resonant Halls", "Ghosts & Memory", "Strange Attractors", "Reservoir Minds", "Self-Listening", "Gravity Wells",
          "Smear & Dispersion", "Lattices & Beats", "Night Gardens",
          "Lullabies", "Slow Breath", "Deep Sleep", "Dream Drift", "Moonlight", "Night Rain", "Ocean Sleep", "Cradle",
          "Starfield", "Hypnagogia", "Twilight Choirs", "Warm Drones", "Snowfall", "Forest Night", "Slow Tides", "Afterglow",
          "Kaleidoscopes", "Tunnels", "Spirals", "Ink & Flow", "Feedback Loops", "Raindrops", "Star Streams", "Moire Veils",
          "Stretched Worlds", "Shifted Metals", "Comb Phasers", "Barber Poles", "Painted Light", "Prisms", "Alien Harmony", "Dream Machines",
          "Swarms", "Splinters", "Chimeras", "Twin Swarms", "Currents", "Vortex Streets", "Ink Plumes", "Islands",
          "Labyrinths", "Archipelagos", "Gong Blooms", "Bronze Swells", "Shimmer Cascades", "Pressure Pads", "Expressive Voices", "Living Storms",
          "Growing Halls", "Eroded Halls", "Cathedral Years", "Worn Stone", "Slow Clocks", "Quickened Air", "Gravity Lenses", "Lingering Waves",
          "Orbits", "Cyclotrons", "Planetaria", "Magnetic Choirs", "Event Horizons", "Memory Palaces", "Celestial Mechanics", "Living Architecture",
          "Overblown Flutes", "Breath Registers", "Four Seasons", "Turning Years", "Avalanches", "Glacier Calving", "Subterranea", "Period Doubling",
          "Halo Horizons", "Aurora Curtains", "Rainfall Grains", "Breathing Grains", "Breather Chains", "Harmonic Ecology", "Night Ecology", "Wild Harmonics",
          "Phantom Choirs", "Inner Voices", "Talbot Carpets", "Bloch Tides", "Glass Forests", "Bamboo Groves", "Wind Tubes", "Temple Winds",
          "Storm Gardens", "Dreaming Rooms", "Night Memories", "Premonitions", "Breathing In", "Phantom Gardens", "Lucid Dreams", "Elsewhere",
          "Rain on Water", "Tin Roofs", "Forest Rain", "Stone Gardens", "Rustling Woods", "Pine Winds", "Seashores", "Pebble Beaches",
          "Storm Coasts", "Tam-Tam Halls", "Thunder Sheets", "Swarm Rings", "Firefly Swarms", "Slime Veins", "Mycelium Nights", "Weather Gardens",
          "Chapel Air", "Stone Halls", "Curtained Rooms", "Walking Rooms", "Standing Waves", "Halo Rings", "Counter Halos", "Edge States",
                    "Still Halos", "Halo Chapels", "Quantum Harmony", "Interference Nights", "Tonnetz Walks", "Quantum Halos", "Resonant Spaces", "Topologies",
          "Aeolian Harps", "Harp Gardens", "Distant Storms", "Summer Storms", "Rolling Thunder", "Singing Lakes", "Frozen Nights", "Thin Ice",
                    "Twin Streams", "Fusion Choirs", "Parting Clouds", "Endless Ritardando", "Endless Accelerando", "Night Arcs", "Inside the Cloud", "Night Weather",
          "Cricket Meadows", "Katydid Treetops", "Frog Ponds", "Summer Nights", "Warm Evenings", "Cool Nights", "Answering Choirs", "Tuned Choruses",
                    "Time Mirrors", "Reverse Halls", "Mirror Chapels", "Converging Halos", "Storm Choruses", "Lake Nights", "Night Concerts", "Nocturnes",
          "Organ Points", "Pressure Drones", "Sub Abysses", "Fifth Pillars", "Breathing Floors", "Cathedral Depths", "Abyssal Plains", "Black Monoliths",
          "Iron Pedals", "Tectonic Hum", "Cavern Drones", "Undertow", "Low Chapels", "Night Pressure", "Deep Bells", "Floors & Storms",
          "Sun Songs", "Red Giants", "White Dwarfs", "Spinning Stars", "Ageing Stars", "Star Choirs", "Accretion Disks", "Falling Light",
          "Einstein Rings", "Mergers", "Distant Mergers", "Redshift Halls", "Receding Light", "Cosmic Floors", "Quiet Universe", "Gravity's Choir",
          "Twinkling Stars", "Turbulent Light", "Hydrogen Choirs", "Balmer Bells", "Zeeman Fields", "Dark Lines", "Nebula Glow", "Derelict Hulls",
          "Orbital Tanks", "Broken Trusses", "Perforated Plates", "Thermal Snaps", "Deep Channels", "Ocean Crossings", "Whale Roads", "Lost Signals",
          "Whistler Nights", "Sferic Storms", "Dawn Choruses", "Radio Auroras", "Plasma Hiss", "VLF Receivers", "Monk Drones", "Kargyraa Halls",
          "Giant Throats", "Vowel Tides", "Abyssal Choirs", "Overtone Caves", "Throat & Thunder", "Cosmic Chant", "Ionosphere", "Voices of the Void",
          "Coronal Rain", "Venus Clouds", "Earthrise", "Lunar Seas", "Martian Winds", "Dust Devils", "Jovian Storms", "Io Torus",
          "Ring Systems", "Ice Moons", "Ice Geysers", "Methane Rain", "Ice Giant Winds", "Kuiper Drift", "Twilight Worlds", "Binary Suns",
          "Station Nights", "Orbital Dawns", "Spacewalks", "Solar Sails", "Singing Tethers", "Generation Ships", "Cryosleep", "Long Probes",
          "Heliopause", "Oort Cloud", "First Contact", "Ark Gardens", "Pulsar Beacons", "Radio Dishes", "Ion Drives", "Starship Wakes",
          "First Light", "Star Nurseries", "Dust Disks", "Comet Tails", "Meteor Showers", "Starquakes", "Magnetars", "Supernova Remnants",
          "Planetary Nebulae", "Quasar Jets", "Galactic Core", "Dark Matter", "Cosmic Web", "Lagrange Points", "Asteroid Belts", "Last Stars"]

NAMES = {
    "Sleep Concert": (["Somnolent", "Nocturnal", "Drowsy", "Hushed", "Lunar", "Slow", "Velvet", "Deep"],
                      ["Vigil", "Harbour", "Lantern", "Cradle", "Hours", "Tide", "Dreaming", "Hall"]),
    "Choirs": (["Distant", "Hollow", "Vowel", "Cathedral", "Breathing", "Pale", "Turning", "Silent"],
               ["Chorus", "Voices", "Hymn", "Choir", "Psalm", "Litany", "Chant", "Aria"]),
    "Glass": (["Frosted", "Clear", "Thin", "Cut", "Crystal", "Brittle", "Cold", "Lucid"],
              ["Glass", "Prism", "Facet", "Pane", "Harmonica", "Lens", "Vial", "Spire"]),
    "Bells": (["Bronze", "Temple", "Far", "Struck", "Sunken", "Iron", "Tibetan", "Tolling"],
              ["Bell", "Gong", "Bowl", "Carillon", "Chime", "Tower", "Peal", "Toll"]),
    "Strings": (["Bowed", "Silken", "Warm", "Sustained", "Muted", "Gliding", "Long", "Amber"],
                ["Strings", "Viols", "Cellos", "Ensemble", "Section", "Quartet", "Bows", "Fibres"]),
    "Organs": (["Stopped", "Reed", "Flue", "Open", "Chapel", "Ancient", "Pedal", "Mixture"],
               ["Organ", "Pipes", "Diapason", "Flute", "Bourdon", "Principal", "Celeste", "Nave"]),
    "Air & Noise": (["Wind", "Static", "Dusty", "Rustling", "Salt", "Grain", "Rain", "Ash"],
                    ["Field", "Breath", "Drift", "Veil", "Mist", "Spray", "Hiss", "Weather"]),
    "Deep Space": (["Orbital", "Dark", "Cosmic", "Silent", "Remote", "Event", "Stellar", "Void"],
                   ["Nebula", "Horizon", "Station", "Signal", "Expanse", "Corona", "Abyss", "Drift"]),
    "Glissandi": (["Falling", "Rising", "Gathering", "Converging", "Bending", "Sliding", "Arriving", "Swarming"],
                  ["Glissando", "Choir", "Swarm", "Chord", "Lights", "Voices", "Birds", "Cloud"]),
    "Pendulums": (["Swinging", "Slow", "Patient", "Pacing", "Turning", "Measured", "Clock", "Steady"],
                  ["Pendulum", "Clocks", "Weights", "Escapement", "Metronome", "Orbits", "Gears", "Cycles"]),
    "Waves": (["Rolling", "Climbing", "Long", "Swelling", "Broken", "Calm", "Rising", "Endless"],
              ["Waves", "Swell", "Surf", "Breakers", "Current", "Ocean", "Wake", "Shore"]),
    "Shepard & Tides": (["Endless", "Climbing", "Eternal", "Spiral", "Circling", "Tidal", "Ascending", "Infinite"],
                        ["Staircase", "Tide", "Spiral", "Ascent", "Ladder", "Moon", "Ebb", "Flood"]),
    "Shimmer": (["Glinting", "Bright", "Sparkling", "Silver", "Trembling", "Dappled", "Glowing", "Flickering"],
                ["Shimmer", "Light", "Haze", "Dust", "Halo", "Aurora", "Veil", "Sheen"]),
    "Dark Drones": (["Low", "Heavy", "Buried", "Sombre", "Black", "Subterranean", "Slow", "Brooding"],
                    ["Drone", "Engine", "Cavern", "Basalt", "Undertow", "Furnace", "Monolith", "Crypt"]),
    "Microtonal": (["Stretched", "Foreign", "Tilted", "Crooked", "Seventh", "Eleventh", "Tritave", "Bent"],
                   ["Scale", "Gamelan", "Tuning", "Lattice", "Comma", "Mode", "Series", "Ratio"]),
    "Keys": (["Soft", "Felt", "Played", "Close", "Gentle", "Touched", "Night", "Quiet"],
             ["Keys", "Pad", "Piano", "Hands", "Chords", "Notes", "Touch", "Fingers"]),
    "Living Fields": (["Growing", "Teeming", "Mossy", "Budding", "Creeping", "Verdant", "Spreading", "Seeded"],
                      ["Meadow", "Colony", "Lichen", "Bloom", "Culture", "Garden", "Reef", "Fern"]),
    "Turing Gardens": (["Spotted", "Striped", "Dappling", "Patterned", "Mottled", "Branching", "Labyrinth", "Coral"],
                       ["Morphogen", "Pattern", "Leopard", "Zebra", "Maze", "Mitosis", "Shell", "Pigment"]),
    "Synchrony": (["Entrained", "Locked", "Pulsing", "Coupled", "Aligned", "Gathered", "Kindred", "Phased"],
                  ["Fireflies", "Crickets", "Hearts", "Lanterns", "Rowers", "Metronomes", "Pulses", "Tremolo"]),
    "Flocks": (["Murmuring", "Wheeling", "Banking", "Scattering", "Soaring", "Flocking", "Darting", "Homing"],
               ["Starlings", "Swifts", "Shoal", "Murmuration", "Geese", "Swallows", "Sparrows", "Herons"]),
    "Ripples": (["Rippling", "Pebbled", "Concentric", "Plucked", "Skimmed", "Dropped", "Quivering", "Lapping"],
                ["Pond", "Rings", "Stones", "Puddle", "Basin", "Lake", "Fountain", "Water"]),
    "Melting Spectra": (["Melting", "Thawing", "Molten", "Dissolving", "Softened", "Liquid", "Fading", "Weeping"],
                        ["Icefield", "Wax", "Snow", "Glacier", "Candle", "Frost", "Sugar", "Icicles"]),
    "Spectral Cascades": (["Cascading", "Splintered", "Echoing", "Refracted", "Tumbling", "Mirrored", "Fractured", "Repeating"],
                          ["Prisms", "Stairs", "Falls", "Fountains", "Spectra", "Rainbows", "Steps", "Mirrors"]),
    "Resonant Halls": (["Resonant", "Vaulted", "Ringing", "Painted", "Columned", "Marble", "Hollowed", "Echoed"],
                       ["Rotunda", "Cistern", "Basilica", "Atrium", "Cloister", "Vault", "Chamber", "Apse"]),
    "Ghosts & Memory": (["Remembered", "Haunted", "Faded", "Lingering", "Spectral", "Recalled", "Former", "Vanished"],
                        ["Rooms", "Letters", "Portraits", "Summers", "Gardens", "Waltz", "Footsteps", "Afternoons"]),
    "Strange Attractors": (["Strange", "Chaotic", "Folded", "Butterfly", "Wandering", "Unstable", "Turbulent", "Looping"],
                           ["Attractor", "Orbit", "Lorenz", "Roessler", "Saddle", "Torus", "Manifold", "Trajectory"]),
    "Reservoir Minds": (["Thinking", "Dreaming", "Listening", "Echo-State", "Neural", "Recurrent", "Pondering", "Musing"],
                        ["Network", "Mind", "Synapse", "Neurons", "Memory", "Thought", "Reverie", "Cortex"]),
    "Self-Listening": (["Attentive", "Responsive", "Self-Aware", "Heeding", "Answering", "Hearing", "Reacting", "Alert"],
                       ["Ear", "Mirror", "Feedback", "Reply", "Echo", "Response", "Witness", "Listener"]),
    "Gravity Wells": (["Gravitating", "Pulled", "Drawn", "Orbiting", "Falling", "Magnetic", "Tethered", "Sinking"],
                      ["Well", "Mass", "Lodestone", "Anchor", "Centre", "Pole", "Core", "Magnet"]),
    "Smear & Dispersion": (["Smeared", "Dispersed", "Blurred", "Smudged", "Streaked", "Diffuse", "Bleeding", "Washed"],
                           ["Ink", "Watercolour", "Chalk", "Pastel", "Charcoal", "Graphite", "Gouache", "Sepia"]),
    "Lattices & Beats": (["Interlocking", "Beating", "Woven", "Latticed", "Gridded", "Knotted", "Braided", "Meshed"],
                         ["Lattice", "Weave", "Tapestry", "Trellis", "Loom", "Mesh", "Grid", "Fabric"]),
    "Night Gardens": (["Moonlit", "Nightblooming", "Starlit", "Dewy", "Midnight", "Dusky", "Owl", "Firefly"],
                      ["Orchard", "Grove", "Arbour", "Glade", "Pergola", "Lawn", "Hedge", "Bower"]),
    "Lullabies": (["Hushing", "Lilting", "Rocking", "Humming", "Tender", "Cooing", "Swaying", "Mild"],
                  ["Lullaby", "Berceuse", "Nursery", "Song", "Blanket", "Pillow", "Hush", "Rhyme"]),
    "Slow Breath": (["Inhaling", "Exhaling", "Breathing", "Resting", "Sighing", "Easing", "Settling", "Calming"],
                    ["Breath", "Lungs", "Rhythm", "Pause", "Exhale", "Swell", "Pulse", "Ease"]),
    "Deep Sleep": (["Dreamless", "Heavy", "Sunken", "Dormant", "Unconscious", "Delta", "Still", "Weighted"],
                   ["Slumber", "Sleep", "Depths", "Hibernation", "Repose", "Stillness", "Rest", "Torpor"]),
    "Dream Drift": (["Dozing", "Wandering", "Floating", "Drifting", "Unmoored", "Weightless", "Hazy", "Meandering"],
                    ["Reverie", "Dreamscape", "Current", "Raft", "Feather", "Haze", "Float", "Balloon"]),
    "Moonlight": (["Silvered", "Pale", "Moonbeam", "Lunar", "Crescent", "Waning", "Waxing", "Gibbous"],
                  ["Glow", "Beam", "Path", "Night", "Silver", "Reflection", "Light", "Halo"]),
    "Night Rain": (["Pattering", "Drizzling", "Misting", "Dripping", "Steady", "Quiet", "Distant", "Warm"],
                   ["Rain", "Drizzle", "Roof", "Window", "Gutter", "Puddles", "Showers", "Downpour"]),
    "Ocean Sleep": (["Undulating", "Lulling", "Swaying", "Briny", "Seaward", "Rolling", "Pelagic", "Abyssal"],
                    ["Sea", "Swells", "Bay", "Lagoon", "Kelp", "Shoreline", "Fathoms", "Seabed"]),
    "Cradle": (["Rocked", "Cradled", "Nested", "Wrapped", "Soothing", "Lulled", "Cosy", "Snug"],
               ["Hammock", "Bassinet", "Crib", "Nest", "Swing", "Arms", "Rocker", "Shelter"]),
    "Starfield": (["Starry", "Twinkling", "Sidereal", "Galactic", "Celestial", "Faraway", "Faint", "Polar"],
                  ["Stars", "Constellation", "Sky", "Milky Way", "Vault", "Firmament", "Meridian", "Zenith"]),
    "Hypnagogia": (["Hypnagogic", "Half-Asleep", "Vanishing", "Liminal", "Drowsing", "Twilit", "Unfocused", "Nodding"],
                   ["Threshold", "Visions", "Images", "Edge", "Doorway", "Murmurs", "Shapes", "Glimpses"]),
    "Twilight Choirs": (["Vesper", "Evening", "Compline", "Dimmed", "Faraway", "Murmured", "Hushed", "Softened"],
                        ["Choir", "Voices", "Hymn", "Chant", "Psalm", "Anthem", "Carol", "Canticle"]),
    "Warm Drones": (["Warm", "Glowing", "Mellow", "Woollen", "Amber", "Hearth", "Embered", "Velvety"],
                    ["Drone", "Hum", "Organ", "Bass", "Ground", "Pedal", "Murmur", "Bed"]),
    "Snowfall": (["Snowy", "Falling", "Powdered", "Silent", "Settling", "Hushed", "White", "Crystalline"],
                 ["Snow", "Flakes", "Snowfall", "Flurry", "Hoarfrost", "Crystals", "Blanket", "Field"]),
    "Forest Night": (["Wooded", "Shadowed", "Ferny", "Rustling", "Silent", "Midnight", "Pine", "Hollow"],
                     ["Forest", "Woods", "Canopy", "Thicket", "Clearing", "Pines", "Undergrowth", "Copse"]),
    "Slow Tides": (["Ebbing", "Flowing", "Receding", "Neap", "Spring", "Lunar", "Turning", "Retreating"],
                   ["Ebb", "Flow", "Estuary", "Mudflats", "Shallows", "Sandbar", "Inlet", "Waterline"]),
    "Afterglow": (["Lingering", "Golden", "Fading", "Embered", "Rosy", "Dimming", "Last", "Sunset"],
                  ["Glow", "Afterglow", "Embers", "Light", "Dusk", "Horizon", "Warmth", "Evening"]),
    "Kaleidoscopes": (["Folded", "Mirrored", "Faceted", "Turning", "Jewelled", "Hexagonal", "Radiant", "Symmetric"],
                      ["Kaleidoscope", "Rosette", "Mandala", "Facets", "Mosaic", "Snowflake", "Medallion", "Lantern"]),
    "Tunnels": (["Endless", "Boring", "Hollow", "Rushing", "Receding", "Curving", "Burrowing", "Spinning"],
                ["Tunnel", "Passage", "Corridor", "Tube", "Shaft", "Wormhole", "Burrow", "Conduit"]),
    "Spirals": (["Coiling", "Winding", "Unwinding", "Whorled", "Nautilus", "Golden", "Logarithmic", "Droste"],
                ["Spiral", "Helix", "Vortex", "Whorl", "Coil", "Shell", "Galaxy", "Fern"]),
    "Ink & Flow": (["Swirling", "Flowing", "Streaming", "Curling", "Eddying", "Pooling", "Seeping", "Drifting"],
                   ["Ink", "Marble", "Smoke", "Silk", "Dye", "Eddies", "Plumes", "Currents"]),
    "Feedback Loops": (["Recursive", "Iterated", "Self-Similar", "Fractal", "Nested", "Regressing", "Returning", "Folding"],
                       ["Loop", "Recursion", "Iteration", "Cascade", "Regress", "Abyss", "Repetition", "Echoes"]),
    "Raindrops": (["Splashing", "Beading", "Trickling", "Rainy", "Glistening", "Wet", "Tapping", "Spattering"],
                  ["Raindrops", "Droplets", "Pond", "Ripples", "Splash", "Rings", "Dew", "Beads"]),
    "Star Streams": (["Streaming", "Warping", "Hyperspace", "Rushing", "Shooting", "Comet", "Stellar", "Interstellar"],
                     ["Stars", "Comets", "Meteors", "Lightspeed", "Stardust", "Photons", "Starlight", "Trails"]),
    "Moire Veils": (["Interfering", "Shimmering", "Overlaid", "Rippled", "Gauzy", "Sheer", "Layered", "Silken"],
                    ["Veil", "Moire", "Gauze", "Organza", "Tulle", "Screen", "Mesh", "Curtain"]),
    "Stretched Worlds": (["Elongated", "Warped", "Alien", "Elastic", "Distended", "Strange", "Otherworldly", "Tensile"],
                         ["World", "Harmony", "Octave", "Planet", "Realm", "Horizon", "Spectrum", "Continent"]),
    "Shifted Metals": (["Shifted", "Metallic", "Ringing", "Clanging", "Brazen", "Tinny", "Steel", "Chrome"],
                       ["Metal", "Gong", "Plate", "Chime", "Anvil", "Wire", "Cymbal", "Girder"]),
    "Comb Phasers": (["Phasing", "Combed", "Notched", "Sweeping", "Swirled", "Whooshing", "Flanged", "Filtered"],
                     ["Phaser", "Comb", "Jet", "Notch", "Sweep", "Wash", "Swirl", "Flanger"]),
    "Barber Poles": (["Ever-Rising", "Ever-Falling", "Unending", "Circling", "Barber", "Escalating", "Perpetual", "Revolving"],
                     ["Pole", "Stair", "Climb", "Descent", "Helix", "Illusion", "Paradox", "Ascension"]),
    "Painted Light": (["Painted", "Brushed", "Gilded", "Washed", "Tinted", "Glazed", "Luminous", "Pastel"],
                      ["Light", "Canvas", "Fresco", "Window", "Glass", "Icon", "Panel", "Lantern"]),
    "Prisms": (["Prismatic", "Refracting", "Splitting", "Chromatic", "Beaming", "Rainbowed", "Angled", "Bent"],
               ["Prisms", "Spectrum", "Rays", "Beams", "Colours", "Bands", "Shards", "Lights"]),
    "Alien Harmony": (["Xenial", "Extraterrestrial", "Foreign", "Unearthly", "Martian", "Exotic", "Uncanny", "Outlandish"],
                      ["Harmony", "Chord", "Choir", "Hymn", "Anthem", "Consonance", "Concord", "Song"]),
    "Dream Machines": (["Dreaming", "Clockwork", "Humming", "Whirring", "Lucid", "Mechanical", "Electric", "Somnambulant"],
                       ["Machine", "Engine", "Automaton", "Device", "Contraption", "Apparatus", "Loom", "Orrery"]),
    # Phase 16
    "Swarms": (["Gyrating", "Rotating", "Wheeling", "Spiralling", "Pirouetting", "Careering", "Looping", "Coursing"],
               ["Swarm", "Gyre", "Carousel", "Maelstrom", "Roundel", "Whirligig", "Merry-Go-Round", "Starling Ring"]),
    "Splinters": (["Splintered", "Shattered", "Sundered", "Cleft", "Parted", "Riven", "Severed", "Fissured"],
                  ["Phases", "Shoals", "Circles", "Arcs", "Fragments", "Facets", "Splinters", "Shards of Light"]),
    "Chimeras": (["Half-Lit", "Twofold", "Janus", "Uneven", "Partial", "Ambivalent", "Two-Faced", "Patchwork"],
                 ["Chimera", "Hybrid", "Kernel", "Mirage", "Sphinx", "Griffin", "Centaur", "Mosaic"]),
    "Twin Swarms": (["Twin", "Paired", "Antiphonal", "Alternating", "Answering", "Doubled", "Opposed", "Reciprocal"],
                    ["Beacons", "Signals", "Pendants", "Lamps", "Calls", "Lanterns", "Torches", "Semaphores"]),
    "Currents": (["Viscous", "Honeyed", "Syrupy", "Languid", "Slow-Moving", "Treacly", "Unhurried", "Oozing"],
                 ["Current", "Stream", "Seep", "Eddy", "Ooze", "Rivulet", "Runnel", "Trickle"]),
    "Vortex Streets": (["Churning", "Roiling", "Seething", "Boiling", "Racing", "Restless", "Tumbling", "Swirling"],
                       ["Vortices", "Street", "Torrent", "Rapids", "Whirlpool", "Race", "Wash", "Overfall"]),
    "Ink Plumes": (["Inked", "Plumed", "Indigo", "Smoky", "Billowing", "Trailing", "Inky", "Wafting"],
                   ["Plume", "Cloudlet", "Wisp", "Tendril", "Inkdrop", "Sepia Cloud", "Smoke Ring", "Pall"]),
    "Islands": (["Gathering", "Merging", "Coalescing", "Settling", "Joining", "Pooling", "Floating", "Ripening"],
                ["Islands", "Isles", "Atolls", "Reefs", "Continents", "Skerries", "Holms", "Sandbanks"]),
    "Labyrinths": (["Winding", "Mazy", "Serpentine", "Tangled", "Meandering", "Coiled", "Intricate", "Veined"],
                   ["Labyrinth", "Maze", "Channels", "Pathways", "Corridors", "Fretwork", "Tracery", "Warren"]),
    "Archipelagos": (["Becalmed", "Misted", "Tranquil", "Hazy", "Slumbering", "Shrouded", "Dim", "Lulled"],
                     ["Archipelago", "Lagoon", "Haven", "Cove", "Inlet", "Shallows", "Estuary", "Mooring"]),
    "Gong Blooms": (["Blooming", "Flaring", "Swelling", "Kindled", "Thundering", "Shivering", "Resounding", "Bursting"],
                    ["Gong", "Tam-Tam", "Plate", "Disc", "Shield", "Cymbal", "Sheet", "Tympan"]),
    "Bronze Swells": (["Gilded", "Brazen", "Burnished", "Tawny", "Coppery", "Auric", "Rusted", "Patinated"],
                      ["Swell", "Surge", "Crescendo", "Billow", "Upwelling", "Heave", "Groundswell", "Tidewater"]),
    "Shimmer Cascades": (["Sparkling", "Glittering", "Showering", "Sifting", "Twinkling", "Spilling", "Raining", "Dripping"],
                         ["Cascade", "Fountain", "Spray", "Spangles", "Glitter", "Motes", "Droplets", "Sequins"]),
    "Pressure Pads": (["Pressed", "Caressed", "Held", "Leaning", "Pushing", "Weighted", "Tender", "Firm"],
                      ["Pad", "Cushion", "Felt", "Palm", "Fingertips", "Hands", "Contact", "Pressure"]),
    "Expressive Voices": (["Singing", "Sighing", "Calling", "Yearning", "Pleading", "Warbling", "Keening", "Crooning"],
                          ["Voice", "Song", "Lament", "Cantus", "Solo", "Plea", "Lilt", "Cantilena"]),
    "Living Storms": (["Storming", "Tempestuous", "Gusting", "Squalling", "Thunderous", "Charged", "Wind-Torn", "Brooding"],
                      ["Storm", "Tempest", "Gale", "Cyclone", "Front", "Monsoon", "Cloudburst", "Thunderhead"]),
    # Phase 17
    "Growing Halls": (["Growing", "Ripening", "Burgeoning", "Deepening", "Widening", "Maturing", "Awakening", "Unfurling"],
                      ["Hall", "Nave", "Rotunda", "Atrium", "Chancel", "Cloister", "Gallery", "Transept"]),
    "Eroded Halls": (["Eroded", "Weathered", "Worn", "Crumbling", "Sandblown", "Wind-Scoured", "Wasted", "Thinned"],
                     ["Ruin", "Colonnade", "Arcade", "Crypt", "Undercroft", "Portico", "Ambulatory", "Apse"]),
    "Cathedral Years": (["Ancient", "Timeless", "Centuried", "Patient", "Ageless", "Venerable", "Enduring", "Abiding"],
                        ["Cathedral", "Basilica", "Minster", "Abbey", "Sanctuary", "Chapel", "Vault", "Dome"]),
    "Worn Stone": (["Smoothed", "Polished", "Rounded", "Softened", "Footworn", "Rainworn", "Mossed", "Lichened"],
                   ["Stone", "Step", "Threshold", "Flagstone", "Pillar", "Lintel", "Plinth", "Cornerstone"]),
    "Slow Clocks": (["Dilated", "Stretched", "Lagging", "Drowsing", "Lengthened", "Unhastened", "Elongated", "Tarrying"],
                    ["Clock", "Hour", "Escapement", "Hourglass", "Dial", "Chronometer", "Metronome", "Sundial"]),
    "Quickened Air": (["Quickened", "Hastened", "Brisk", "Fleet", "Nimble", "Darting", "Flickering", "Skittering"],
                      ["Air", "Breeze", "Zephyr", "Draught", "Flurry", "Updraft", "Whirl", "Sough"]),
    "Gravity Lenses": (["Lensed", "Curved", "Warped", "Bent", "Refracted", "Focused", "Magnified", "Arced"],
                       ["Lens", "Halo", "Ring of Light", "Arc", "Mirage", "Caustic", "Corona", "Glory"]),
    "Lingering Waves": (["Lingering", "Pooling", "Gathered", "Lulled", "Stilled", "Trapped", "Dawdling", "Loitering"],
                        ["Wave", "Ripple", "Swell", "Undulation", "Wavelet", "Billow", "Roller", "Surge"]),
    "Orbits": (["Orbiting", "Circling", "Revolving", "Encircling", "Rounding", "Precessing", "Satellite", "Ringed"],
               ["Orbit", "Ellipse", "Perihelion", "Apogee", "Epicycle", "Ring", "Circuit", "Path"]),
    "Cyclotrons": (["Magnetic", "Ionised", "Spinning", "Whirring", "Gyral", "Accelerated", "Polar", "Electrified"],
                   ["Cyclotron", "Gyrator", "Spindle", "Coil", "Ion", "Particle", "Helix", "Dynamo"]),
    "Planetaria": (["Celestial", "Sidereal", "Planetary", "Heavenly", "Astral", "Starlit", "Zodiacal", "Nightbound"],
                   ["Planetarium", "Orrery", "Sphere", "Moon", "Planet", "Comet", "Equinox", "Solstice"]),
    "Magnetic Choirs": (["Polarised", "Attracted", "Drawn", "Magnetised", "Aligned", "Tugged", "Swaying", "Lodestone"],
                        ["Choir", "Chorale", "Chant", "Antiphon", "Psalm", "Motet", "Canticle", "Vesper"]),
    "Event Horizons": (["Infinite", "Frozen", "Suspended", "Boundless", "Eternal", "Fathomless", "Dark-Bound", "Unending"],
                       ["Horizon", "Singularity", "Threshold", "Edge", "Event", "Abyss", "Rim", "Brink"]),
    "Memory Palaces": (["Remembered", "Recalled", "Haunted", "Treasured", "Storied", "Kept", "Unforgotten", "Familiar"],
                       ["Palace", "Chamber", "Room", "Corridor", "Library", "Archive", "Gallery", "Mansion"]),
    "Celestial Mechanics": (["Clockwork", "Precise", "Elliptic", "Periodic", "Orbital", "Harmonic", "Gravitating", "Tidal"],
                            ["Mechanics", "Ephemeris", "Almanac", "Transit", "Conjunction", "Syzygy", "Eclipse", "Occultation"]),
    "Living Architecture": (["Living", "Breathing", "Growing", "Shifting", "Sentient", "Evolving", "Organic", "Unfolding"],
                            ["Architecture", "Edifice", "Structure", "Tower", "Spire", "Citadel", "Pavilion", "Bastion"]),
    "Overblown Flutes": (["Overblown", "Breathy", "Fluttering", "Reedy", "Windblown", "Piping", "Whistling", "Airy"],
                         ["Flute", "Shakuhachi", "Ney", "Fife", "Pipe", "Recorder", "Ocarina", "Panpipe"]),
    "Breath Registers": (["Rising", "Swelling", "Lungful", "Exhaled", "Inhaled", "Billowing", "Sighing", "Bellowed"],
                         ["Register", "Bellows", "Windchest", "Tremulant", "Ventil", "Wind Line", "Pallet", "Tracker"]),
    "Four Seasons": (["Vernal", "Estival", "Autumnal", "Hibernal", "Equinoctial", "Seasonal", "Ripening", "Budding"],
                     ["Season", "Harvest", "Thaw", "Blossom", "Frost", "Fallow", "Pasture", "Orchard"]),
    "Turning Years": (["Perennial", "Annual", "Cyclic", "Recurring", "Returning", "Yearlong", "Unceasing", "Evergreen"],
                      ["Year", "Almanack", "Calendar", "Solar Wheel", "Rotation", "Round", "Cycle", "Revolution"]),
    "Avalanches": (["Sliding", "Tumbling", "Cascading", "Slumping", "Thundering", "Rushing", "Shearing", "Toppling"],
                   ["Avalanche", "Scree", "Rockfall", "Snowslide", "Landslip", "Talus", "Moraine", "Couloir"]),
    "Glacier Calving": (["Calving", "Groaning", "Creaking", "Splitting", "Cracking", "Drifting", "Booming", "Fracturing"],
                        ["Glacier", "Icefall", "Serac", "Crevasse", "Berg", "Floe", "Icefield", "Ice Shelf"]),
    "Subterranea": (["Subterranean", "Underground", "Cavernous", "Buried", "Nether", "Bedrock", "Hidden", "Chthonic"],
                    ["Floor", "Hypogeum", "Grotto", "Catacomb", "Mineshaft", "Aquifer", "Root Cellar", "Keep"]),
    "Period Doubling": (["Halved", "Doubled", "Bifurcating", "Forking", "Branching", "Cascaded", "Split", "Parametric"],
                        ["Period", "Octave Below", "Fork", "Bifurcation", "Ladder", "Feigenbaum", "Subharmonic", "Faraday"]),
    "Halo Horizons": (["Haloed", "Converging", "Gathering", "Crowded", "Approaching", "Asymptotic", "Brimming", "Compressed"],
                      ["Skyline", "Vanishing Point", "Limit", "Asymptote", "Boundary", "Aureole", "Nimbus", "Firmament"]),
    "Aurora Curtains": (["Wavering", "Draped", "Hanging", "Rippling", "Northern", "Folding", "Glimmering", "Unfurled"],
                        ["Curtain", "Veil", "Drapery", "Arc of Light", "Corona Band", "Streamer", "Ribbon", "Banner"]),
    "Rainfall Grains": (["Pattering", "Drizzling", "Spattering", "Dripping", "Sprinkled", "Misting", "Pelting", "Dappled"],
                        ["Rainfall", "Mizzle", "Sleet", "Hail", "Sprinkle", "Droplet", "Shower", "Spatter"]),
    "Breathing Grains": (["Granular", "Grained", "Sifted", "Powdered", "Milled", "Sanded", "Seeded", "Dusted"],
                         ["Grain", "Pollen", "Seed", "Sand", "Silt", "Flour", "Dust Cloud", "Spore"]),
    "Breather Chains": (["Pulsing", "Throbbing", "Beating", "Heaving", "Lilting", "Swaying", "Rocking", "Nodding"],
                        ["Breather", "Soliton", "Kink", "Pendulum Chain", "Hump", "Pulse", "Lantern Chain", "Bead"]),
    "Harmonic Ecology": (["Grazing", "Foraging", "Competing", "Thriving", "Teeming", "Symbiotic", "Feral", "Ecological"],
                         ["Ecology", "Meadowland", "Biome", "Habitat", "Food Web", "Niche", "Ecosystem", "Commons"]),
    "Night Ecology": (["Nocturne", "Moonlit", "Dusky", "Owlish", "Dew-Laden", "Shadowed", "Whispering", "Sleeping"],
                      ["Marsh", "Heath", "Fen", "Bog", "Moor", "Brake", "Hollow", "Spinney"]),
    "Wild Harmonics": (["Wild", "Untamed", "Unruly", "Restless", "Storm-Torn", "Blustering", "Ragged", "Feverish"],
                       ["Harmonics", "Overtones", "Partials", "Spectra", "Cyclone", "Squall", "Maelstrom", "Whirlwind"]),
    "Phantom Choirs": (["Phantom", "Unheard", "Inward", "Ghostly", "Concealed", "Mindborne", "Soundless", "Implied"],
                       ["Choir", "Cantor", "Anthem", "Madrigal", "Plainsong", "Requiem", "Lauds", "Compline"]),
    "Inner Voices": (["Inner", "Whispered", "Imagined", "Murmured", "Unspoken", "Secret", "Quiet", "Private"],
                     ["Voice", "Melody", "Refrain", "Strain", "Tune", "Lilt", "Cadence", "Descant"]),
    "Talbot Carpets": (["Jacquard", "Twilled", "Fractal", "Patterned", "Tessellated", "Interlaced", "Embroidered", "Tapestried"],
                       ["Carpet", "Tapestry", "Rug", "Weave", "Loom", "Kilim", "Mosaic", "Brocade"]),
    "Bloch Tides": (["Oscillating", "Rebounding", "Ebbing", "Periodic", "Upwelling", "Waxing", "Waning", "Recoiling"],
                    ["Tide", "Ladder", "Crest", "Swell", "Ascent", "Spring Tide", "Neap", "Current"]),
    "Glass Forests": (["Glassy", "Crystalline", "Tinkling", "Glinting", "Icy", "Chiming", "Ringing", "Silvered"],
                      ["Forest", "Grove", "Canopy", "Woodland", "Thicket", "Glade", "Bower", "Coppice"]),
    "Bamboo Groves": (["Hollow", "Knocking", "Clacking", "Wooden", "Green", "Bending", "Rustling", "Tapping"],
                      ["Bamboo", "Cane", "Reedbed", "Stalk", "Culm", "Shoot", "Clump", "Bamboo Grove"]),
    "Wind Tubes": (["Brass", "Silver", "Steel", "Copper", "Aluminium", "Pewter", "Tin", "Nickel"],
                   ["Tubes", "Pipes", "Chimes", "Rods", "Wind Chime", "Bars", "Spindles", "Columns"]),
    "Temple Winds": (["Shrine", "Pagoda", "Monastery", "Mountain", "Stupa", "Zen", "Prayer", "Cloistered"],
                     ["Winds", "Bells", "Breeze", "Gust", "Air Bells", "Wind Bells", "Hand Bells", "Eaves"]),
    "Storm Gardens": (["Stormy", "Squalling", "Gale-Blown", "Tempestuous", "Wild-Wind", "Thrashing", "Buffeted", "Lashing"],
                      ["Garden", "Orchard", "Terrace", "Arbour", "Hedge", "Walled Garden", "Allotment", "Shrubbery"]),
    "Dreaming Rooms": (["Dreaming", "Wandering", "Reverie", "Sleepwalking", "Daydreaming", "Musing", "Somnambulant", "Drowsing"],
                       ["Room", "Attic", "Stairwell", "Landing", "Parlour", "Nursery", "Study", "Bedchamber"]),
    "Night Memories": (["Forgotten", "Faded", "Bygone", "Half-Remembered", "Vanished", "Former", "Old", "Lost"],
                       ["Night", "Evening", "Summer", "Winter", "Childhood", "Lullaby", "Letter", "Photograph"]),
    "Premonitions": (["Foreseen", "Foretold", "Impending", "Oncoming", "Awaited", "Imminent", "Heralded", "Expected"],
                     ["Premonition", "Omen", "Portent", "Harbinger", "Foretaste", "Prelude", "Augury", "Presage"]),
    "Breathing In": (["Indrawn", "Drawing", "Welling", "Mounting", "Building", "Deepening", "Gathered", "Held"],
                     ["Breath", "Inhalation", "Sigh", "Hush", "Pause", "Stillness", "Anticipation", "Intake"]),
    "Phantom Gardens": (["Spectral", "Ghost", "Wraith", "Shade", "Eerie", "Phantasmal", "Wisp", "Fey"],
                        ["Garden", "Bower", "Arbour", "Pergola", "Trellis", "Lawn", "Fountain", "Maze"]),
    "Lucid Dreams": (["Lucid", "Waking", "Clear-Eyed", "Aware", "Vivid", "Luminous", "Transparent", "Wakeful"],
                     ["Dream", "Vision", "Reverie", "Trance", "Rapture", "Daydream", "Somnium", "Oneiros"]),
    "Elsewhere": (["Elsewhere", "Faraway", "Further", "Beyond", "Liminal", "Unmapped", "Remote", "Uncharted"],
                  ["Shore", "Country", "Realm", "Province", "Valley", "Island", "Coast", "Hinterland"]),
    "Rain on Water": (["Dripping", "Pattering", "Dimpled", "Rippled", "Puddled", "Brimming", "Spattered", "Plinking"],
                      ["Pond", "Pool", "Lake", "Mere", "Tarn", "Basin", "Millpond", "Rain Barrel"]),
    "Tin Roofs": (["Corrugated", "Rattling", "Drumming", "Galvanised", "Rusted", "Leaky", "Pinging", "Ringing Tin"],
                  ["Roof", "Shed", "Gutter", "Awning", "Lean-To", "Porch", "Barn", "Shack"]),
    "Forest Rain": (["Mossy", "Dewy", "Sodden", "Verdant", "Fern", "Drenched", "Misty", "Leafy"],
                    ["Rainforest", "Understory", "Cloudforest", "Fernbrake", "Wildwood", "Greenwood", "Copse", "Holt"]),
    "Stone Gardens": (["Raked", "Granite", "Basalt", "Slate", "Gravelled", "Weathered", "Zen", "Mossed"],
                      ["Garden", "Courtyard", "Cloister", "Terrace", "Rockery", "Path", "Steps", "Stones"]),
    "Rustling Woods": (["Rustling", "Whispering", "Swaying", "Sighing", "Fluttering", "Shivering", "Murmuring", "Stirring"],
                       ["Beeches", "Aspens", "Poplars", "Birches", "Oaks", "Limes", "Maples", "Elms"]),
    "Pine Winds": (["Resinous", "Northern", "Highland", "Evergreen", "Needled", "Alpine", "Boreal", "Taiga"],
                   ["Pines", "Firs", "Spruces", "Larches", "Cedars", "Hemlocks", "Pinewood", "Conifers"]),
    "Seashores": (["Sandy", "Tidal", "Salt", "Shoreline", "Dune", "Coastal", "Sea-Washed", "Breaking"],
                  ["Shore", "Strand", "Beach", "Bay", "Cove", "Machair", "Shallows", "Surf"]),
    "Pebble Beaches": (["Clattering", "Tumbling", "Rounded", "Grinding", "Polished", "Washing", "Hissing", "Rolling"],
                       ["Shingle", "Pebbles", "Cobbles", "Strandline", "Shingle Beach", "Foreshore", "Spit", "Sandbar"]),
    "Storm Coasts": (["Stormy", "Windswept", "Untamed", "Raging", "Thundering", "Gale", "Battered", "Howling"],
                     ["Coast", "Headland", "Cliffs", "Point", "Cape", "Reef", "Skerries", "Lighthouse"]),
    "Tam-Tam Halls": (["Shimmering", "Flowering", "Gonglike", "Resounding", "Burnished", "Hammered", "Opera", "Sounding"],
                      ["Tam-Tam Hall", "Gong Hall", "Bronze Mirror", "Peking Gong", "Wind Gong", "Chau Gong", "Bell Plate", "Bronze Sheet"]),
    "Thunder Sheets": (["Booming", "Sullen", "Heavy", "Looming", "Vast", "Roaring", "Growling", "Mighty"],
                       ["Thunder", "Thundersheet", "Stormcloud", "Rumble", "Peal", "Thunderclap", "Squall Line", "Thunderhead"]),
    "Swarm Rings": (["Circling", "Orbiting", "Vortical", "Revolving", "Eddying", "Spinning", "Gyring", "Haloed"],
                    ["Round Dance", "Ringlet", "Circle", "Whirl", "Wheel", "Merry-Go-Round", "Corona", "Rondeau"]),
    "Firefly Swarms": (["Firefly", "Flickering", "Blinking", "Glowing", "Pulsing", "Twinkling", "Sparking", "Luminous"],
                       ["Swarm", "Lantern Cloud", "Meadow", "Marsh", "Hedgerow", "Paddock", "Dusk", "Summer Night"]),
    "Slime Veins": (["Branching", "Creeping", "Threaded", "Golden", "Questing", "Reticulate", "Foraging", "Spreading"],
                    ["Veins", "Network", "Mould", "Plasmodium", "Tendrils", "Web", "Pathways", "Filaments"]),
    "Mycelium Nights": (["Hidden", "Underground", "Rooted", "Damp", "Earthen", "Midnight", "Mossbound", "Slow-Growing"],
                        ["Mycelium", "Hyphae", "Spores", "Root Web", "Forest Floor", "Loam", "Leaf Litter", "Mushroom Ring"]),
    "Weather Gardens": (["Changing", "Passing", "Fair", "Unsettled", "Clearing", "Brewing", "Fitful", "Fickle"],
                        ["Weather", "Skies", "Weather Front", "Spell", "Turn of Weather", "Climate", "Forecast", "Outlook"]),
    "Chapel Air": (["Vespered", "Whitewashed", "Candlelit", "Romanesque", "Chantry", "Votive", "Sanctified", "Lady"],
                   ["Chapel", "Apse", "Nave", "Crypt", "Oratory", "Chancel", "Sacristy", "Transept"]),
    "Stone Halls": (["Echoing", "Cavernous", "Pillared", "Flagstone", "Travertine", "Limestone", "Arched", "Colonnaded"],
                    ["Hall", "Gallery", "Atrium", "Rotunda", "Basilica", "Hypostyle", "Undercroft", "Great Hall"]),
    "Curtained Rooms": (["Curtained", "Velvet-Hung", "Carpeted", "Tapestry-Hung", "Felted", "Quilted", "Upholstered", "Draped"],
                        ["Parlour", "Study", "Salon", "Drawing Room", "Library", "Bedchamber", "Den", "Boudoir"]),
    "Walking Rooms": (["Wandering", "Pacing", "Strolling", "Roaming", "Ambling", "Sauntering", "Promenading", "Drifting"],
                      ["Corridor", "Passage", "Hallway", "Arcade", "Walkway", "Ambulatory", "Concourse", "Loggia"]),
    "Standing Waves": (["Standing", "Stationary", "Resonant", "Modal", "Nodal", "Antinodal", "Humming", "Droning"],
                       ["Wave", "Mode", "Node", "Antinode", "Room Mode", "Flutter", "Boom", "Waveguide"]),
    "Halo Rings": (["Topological", "Chiral", "One-Way", "Edge-Bound", "Protected", "Circulating", "Girding", "Rimward"],
                   ["Halo", "Ring", "Rim", "Circuit", "Girdle", "Annulus", "Loop", "Perimeter"]),
    "Counter Halos": (["Counterwise", "Widdershins", "Sunwise", "Retrograde", "Reversed", "Mirrored", "Backward", "Contrary"],
                      ["Halo", "Turning", "Circle", "Round", "Gyre", "Orbit", "Spiral", "Rotation"]),
    "Edge States": (["Robust", "Unscattered", "Unbroken", "Resilient", "Steadfast", "Unwavering", "Undeterred", "Persistent"],
                    ["Edge", "Boundary", "Shoreline", "Border", "Margin", "Frontier", "Verge", "Brink"]),
    "Still Halos": (["Trivial", "Insulating", "Gapped", "Localized", "Pinned", "Anchored", "Stationed", "Settled"],
                    ["Halo", "Glow", "Aureole", "Nimbus", "Gloriole", "Glory", "Crown", "Aura"]),
    "Halo Chapels": (["Haloed", "Gilded", "Illumined", "Radiant", "Glorified", "Lambent", "Shining", "Nimbed"],
                     ["Chapel", "Shrine", "Sanctum", "Reliquary", "Baptistery", "Font", "Altar", "Tabernacle"]),
    "Quantum Harmony": (["Quantum", "Superposed", "Entangled", "Coherent", "Uncertain", "Probable", "Collapsing", "Observed"],
                        ["Harmony", "Cadence", "Progression", "Modulation", "Chord", "Key", "Tonic", "Mode Shift"]),
    "Interference Nights": (["Interfering", "Diffracted", "Fringed", "Phased", "Coherent-Night", "Wave-Borne", "Overlapping", "Superposing"],
                            ["Night", "Nocturne", "Midnight", "Small Hours", "Vigil", "Darkness", "Nightfall", "Eventide"]),
    "Tonnetz Walks": (["Tonnetz", "Riemannian", "Lattice", "Triadic", "Neo-Riemannian", "Euler", "Fifth-Wise", "Third-Wise"],
                      ["Walk", "Path", "Journey", "Route", "Ramble", "Trail", "Circuit Walk", "Wayfaring"]),
    "Quantum Halos": (["Uncertain-Rim", "Probabilistic", "Quantized", "Spinor", "Eigen", "Hilbert", "Planck", "Dirac"],
                      ["Halo", "Ring State", "Edge Mode", "Bound State", "Orbital", "Spin Ring", "Chern Ring", "Band"]),
    "Resonant Spaces": (["Resounding", "Reverberant", "Ringing-Stone", "Vibrant", "Sonorous", "Booming", "Plangent", "Echoic"],
                        ["Space", "Chamber", "Vault", "Cistern", "Silo", "Tank", "Dome", "Rotunda Space"]),
        "Topologies": (["Twisted", "Knotted-Space", "Inverted", "Woven-Space", "Plaited", "Linked", "Wound", "Coiled"],
                   ["Topology", "Manifold", "Torus", "Surface", "Space-Time", "Lattice", "Fabric", "Continuum"]),
    "Aeolian Harps": (["Aeolian", "Windblown", "Sighing", "Breath-Strung", "Gale-Tuned", "Zephyr", "Moaning", "Wind-Sung"],
                      ["Harp", "Lyre", "Strings", "Wind Harp", "Psaltery", "Zither", "Sounding Board", "Kithara"]),
    "Harp Gardens": (["Window", "Casement", "Gable", "Balcony", "Attic", "Dormer", "Veranda", "Belvedere"],
                     ["Harp", "Strings", "Lyre", "Garden", "Bower", "Arbour", "Trellis", "Sill"]),
    "Distant Storms": (["Distant", "Far-Off", "Remote", "Horizon", "Faint", "Muffled", "Hushed", "Gathering"],
                       ["Storm", "Thunder", "Rumble", "Weather", "Front", "Cloudbank", "Squall", "Tempest"]),
    "Summer Storms": (["Summer", "Sultry", "Humid", "August", "Midsummer", "Torrid", "Heavy-Air", "Close"],
                      ["Storm", "Downpour", "Cloudburst", "Shower", "Thunderstorm", "Deluge", "Rainstorm", "Evening Storm"]),
    "Rolling Thunder": (["Rolling", "Rumbling", "Grumbling", "Hillside", "Valley", "Mountain", "Reverberating", "Long"],
                        ["Thunder", "Peal", "Roll", "Rumble", "Thunderroll", "Echo", "Drumroll", "Boom"]),
    "Singing Lakes": (["Singing", "Frozen", "Ringing", "Whistling", "Chirping", "Lasering", "Humming", "Crystal"],
                      ["Lake", "Ice", "Pond", "Mere", "Tarn", "Loch", "Floe", "Lagoon"]),
    "Frozen Nights": (["Frosty", "Bitter", "Arctic", "Polar", "Hoarfrost", "Wintry", "Glacial", "Icebound"],
                      ["Night", "Midnight", "Darkness", "Solstice", "Moonset", "Starlight", "Twilight", "Small Hours"]),
    "Thin Ice": (["Thin", "Black", "Clear", "Glass", "New", "Brittle", "Taut", "Shining"],
                 ["Ice", "Sheet", "Skin", "Veneer", "Crust", "Shelf", "Rime", "Glaze"]),
    "Twin Streams": (["Twin", "Double", "Paired", "Doubled", "Divided", "Split", "Forked", "Parted"],
                     ["Streams", "Voices", "Currents", "Rivers", "Choirs", "Threads", "Lines", "Tones"]),
    "Fusion Choirs": (["Fused", "Melded", "Welded", "Joined", "United", "Merged", "Blended", "Bound"],
                      ["Choir", "Voices", "Chorus", "Ensemble", "Chant", "Consort", "Schola", "Cantus"]),
    "Parting Clouds": (["Parting", "Unravelling", "Dissolving", "Fraying", "Separating", "Scattering", "Splitting", "Unweaving"],
                       ["Cloud", "Mist", "Veil", "Haze", "Fog", "Cirrus", "Nimbus", "Vapour"]),
    "Endless Ritardando": (["Endless", "Eternal", "Unending", "Ever-Slowing", "Infinite", "Perpetual", "Ceaseless", "Boundless"],
                           ["Ritardando", "Slowing", "Wane", "Settling", "Unwinding", "Easing", "Dwindling", "Lullaby"]),
    "Endless Accelerando": (["Rising", "Quickening", "Hastening", "Mounting", "Climbing", "Gathering-Pace", "Racing", "Spiralling"],
                            ["Accelerando", "Pulse", "Heartbeat", "Rush", "Run", "Flight", "Stride", "Gallop"]),
    "Night Arcs": (["Dusk", "Nightfall", "Gloaming", "Vesper", "Owl-Light", "Moonrise", "Starrise", "Late"],
                   ["Arc", "Hour", "Watch", "Turn", "Passage", "Curve", "Bow", "Sweep"]),
    "Inside the Cloud": (["Inner", "Immersed", "Enveloping", "Surrounding", "Embracing", "Encircling", "Inward", "Engulfing"],
                         ["Cloud", "Sphere", "Dome", "Space", "Presence", "Aura", "Atmosphere", "Field"]),
        "Night Weather": (["Nocturnal", "Midnight", "Starless", "Moonless", "Sleepless", "Wakeful", "Owl-Hour", "Dark-Hour"],
                      ["Weather", "Storm", "Squall", "Frost", "Rime", "Wind", "Gust", "Tempest"]),
    "Cricket Meadows": (["Chirring", "Fiddling", "Trilling", "Grassy", "Hayfield", "Clover", "Fescue", "Meadowsweet"],
                        ["Meadow", "Field", "Lea", "Pasture", "Paddock", "Hayloft", "Verge", "Glade"]),
    "Katydid Treetops": (["Rasping", "Leafy-Crowned", "Canopied", "Lofty", "Sawing", "Arboreal", "Overhead", "High-Bough"],
                         ["Treetops", "Canopy", "Crowns", "Boughs", "Limbs", "Branches", "Foliage", "Bower"]),
    "Frog Ponds": (["Croaking", "Peeping", "Bellowing", "Reedy", "Marshy", "Boggy", "Lily", "Duckweed"],
                   ["Pond", "Marsh", "Fen", "Slough", "Bog", "Mire", "Backwater", "Oxbow"]),
    "Summer Nights": (["Balmy", "Humming", "Teeming", "Starry", "Fragrant", "Velvet", "Murmurous", "Lush"],
                      ["Summer Night", "Midsummer", "Dog Days", "Solstice Night", "July Night", "Harvest Night",
                       "Firefly Night", "Long Evening"]),
    "Warm Evenings": (["Warm", "Loitering", "Sun-Warmed", "Amber", "Mild", "Tepid", "Honeyed", "Late-Summer"],
                      ["Evening", "Dusk", "Eventide", "Sundown", "Gloaming Hour", "Twilight Hour", "Afterglow Hour",
                       "Lamplight"]),
    "Cool Nights": (["Cool", "Chill", "Dewfall", "Autumnal", "Misted", "Fading", "Slowing", "September"],
                    ["Night", "Dewfall", "Hollow", "Coomb", "Dale", "Vale", "Lowland", "Wold"]),
    "Answering Choirs": (["Answering", "Antiphonal", "Responding", "Echoing", "Calling", "Alternating", "Call-And-Answer",
                          "Synchronous"],
                         ["Choir", "Chorus", "Congregation", "Assembly", "Throng", "Gathering", "Host", "Multitude"]),
    "Tuned Choruses": (["Tuned", "Harmonious", "Consonant", "Pitched", "Attuned", "Keyed", "Accorded", "Chiming"],
                       ["Chorus", "Crickets", "Peepers", "Callers", "Singers", "Pipers", "Fiddlers", "Chirpers"]),
    "Time Mirrors": (["Reversed", "Returning", "Time-Turned", "Backward", "Mirrored", "Recursive", "Retracing", "Rewound"],
                     ["Mirror", "Looking-Glass", "Reflection", "Return", "Recall", "Rewind", "Retrace", "Echo Glass"]),
    "Reverse Halls": (["Inward", "Imploding", "Gathering-In", "Converging", "Drawing-In", "Collapsing", "Infolding",
                       "Ingathering"],
                      ["Hall", "Nave", "Vault", "Cupola", "Dome Hall", "Cathedral", "Great Room", "Concourse Hall"]),
    "Mirror Chapels": (["Glassed", "Silvered", "Quicksilver", "Mercurial", "Specular", "Burnished-Glass", "Polished",
                        "Gleaming-Glass"],
                       ["Chapel", "Oratory", "Shrine", "Hermitage", "Cell", "Sanctuary", "Retreat", "Alcove"]),
    "Converging Halos": (["Converging", "Focusing", "Narrowing", "Spiralling-In", "Tightening", "Closing", "Homing",
                          "Centripetal"],
                         ["Halo", "Ring", "Circle", "Crown", "Wreath", "Corona", "Garland", "Round"]),
    "Storm Choruses": (["Sodden", "Rain-Loud", "Downpour", "Stormlit", "Thunderous", "Teeming-Rain", "Wet", "Squally"],
                       ["Chorus", "Bog", "Ditch", "Puddle", "Swamp", "Lowmarsh", "Rainpool", "Rill"]),
    "Lake Nights": (["Lakeside", "Shoreline-Night", "Moonlit", "Still-Water", "Rippling", "Glassy", "Lapping", "Silver"],
                    ["Lakeshore", "Jetty", "Lagoon Night", "Inlet", "Bay Night", "Mere Shore", "Waterside", "Pier"]),
    "Night Concerts": (["Nocturnal", "Serenading", "Night-Long", "Twilit", "Moon-Hung", "Owl-Watched", "Dark-Bright",
                        "Dreaming-Night"],
                       ["Concert", "Serenade", "Recital", "Soiree", "Vigil Song", "Night Music", "Evensong", "Matins"]),
    "Nocturnes": (["Velvet-Dark", "Midnight-Blue", "Ink", "Indigo", "Sable", "Obsidian", "Raven", "Coal"],
                                    ["Nocturne", "Night Piece", "Notturno", "Small-Hours Air", "Night Song", "Lullaby Night", "Dark Hymn",
                   "Night Canticle"]),
    "Organ Points": (["Pedal-Held", "Unmoving", "Tonic", "Grounded", "Anchored", "Founded", "Steadfast", "Moored"],
                     ["Diapason", "Bourdon", "Pedalboard", "Subbass", "Contra Bourdon", "Open Wood", "Pipe Chamber",
                      "Swell Box"]),
    "Pressure Drones": (["Throbbing", "Pressing", "Low-Pulsing", "Heaving", "Labouring", "Weighted", "Compressed",
                         "Bearing"],
                        ["Bulkhead", "Caisson", "Ballast", "Depth Gauge", "Pressure Hull", "Diving Bell", "Bathysphere",
                         "Sump"]),
    "Sub Abysses": (["Bottomless", "Unsounded", "Sunken", "Abyssal", "Hadal", "Unlit", "Benthic", "Plunging"],
                    ["Trench", "Abyss", "Chasm", "Sinkhole", "Hadal Zone", "Deep", "Gulf", "Pit"]),
    "Fifth Pillars": (["Columned", "Twin-Pillared", "Fifth-Built", "Upright", "Load-Bearing", "Monumental", "Hewn",
                       "Plinthed"],
                      ["Pillar", "Pylon", "Obelisk", "Colonnade", "Buttress", "Plinth", "Architrave", "Pier"]),
    "Breathing Floors": (["Breathing", "Slow-Heaving", "Tidal", "Inhaling", "Exhaling", "Lung-Slow", "Deep-Sighing",
                          "Rising-Falling"],
                         ["Floorboard", "Bedrock", "Undercroft", "Groundswell", "Seabed", "Lowland Floor", "Hearthstone",
                          "Foundation Stone"]),
    "Cathedral Depths": (["Vaulted", "Nave-Deep", "Cloistered", "Crypt-Cold", "Apsidal", "Basilican", "Choir-Deep",
                          "Transept-Wide"],
                         ["Crypt", "Ossuary", "Nave", "Reliquary", "Chancel", "Sepulchre", "Vault Below", "Catacomb"]),
    "Abyssal Plains": (["Silted", "Lightless", "Still-Water", "Sediment", "Cold-Seep", "Manganese", "Ooze-Laid",
                        "Pelagic"],
                       ["Plain", "Basin", "Seafloor", "Mud Flat", "Nodule Field", "Abyssal Flat", "Silt Bed", "Ooze"]),
    "Black Monoliths": (["Obsidian-Black", "Basalt", "Jet", "Monolithic", "Lightless-Black", "Pitch", "Onyx",
                         "Graphite"],
                        ["Monolith", "Menhir", "Slab", "Stele", "Megalith", "Dolmen", "Cairn", "Standing Stone"]),
    "Iron Pedals": (["Iron", "Wrought", "Cast-Iron", "Forged", "Rusted", "Riveted", "Hammered", "Smelted"],
                    ["Anvil Floor", "Girder", "Foundry", "Boiler", "Rail", "Crucible", "Furnace", "Rivet Hall"]),
    "Tectonic Hum": (["Tectonic", "Seismic", "Subducting", "Faulted", "Shifting", "Grinding", "Rifting", "Quaking"],
                     ["Fault", "Rift", "Plate", "Mantle", "Subduction", "Graben", "Crust", "Magma Chamber"]),
    "Cavern Drones": (["Subterrene", "Dripping", "Stalactite", "Grotto-Deep", "Hollow", "Deep-Echoing", "Karst",
                       "Limestone"],
                      ["Cavern", "Grotto", "Cave Hall", "Sump Pool", "Flowstone", "Speleothem", "Chamber", "Sinter Pool"]),
    "Undertow": (["Ebbing", "Dragging", "Receding", "Pulling", "Backwash", "Rip-Current", "Sinking", "Seaward"],
                 ["Undertow", "Undercurrent", "Riptide", "Drawback", "Outflow", "Ebb Current", "Backflow", "Sink"]),
    "Low Chapels": (["Lantern-Lit", "Low-Vaulted", "Hushed-Stone", "Candle-Dim", "Plainsong", "Vesper", "Compline",
                     "Nocturn"],
                    ["Chapel", "Oratory", "Chantry", "Hermitage", "Sanctuary", "Shrine", "Vestry", "Cell"]),
    "Night Pressure": (["Moonless", "Starless", "Overcast", "Blackout", "Small-Hours", "Lights-Out", "Deep-Night",
                        "Witching-Hour"],
                       ["Pressure", "Weight", "Heaviness", "Gravity", "Burden", "Density", "Mass", "Load"]),
    "Deep Bells": (["Drowned", "Slow-Tolled", "Muffled", "Lowered", "Grave", "Bourdon-Struck", "Leaden", "Underwater"],
                   ["Bell", "Tenor Bell", "Great Bell", "Bell Pit", "Bell Chamber", "Carillon", "Knell", "Passing Bell"]),
    "Floors & Storms": (["Storm-Floored", "Thunder-Founded", "Gale-Grounded", "Rain-Weighted", "Squall-Pressed",
                         "Tempest-Deep", "Cloudburst", "Downpour"],
                        ["Groundstorm", "Undercloud", "Storm Floor", "Rain Cellar", "Thunder Vault", "Squall Line",
                         "Storm Cellar", "Low Front"]),
    "Sun Songs": (["Helioseismic", "Photospheric", "Granular", "Coronal", "Solar", "Sunlit", "Golden-Disk", "Chromatic"],
                  ["Sun", "Photosphere", "Corona", "Sunspot", "Solar Wind", "Granule", "Limb", "Prominence"]),
    "Red Giants": (["Swollen", "Ember-Red", "Bloated", "Late-Life", "Dimming", "Crimson", "Convective", "Tired"],
                   ["Giant", "Envelope", "Red Clump", "Helium Core", "Arcturus", "Aldebaran", "Mira", "Betelgeuse"]),
    "White Dwarfs": (["Cooling", "Degenerate", "Compact", "Crystallising", "Faint", "Ash-White", "Pulsating", "Dense"],
                     ["Dwarf", "Ember Star", "Remnant", "Carbon Core", "Sirius B", "Ice Star", "Cinder", "Diamond Core"]),
    "Spinning Stars": (["Whirling", "Rotating", "Spun", "Flattened", "Fast-Turning", "Oblate", "Gyring", "Pirouetting"],
                       ["Rotator", "Spin Star", "Vega", "Altair", "Achernar", "Regulus", "Top Star", "Wheel Star"]),
    "Ageing Stars": (["Ageing", "Elder", "Waning", "Old-Light", "Grey-Haired", "Long-Lived", "Slow-Burning", "Venerable"],
                     ["Star", "Old Sun", "Elder Light", "Ancient Fire", "Last Hydrogen", "Late Burn", "Evening Star",
                      "Old Flame"]),
    "Star Choirs": (["Stellar", "Star-Sung", "Constellated", "Astral", "Starlit", "Celestial-Choir", "Galactic",
                     "Sidereal"],
                    ["Chorale", "Choir", "Anthem", "Canticle", "Antiphon", "Motet", "Psalm", "Vespers"]),
    "Accretion Disks": (["Swirling", "Infalling", "Accreting", "Winding", "Glowing", "Hot-Ringed", "Turbulent-Ring",
                         "Whirlpool"],
                        ["Disk", "Torus", "Inflow", "Vortex Ring", "Accretion Flow", "Halo Ring", "Maelstrom", "Gyre"]),
    "Falling Light": (["Falling", "Sinking", "Redshifted", "Freezing", "Dwindling", "Slowing", "Captured", "Darkening"],
                      ["Light", "Photon", "Glow", "Beacon", "Lantern Light", "Spark", "Signal", "Last Light"]),
    "Einstein Rings": (["Haloed", "Encircled", "Doubled", "Wreathed", "Crowned", "Garlanded", "Annular", "Mirrored"],
                       ["Einstein Ring", "Einstein Cross", "Twin Image", "Halo Image", "Light Ring", "Ghost Image", "Arclet",
                        "Corona Ring"]),
    "Mergers": (["Merging", "Coalescing", "Chirping", "Colliding", "Inspiralling", "Binary", "Paired", "Converging"],
                ["Merger", "Binary Hole", "Chirp", "Ringdown", "Coalescence", "Inspiral", "Collision", "Union"]),
    "Distant Mergers": (["Far-Off", "Ancient", "Billion-Year", "Remote", "Faraway", "Long-Travelled", "Distant-Sky",
                         "Primordial"],
                        ["Ripple", "Wave", "Tremor", "Strain", "Spacetime Wave", "Swell", "Undulation", "Echo Wave"]),
    "Redshift Halls": (["Redshifted", "Receding", "Sinking-Tail", "Downward", "Stretched", "Lengthening", "Reddening",
                        "Expanding"],
                       ["Hall", "Nave", "Dome", "Rotunda", "Chamber Hall", "Vault", "Atrium", "Cupola"]),
    "Receding Light": (["Receding", "Departing", "Withdrawing", "Fleeing", "Outbound", "Diminishing", "Retreating",
                        "Vanishing"],
                       ["Galaxy", "Quasar", "Nebula", "Cluster", "Supercluster", "Filament", "Void", "Horizon Light"]),
    "Cosmic Floors": (["Cosmic", "Universal", "Deep-Sky", "Interstellar", "Intergalactic", "Boundless", "Starbound",
                       "Firmament"],
                      ["Floor", "Ground", "Bedrock Sky", "Foundation", "Basement", "Keel", "Footing", "Plinth Star"]),
    "Quiet Universe": (["Quiet", "Soundless", "Hushed-Sky", "Still", "Sleeping", "Muted", "Soft-Lit", "Dormant"],
                       ["Universe", "Cosmos", "Expanse", "Firmament Night", "Starfall", "Heavens", "Infinity",
                        "Night Sky"]),
    "Gravity's Choir": (["Gravitational", "Tidal-Pulled", "Orbiting", "Massive", "Warped", "Held-Fast", "Heavy-Sky",
                         "Curving"],
                        ["Choir", "Chorus", "Ensemble", "Consort", "Assembly", "Congregation", "Gathering", "Concert"]),
    "Twinkling Stars": (["Twinkling", "Flickering", "Glinting", "Scintillant", "Trembling", "Sparkling-Far",
                         "Wavering", "Shivering"],
                        ["Starlight", "Pinpoint", "Polaris", "Deneb", "Capella", "Rigel", "Spica", "Antares"]),
    "Turbulent Light": (["Turbulent", "Seething", "Rippled", "Distorted", "Churning", "Boiling", "Roiling", "Unsteady"],
                        ["Seeing", "Air Column", "Shimmer Veil", "Heat Haze", "Mirage Air", "Turbulence", "Eddy Light",
                         "Speckle"]),
    "Hydrogen Choirs": (["Lyman", "Balmer", "Paschen", "Brackett", "Pfund", "Rydberg", "Hydrogenic", "Quantised"],
                        ["Choir", "Series", "Ladder", "Transition", "Emission", "Spectrum", "Line Choir", "Level"]),
    "Balmer Bells": (["H-Alpha", "H-Beta", "H-Gamma", "H-Delta", "Emission", "Spectral", "Ionised", "Excited"],
                     ["Bell", "Gong", "Chime", "Bowl", "Tubular Bell", "Glass Bell", "Handbell", "Singing Bowl"]),
    "Zeeman Fields": (["Split", "Magnetised", "Polarised", "Triplet", "Field-Bent", "Sunspot", "Precessing",
                       "Gyromagnetic"],
                      ["Line", "Field", "Flux", "Magnetogram", "Dynamo", "Loop", "Pole", "Domain"]),
    "Dark Lines": (["Fraunhofer", "Absorbed", "Shadowed", "Dark-Banded", "Notched", "Eclipsed", "Veiled", "Obscured"],
                   ["Spectrum", "Rainbow", "Continuum", "Prism Light", "Band", "Shadow Line", "Gap", "Absorber"]),
    "Nebula Glow": (["Nebular", "Glowing", "Ionised-Gas", "Rosette", "Emission-Red", "Orion", "Lagoon", "Eagle"],
                    ["Nebula", "Cloud", "Pillar Gas", "Glow", "Nursery", "Veil Nebula", "Gas Bubble", "Plume"]),
    "Derelict Hulls": (["Derelict", "Abandoned", "Tumbling", "Hollow-Hulled", "Gutted", "Silent-Hulled", "Ghost",
                        "Scuttled"],
                       ["Hull", "Module", "Airlock", "Corridor", "Habitat", "Capsule", "Fuselage", "Hab Ring"]),
    "Orbital Tanks": (["Orbital", "Pressurised", "Spherical", "Cryogenic", "Empty", "Venting", "Riveted-Steel",
                       "Frosted"],
                      ["Tank", "Sphere", "Reservoir Tank", "Fuel Tank", "Dewar", "Vessel", "Canister", "Ballast Sphere"]),
    "Broken Trusses": (["Broken", "Twisted", "Buckled", "Long-Span", "Skeletal", "Lattice", "Strutted", "Sheared"],
                       ["Truss", "Boom", "Spar", "Gantry", "Mast", "Antenna", "Arm", "Frame"]),
    "Perforated Plates": (["Perforated", "Pitted", "Holed", "Riddled", "Punched", "Pierced", "Scarred", "Cratered"],
                          ["Plate", "Panel", "Shield", "Hatch", "Bulkhead Plate", "Solar Panel", "Deck", "Sheet"]),
    "Thermal Snaps": (["Snapping", "Creaking", "Groaning", "Ticking", "Contracting", "Expanding", "Cooling-Metal",
                       "Warming-Metal"],
                      ["Structure", "Spar Joint", "Seam", "Rivet Line", "Joint", "Strut", "Frame Joint", "Weld"]),
    "Deep Channels": (["Sounding", "Channelled", "Deep-Sea", "Abyssal-Water", "Pelagic-Deep", "Thermocline",
                       "Hydrophone", "Submarine"],
                      ["Channel", "Waveguide", "Sound Layer", "Depth", "Axis", "Water Column", "Duct", "Sea Lane"]),
    "Ocean Crossings": (["Transoceanic", "Far-Shore", "Basin-Wide", "Ocean-Long", "Drifting-Sound", "Across-Sea",
                         "Long-Range", "Wide-Water"],
                        ["Crossing", "Passage", "Voyage", "Transit", "Current", "Gyre Sound", "Ocean Echo", "Far Call"]),
    "Whale Roads": (["Leviathan", "Cetacean", "Fluked", "Breaching", "Migrating", "Blue-Deep", "Sounding-Whale",
                     "Deep-Diving"],
                    ["Road", "Song", "Path", "Way", "Route", "Call", "Moan", "Lament"]),
    "Lost Signals": (["Lost", "Fading", "Garbled", "Faint-Signal", "Last-Known", "Unanswered", "Drifting-Signal",
                      "Ghostly"],
                     ["Signal", "Beacon Call", "Transmission", "Carrier", "Ping", "Telemetry", "Distress Call",
                      "Echo Signal"]),
    "Whistler Nights": (["Whistling", "Dispersed", "Descending", "Falling-Tone", "Field-Line", "Ducted", "Sliding",
                         "Plunging"],
                        ["Whistler", "Night Wave", "Swoop", "Glide Tone", "Sferic Echo", "Field Song", "Downsweep",
                         "Radio Night"]),
    "Sferic Storms": (["Sferic", "Crackling", "Atmospheric", "Static", "Discharging", "Spark-Lit", "Clicking", "Tweeking"],
                      ["Storm", "Tweek", "Crackle", "Discharge", "Static Front", "Spark Field", "Lightning Radio",
                       "Bolt Chain"]),
    "Dawn Choruses": (["Rising", "Chirping", "Dawn-Lit", "Ascending", "Twittering", "Upswept", "Morning-Side",
                       "Warbling"],
                      ["Chorus", "Dawn", "Riser", "Upsweep", "Chirp Field", "Lark Wave", "Daybreak", "Wren Song"]),
    "Radio Auroras": (["Auroral", "Borealis", "Australis", "Polar", "Curtained", "Kilometric", "Flickering-Sky",
                       "Magnetic"],
                      ["Aurora", "Arc Light", "Oval", "Corona Sky", "Radio Glow", "Sky Curtain", "Pulsation", "Substorm"]),
    "Plasma Hiss": (["Hissing", "Plasmaspheric", "Breathing-Field", "Steady", "Grey", "Seething-Band", "Diffuse",
                     "Featureless"],
                    ["Hiss", "Plasma", "Band Noise", "Torus", "Ion Sea", "Belt", "Hum", "Murmur Band"]),
    "VLF Receivers": (["Listening", "Tuned", "Faraway-Tuned", "Polar-Station", "Antarctic", "Buried", "Loop-Antenna",
                       "Long-Wire"],
                      ["Receiver", "Station", "Antenna", "Logbook", "Loop", "Wire", "Baseband", "Night Shift"]),
    "Monk Drones": (["Chanted", "Monastic", "Gyuto", "Tantric", "Low-Voiced", "Cloistral", "Prayerful", "Droning"],
                    ["Chant", "Om", "Mantra", "Recitation", "Prayer Hall", "Puja", "Sutra", "Litany"]),
    "Kargyraa Halls": (["Kargyraa", "Growling", "Subharmonic", "Rumbling-Voice", "Ventricular", "Doubled-Low",
                        "Steppe", "Tuvan"],
                       ["Hall", "Yurt", "Valley", "Gorge", "Steppe Night", "Riverbank", "Rock Shelter", "Mountain Pass"]),
    "Giant Throats": (["Giant", "Titanic", "Colossal", "Enormous", "Mountainous", "Cyclopean", "Vast-Chested",
                       "Leviathan-Voiced"],
                      ["Throat", "Larynx", "Gullet", "Voice", "Breath", "Lung", "Bellow", "Utterance"]),
    "Vowel Tides": (["Vowelled", "Shifting-Vowel", "Mouthed", "Formant", "Opening", "Closing", "Murmured", "Intoned"],
                    ["Tide", "Swell", "Vowel", "Syllable", "Mouth Tide", "Breath Tide", "Aum", "Hum Tide"]),
    "Abyssal Choirs": (["Abyssal-Voiced", "Drowned-Voice", "Deep-Throated", "Sunken-Choir", "Benthic-Sung",
                        "Trench-Deep", "Lightless-Sung", "Pressure-Sung"],
                       ["Choir", "Chorale", "Assembly", "Choristers", "Cantors", "Psalmody", "Dirge", "Chant Line"]),
    "Overtone Caves": (["Overtone", "Whistled", "Resonant-Cave", "Harmonic-Sung", "Flute-Voiced", "Glinting-Voice",
                        "Reedy", "Bright-Sung"],
                       ["Cave", "Grotto Song", "Cavern Voice", "Hollow", "Recess", "Niche", "Den", "Lair"]),
    "Throat & Thunder": (["Thundering", "Storm-Voiced", "Roaring", "Rumble-Sung", "Tempest-Chanted", "Booming-Voice",
                          "Gale-Sung", "Thunderous"],
                         ["Chant", "Invocation", "Call", "Cry", "Roar", "Summoning", "Rite", "Incantation"]),
    "Cosmic Chant": (["Cosmic", "Stellar-Sung", "Orbiting-Voice", "Galactic-Sung", "Starborne", "Celestial-Voice",
                      "Nebular-Sung", "Void-Sung"],
                     ["Chant", "Hymn", "Om Star", "Mantra Sky", "Sky Psalm", "Star Litany", "Orbit Prayer", "Space Sutra"]),
    "Ionosphere": (["Ionospheric", "Layered", "Reflecting", "D-Layer", "E-Layer", "F-Layer", "Skywave", "Refracted"],
                   ["Ionosphere", "Layer", "Sky Mirror", "Skip", "Ceiling", "Ion Roof", "Upper Air", "Radio Sky"]),
    "Voices of the Void": (["Voiceless", "Hollow-Voiced", "Spectral-Voiced", "Disembodied", "Ethereal", "Unbodied",
                            "Whispering-Void", "Shadow-Voiced"],
                           ["Void", "Emptiness", "Nothing", "Abyss Voice", "Silence", "Nowhere", "Hollow Sky",
                            "Outer Dark"]),
    # Phase 38 (02.12.2026): worlds and moons, ships and voyages, deep time and cataclysms
    "Coronal Rain": (["Coronal", "Plasma-Lit", "Field-Bound", "Sunward", "Fiery-Veiled", "Searing", "Corona-Dripping", "Prominent"],
                     ["Rain", "Loop", "Drizzle", "Arch", "Downpour", "Filament", "Flare Loop", "Spicule"]),
    "Venus Clouds": (["Venusian", "Sulphur", "Veiled", "Crushing", "Acid-Lit", "Super-Rotating", "Hothouse", "Cytherean"],
                     ["Cloud Deck", "Pressure", "Overcast", "Haze", "Canopy", "Sky Sea", "Shroud", "Gloom"]),
    "Earthrise": (["Ascending", "Ocean-Lit", "Lunar-Horizon", "Moon-Watched", "Far-Away", "Cradle-Bright", "Silent-Climbing", "Pale-Glowing"],
                  ["Earthrise", "Homeworld", "Blue Marble", "Earthlight", "Crescent Earth", "Home Glow", "Terminator", "Rise"]),
    "Lunar Seas": (["Lunar", "Basin-Dark", "Regolith", "Airless", "Grey-Powdered", "Hushed", "Selenic", "Impact-Still"],
                   ["Sea", "Mare Floor", "Basalt Plain", "Dust Field", "Tranquility", "Crater", "Highland", "Rille"]),
    "Martian Winds": (["Martian", "Rust", "Ochre", "Rarefied", "Red-Dust", "Arean", "Iron-Red", "Grit-Swept"],
                      ["Wind", "Gust", "Dune", "Breeze", "Sandfall", "Haboob", "Plain", "Canyon Air"]),
    "Dust Devils": (["Careening", "Spinning-Sand", "Writhing", "Churning", "Gyrating", "Looping", "Rising-Grit", "Swerving"],
                    ["Dust Devil", "Whirlwind", "Funnel", "Twister", "Column", "Eddy", "Spiral", "Vortex Track"]),
    "Jovian Storms": (["Jovian", "Striped", "Thundering", "Great-Crimson", "Ammonia-Decked", "Zonal", "Gas-Giant", "Cyclone-Eyed"],
                      ["Storm", "Red Spot", "Cloud Band", "Belt", "Lightning Deck", "Tempest", "Oval", "Squall Line"]),
    "Io Torus": (["Ionic", "Volcanic-Lit", "Encircling", "Sulphur-Lit", "Current-Linked", "Crackling", "Moon-Bound", "Jupiter-Loud"],
                 ["Torus", "Flux Tube", "Radio Burst", "Plasma Ring", "Io Wake", "Decameter Song", "Aurora Footprint", "Sodium Cloud"]),
    "Ring Systems": (["Encircled", "Shepherded", "Icy-Bright", "Cassini", "Woven", "Saturnian", "Parted", "Sunlit-Ice"],
                     ["Ring", "Ringlet", "Division", "Ring Plane", "Spoke", "Braid", "Gap", "Ring Shadow"]),
    "Ice Moons": (["Europan", "Frozen-Over", "Subsurface", "Frost-Bound", "Cryovolcanic", "Buried-Water", "Glacial", "Lid-Sealed"],
                  ["Ice Moon", "Under-Sea", "Ice Shell", "Hidden Ocean", "Crust", "Lineae", "Brine", "Moon Sea"]),
    "Ice Geysers": (["Erupting", "Hissing", "Bursting", "Rift-Lined", "Gushing", "Cryo", "Spouting", "Sublimating"],
                    ["Geyser", "Plume", "Vent", "Jet", "Fountain", "Ice Spray", "Fissure", "Tiger Stripe"]),
    "Methane Rain": (["Titanian", "Methane", "Dim-Orange", "Slow-Settling", "Hydrocarbon", "Kraken", "Smog-Lit", "Pitch-Dark"],
                     ["Rain", "Lake", "Drizzle", "Shoreline", "Mare Rain", "Haze Fall", "Lakeshore", "Downfall"]),
    "Ice Giant Winds": (["Neptunian", "Uranian", "Supersonic", "Azure", "Cold-Cyan", "Methane-Tinted", "Vortex-Eyed", "Far-Flung"],
                        ["Wind", "Jet Stream", "Dark Spot", "Blue Gale", "Polar Wind", "Scooter", "Gale", "Storm Belt"]),
    "Kuiper Drift": (["Kuiper", "Trans-Neptunian", "Rime-Dark", "Distant", "Faint", "Lonesome", "Scattered", "Cold-Classical"],
                     ["Drift", "Belt", "Icy Body", "Plutoid", "Frost World", "Relic", "Outpost", "Far Ice"]),
    "Twilight Worlds": (["Tidal-Locked", "Amber-Lit", "Split-Lit", "Gloam-Bound", "Ember-Sided", "Eyeball", "Penumbral", "Ever-Evening"],
                        ["World", "Terminator Line", "Dusk Belt", "Twilight Zone", "Day Side", "Night Side", "Sunset Ring", "Half World"]),
    "Binary Suns": (["Binary", "Twofold", "Mirrored", "Coupled", "Circumbinary", "Dual-Lit", "Occulting", "Companion"],
                    ["Suns", "Sunset", "Dawn Pair", "Twin Star", "Double Shadow", "Pair", "Eclipse", "Duet"]),
    "Station Nights": (["Orbital", "Station", "Late-Shift", "Low-Orbit", "Docked", "Pressurised", "Airlocked", "Quiet-Running"],
                       ["Night", "Module", "Hum", "Bay", "Corridor", "Watch", "Habitat", "Deck"]),
    "Orbital Dawns": (["Orbit-Bound", "Sixteenth", "Ninety-Minute", "Racing", "Brief", "Gleaming", "Rim-Lit", "Quick-Rising"],
                      ["Dawn", "Sunrise", "Daybreak", "Limb Glow", "Morning", "Glint", "Light Arc", "Day Line"]),
    "Spacewalks": (["Tethered", "Adrift", "Suited", "Zero-G", "Untethered", "Outboard", "Helmeted", "Slow-Turning"],
                   ["Spacewalk", "EVA", "Float", "Drift", "Handhold", "Airlock Exit", "Excursion", "Visor View"]),
    "Solar Sails": (["Sunlit", "Beam-Driven", "Gossamer", "Mirrored", "Photon", "Unfurled", "Silvered", "Sun-Pushed"],
                    ["Sail", "Light Sail", "Membrane", "Sailcraft", "Spinnaker", "Reflector", "Wing", "Kite"]),
    "Singing Tethers": (["Humming", "Taut", "Spun-Out", "Plasma-Strung", "Long-Strung", "Conducting", "Thrumming", "Swaying"],
                        ["Tether", "Cable", "Strand", "Line", "Wire", "Space Rope", "Lanyard", "Filament Line"]),
    "Generation Ships": (["Generational", "Ancient", "Century", "Patient", "Ancestral", "Slow-Sailing", "Vaulted", "Inherited"],
                         ["Ship", "Ark", "Voyage", "Hold", "Keel Hall", "Deck Garden", "Long Hall", "Hull Choir"]),
    "Cryosleep": (["Frozen", "Dormant-Crew", "Suspended", "Cold-Resting", "Vault-Held", "Chilled", "Hibernating", "Glass-Lidded"],
                  ["Sleep", "Pod", "Berth", "Dream", "Stasis", "Slumber", "Cradle Pod", "Long Sleep"]),
    "Long Probes": (["Wandering", "Far-Calling", "Long-Range", "Trailblazing", "Gold-Plated", "Outbound", "Plutonium-Warm", "Lonely"],
                    ["Probe", "Voyager", "Carrier", "Signal", "Envoy", "Pioneer", "Messenger", "Record"]),
    "Heliopause": (["Outermost", "Termination", "Bow-Pressed", "Solar-Wind", "Threshold", "Enveloped", "Interstellar", "Pressure-Held"],
                   ["Heliopause", "Shock", "Boundary", "Edge", "Front", "Sheath", "Bubble", "Frontier"]),
    "Oort Cloud": (["Oort", "Snowball-Home", "Far-Frozen", "Deep-Cold", "Dim-Lit", "Light-Year", "Lingering", "Sphere-Wide"],
                   ["Cloud", "Shell", "Comet Nest", "Reservoir", "Outer Halo", "Ice Field", "Haven", "Fringe"]),
    "First Contact": (["Responding", "Unknown", "Ordered", "Prime", "Repeating", "Listening", "Alien", "Coded"],
                      ["Contact", "Message", "Signal Pattern", "Greeting", "Reply", "Hail", "Sequence", "Beacon"]),
    "Ark Gardens": (["Hydroponic", "Leaf-Lit", "Shipboard", "Grown", "Lamplit", "Terraced", "Misted", "Cultivated"],
                    ["Garden", "Grove", "Orchard", "Greenhouse", "Seedbank", "Arboretum", "Meadow Deck", "Herb Bay"]),
    "Pulsar Beacons": (["Neutron-Lit", "Millisecond", "Sweeping", "Spinning-Neutron", "Timed", "Blinking", "Periodic", "Precise"],
                       ["Pulsar", "Beacon", "Lighthouse", "Pulse", "Strobe", "Clock Star", "Flash", "Metronome"]),
    "Radio Dishes": (["Parabolic", "Gridded", "Hydrogen-Tuned", "Night-Pointing", "Deep-Field", "Wideband", "Patient", "Sky-Facing"],
                     ["Dish", "Array", "Antenna", "Receiver", "Ear", "Telescope", "Feed Horn", "Baseline"]),
    "Ion Drives": (["Xenon", "Blue-Hazed", "Steady", "Gentle-Push", "Grid-Charged", "Hall-Effect", "Constant", "Cobalt"],
                   ["Drive", "Thruster", "Exhaust", "Thrust", "Engine", "Plume Glow", "Burn", "Ion Stream"]),
    "Starship Wakes": (["Lensed", "Current-Riding", "Superluminal", "Creasing", "Prow-Parted", "Space-Bending", "Streamlined", "Vanishing"],
                       ["Wake", "Slipstream", "Bow Wave", "Fold", "Trail", "Warp Echo", "Contrail", "Passage"]),
    "First Light": (["Primordial", "Awakening", "Reionizing", "First-Born", "Earliest", "Infant", "Igniting", "Ancient"],
                    ["Light", "Glow", "Dawn", "Spark", "Kindling", "Cosmic Morning", "Beginning", "Ember"]),
    "Star Nurseries": (["Nascent", "Newborn", "Towering", "Embryonic", "Swaddled", "Sheltered", "Star-Forming", "Dusty"],
                       ["Nursery", "Pillar", "Cradle Cloud", "Protostar", "Cocoon", "Birthplace", "Globule", "Womb"]),
    "Dust Disks": (["Protoplanetary", "Gathering", "Grooved", "Gravel", "Coalescing", "Orbiting", "Clumping", "Settling"],
                   ["Disk", "Pebble Ring", "Debris", "Annulus", "Dust Belt", "Planetesimal", "Gap Ring", "Seed World"]),
    "Comet Tails": (["Long-Haired", "Blue-Plumed", "Sungrazing", "Outgassing", "Long-Period", "Bright-Headed", "Flowing", "Returning"],
                    ["Tail", "Coma", "Comet", "Streamer", "Nucleus", "Ion Tail", "Dust Tail", "Visitor"]),
    "Meteor Showers": (["Geminid", "Perseid", "Leonid", "Falling", "Flashing", "Midnight", "Nightlong", "Burning"],
                       ["Meteors", "Shower", "Streak", "Fireball", "Shooting Star", "Radiant", "Bolide", "Trail Light"]),
    "Starquakes": (["Quaking", "Splintered", "Crust-Breaking", "Stuttering", "Trembling", "Shuddering", "Neutron", "Seismic"],
                   ["Starquake", "Glitch", "Tremor", "Mantle Crack", "Shock", "Quake", "Fracture", "Aftershock"]),
    "Magnetars": (["Overcharged", "Erupting", "Ultra-Strong", "Twisted", "Soft-Gamma", "Furious", "Strained", "Flashing"],
                  ["Magnetar", "Flare", "Field", "Star Core", "Burst", "Repeater", "Torsion", "Pulse Star"]),
    "Supernova Remnants": (["Exploded", "Expanding", "Blasted", "Scattered", "Crab", "Shattered", "Glowing", "Ejected"],
                           ["Remnant", "Shell", "Shockfront", "Filament Web", "Afterglow Cloud", "Bubble Shell", "Debris Cloud", "Echo Light"]),
    "Planetary Nebulae": (["Ring", "Shed", "Fluorescent", "Hourglass", "Cat-Eye", "Butterfly", "Dying-Lit", "Ionised"],
                          ["Nebula", "Shell Glow", "Halo", "Envelope", "Bubble", "Veil", "Lantern", "Mantle"]),
    "Quasar Jets": (["Relativistic", "Focused", "Fierce", "Collimated", "Radiant", "Superluminous", "Accretion-Fed", "Distant-Bright"],
                    ["Jet", "Quasar", "Beam", "Lobe", "Blazar", "Core", "Knot", "Searchlight"]),
    "Galactic Core": (["Galactic", "Innermost", "Crowded", "Swollen", "Teeming", "Swirling", "Dense-Starred", "Inward-Bound"],
                      ["Core", "Bulge", "Centre", "Heart", "Nucleus Field", "Star Swarm", "Hub", "Bar"]),
    "Dark Matter": (["Unseen", "Dark", "Invisible", "Lightless", "Enfolding", "Shadowed", "Concealed", "Silent"],
                    ["Matter", "Halo Mass", "Scaffold", "Pull", "Weight", "Hidden Field", "Substrate", "Undercurrent"]),
    "Cosmic Web": (["Fibrous", "Knitted", "Interlaced", "Gossamer", "Netted", "Cosmic-Woven", "Laced", "Clustered"],
                   ["Web", "Filament", "Thread", "Node", "Strand Web", "Wall", "Void Edge", "Lattice"]),
    "Lagrange Points": (["Level", "Poised", "Lagrangian", "Equilibrial", "Floating", "Halo-Orbit", "Co-Orbital", "Unmoving"],
                        ["Point", "Balance", "Hover", "Station", "Trojans", "Saddle", "Rest", "Haven Point"]),
    "Asteroid Belts": (["Tumbling", "Stony", "Ringed", "Loose-Packed", "Kirkwood", "Spinning", "Metallic", "Cratered"],
                       ["Asteroid", "Belt", "Rubble Pile", "Boulder", "Fragment", "Rock", "Moonlet", "Gap Belt"]),
    "Last Stars": (["Ultimate", "Fading", "Closing", "Dimming", "Cooling", "Lingering-Crimson", "Long-Lived", "Evening"],
                   ["Stars", "Cinder Star", "Red Dwarf", "Remnant Glow", "Last Light", "Final Glow", "Dusk Star", "Black Dwarf"]),
}


def f(x, digits=4):
    """A number as the table writes it: short, never in exponent form."""
    s = f"{x:.{digits}f}"
    if "." in s:   # only a fraction's zeros: 180 stays 180
        s = s.rstrip("0").rstrip(".")
    return s if s not in ("", "-0") else "0"


class Recipe:
    """One preset in the making: the parameters it changes and its matrix rows."""

    def __init__(self, rng):
        self.rng = rng
        self.p = {}
        self.rows = []

    def u(self, lo, hi):
        """A uniform draw."""
        return self.rng.uniform(lo, hi)

    def lg(self, lo, hi):
        """A draw even on a log scale (times, rates, frequencies)."""
        import math
        return math.exp(self.rng.uniform(math.log(lo), math.log(hi)))

    def pick(self, *items):
        """One of the items."""
        return self.rng.choice(items)

    def set(self, key, value):
        """A parameter."""
        self.p[key] = value

    def row(self, src, target, depth, via=None):
        """A matrix row, its depth scaled by a via source's amount when one is given."""
        self.rows.append(f"{src}>{target}:{f(depth, 3)}" + (f":{via}" if via else ""))


def common(r, filtered):
    """What every preset shares: the macros' meaning, the wheel, pressure, a slow life in the cloud."""
    r.row("macro1", "motion_depth", 0.45)
    r.row("macro1", "motion_rate", 0.2)
    r.row("macro2", "cutoff" if filtered else "brightness", 0.35)
    r.row("macro3", "air", 0.7)
    r.row("macro4", "depth", 0.35)
    r.row("macro4", "far_level", 0.25)
    r.row("wheel", "cutoff" if filtered else "brightness", 0.3)
    r.row("pressure", "presence", 0.5)
    # A slow LFO on the cloud's width, a random curve on its drift: every preset lives a little.
    r.set("lfo1_rate", f(r.lg(0.008, 0.06)))
    r.row("lfo1", "cloud_width", round(r.u(0.04, 0.12), 3))
    r.row("random", "drift", round(r.u(0.05, 0.15), 3))


def envelope(r, attack, decay, sustain, release):
    """The voice's envelope."""
    r.set("attack", f(attack, 3))
    r.set("decay", f(decay, 3))
    r.set("sustain", f(sustain, 3))
    r.set("release", f(release, 3))


def conductor(r, chords=True, every=(30, 120), density=(4, 6), low=(36, 43), high=(72, 84)):
    """The conductor's pace and register."""
    r.set("auto_mode", 1 if chords else 0)
    r.set("auto_rate", f(r.lg(*every), 1))
    r.set("brain_rate", f(r.lg(15, 60), 1))
    r.set("brain_density", max(4, r.rng.randint(*density)))
    r.set("brain_low", r.rng.randint(*low))
    r.set("brain_high", r.rng.randint(*high))
    r.set("root", r.rng.randint(0, 11))


def g_sleep(r):
    r.set("scale", r.pick(SCALE["JI 7-limit"], SCALE["Otonality"], SCALE["JI Major"], SCALE["Harmonic"], SCALE["JI Minor"]))
    r.set("purity", 1)
    r.set("motion", r.pick(MOTION["Breathe"], MOTION["Breathe"], MOTION["None"], MOTION["Aurora"]))
    r.set("landscape", r.pick(LAND["Aurora"], LAND["Tides"]))
    r.set("cloud_width", f(r.u(12, 32), 1))
    r.set("tilt", f(r.u(1.2, 1.7), 2))
    r.set("brightness", f(r.u(0.45, 0.85), 2))
    envelope(r, r.lg(10, 30), r.lg(4, 12), r.u(0.8, 1), r.lg(20, 45))
    conductor(r, True, (60, 180), (4, 6))
    r.set("depth", f(r.u(0.6, 0.85), 2))
    r.set("far_decay", f(r.u(30, 60), 1))
    r.set("breath", f(r.u(0.2, 0.5), 2))
    r.set("tide", f(r.u(5, 15), 1))
    r.set("brain_timbre", f(r.u(0, 0.5), 2))
    common(r, False)


def g_choirs(r):
    r.set("filter_model", FILTER["Formant"])
    r.set("cutoff", f(r.lg(300, 4000), 0))
    r.set("resonance", f(r.u(0.4, 0.8), 2))
    r.set("keytrack", f(r.u(0, 0.3), 2))
    r.set("motion", r.pick(MOTION["Aurora"], MOTION["Breathe"]))
    r.set("landscape", LAND["Choir"])
    r.set("cloud_width", f(r.u(30, 60), 1))
    r.set("tilt", f(r.u(0.9, 1.3), 2))
    r.set("shimmer", f(r.u(0.4, 0.8), 2))
    envelope(r, r.lg(3, 12), r.lg(2, 8), r.u(0.8, 1), r.lg(8, 25))
    conductor(r, True, (30, 120), (4, 6), (45, 52), (74, 86))
    r.set("lfo2_shape", LFO["Sine"])
    r.set("lfo2_rate", f(r.lg(0.01, 0.08), 4))
    r.row("lfo2", "cutoff", round(r.u(0.1, 0.3), 3))   # the vowel turns
    common(r, True)


def g_glass(r):
    r.set("inharmonic", f(r.u(0.2, 0.6), 2))
    r.set("tilt", f(r.u(0.6, 1.0), 2))
    r.set("brightness", f(r.u(0.8, 1), 2))
    r.set("cloud_width", f(r.u(3, 10), 1))
    r.set("shimmer", f(r.u(0.1, 0.3), 2))
    r.set("presence", f(r.u(2, 5), 1))
    r.set("motion", r.pick(MOTION["Pendulum"], MOTION["Random"], MOTION["None"]))
    envelope(r, r.lg(0.05, 0.6), r.lg(3, 12), r.u(0.1, 0.4), r.lg(6, 20))
    conductor(r, r.rng.random() < 0.6, (20, 60), (3, 5), (52, 60), (80, 92))
    r.set("env1_shape", ENV["Pulse"])
    r.set("env1_rate", f(r.lg(0.1, 0.5), 3))
    r.row("env1", "brightness", -round(r.u(0.1, 0.25), 3))
    common(r, False)


def g_bells(r):
    r.set("inharmonic", f(r.u(0.5, 1.0), 2))
    r.set("odd_even", f(r.u(-0.6, 0.6), 2))
    r.set("tilt", f(r.u(0.7, 1.1), 2))
    r.set("cloud_width", f(r.u(2, 8), 1))
    r.set("scale", r.pick(SCALE["Timbre"], SCALE["JI Pentatonic"], SCALE["Slendro"], SCALE["JI 7-limit"]))
    r.set("motion", r.pick(MOTION["None"], MOTION["Wave"]))
    envelope(r, r.lg(0.01, 0.1), r.lg(6, 20), r.u(0, 0.2), r.lg(10, 30))
    conductor(r, False, (20, 60), (3, 5), (40, 52), (72, 88))
    r.set("brain_rate", f(r.lg(6, 20), 1))
    r.set("brain_hold_min", f(r.u(5, 10), 1))
    r.set("brain_hold_max", f(r.u(12, 30), 1))
    r.set("far_decay", f(r.u(25, 50), 1))
    common(r, False)


def g_strings(r):
    r.set("tilt", f(r.u(0.8, 1.1), 2))
    r.set("cloud_width", f(r.u(18, 40), 1))
    r.set("drift", f(r.u(5, 12), 1))
    r.set("shimmer", f(r.u(0.5, 0.8), 2))
    r.set("filter_model", FILTER["LP 12"])
    r.set("cutoff", f(r.lg(1200, 4000), 0))
    r.set("keytrack", f(r.u(0.5, 0.8), 2))
    r.set("filter_env", f(r.u(1, 2), 2))
    r.set("resonance", f(r.u(0.05, 0.3), 2))
    r.set("motion", r.pick(MOTION["Breathe"], MOTION["None"]))
    envelope(r, r.lg(1, 6), r.lg(2, 6), r.u(0.7, 0.95), r.lg(4, 12))
    conductor(r, True, (20, 90), (4, 6))
    common(r, True)


def g_organs(r):
    r.set("odd_even", f(r.pick(r.u(-0.9, -0.4), r.u(0.4, 0.9)), 2))
    r.set("cloud_width", f(r.u(2, 8), 1))
    r.set("tilt", f(r.u(0.9, 1.4), 2))
    r.set("shimmer", f(r.u(0.1, 0.3), 2))
    r.set("presence", f(r.u(0, 3), 1))
    r.set("motion", r.pick(MOTION["None"], MOTION["Breathe"]))
    r.set("purity", f(r.u(0.6, 1), 2))
    envelope(r, r.lg(0.3, 2), r.lg(1, 4), r.u(0.85, 1), r.lg(2, 8))
    conductor(r, True, (20, 80), (4, 6))
    r.set("far_size", f(r.u(1.8, 3), 2))
    r.set("far_decay", f(r.u(20, 45), 1))
    common(r, False)


def g_air(r):
    r.set("air", f(r.u(0.5, 1), 2))
    r.set("air_width", f(r.u(1000, 2400), 0))
    r.set("air_jitter", f(r.lg(4, 20), 2))
    r.set("air_center", f(r.u(1, 6), 2))
    r.set("brightness", f(r.u(0.3, 0.7), 2))
    r.set("motion", MOTION["Aurora"])
    r.set("landscape", r.pick(LAND["Rain"], LAND["Tides"], LAND["Aurora"]))
    r.set("cloud_width", f(r.u(20, 50), 1))
    envelope(r, r.lg(4, 16), r.lg(4, 10), r.u(0.8, 1), r.lg(10, 30))
    conductor(r, True, (40, 150), (3, 5))
    r.set("lfo3_shape", LFO["Random"])
    r.set("lfo3_rate", f(r.lg(0.05, 0.3), 3))
    r.row("lfo3", "air_center", round(r.u(0.1, 0.3), 3))
    common(r, False)


def g_space(r):
    r.set("tilt", f(r.u(1.6, 2.4), 2))
    r.set("depth", f(r.u(0.8, 1), 2))
    r.set("far_decay", f(r.u(45, 90), 1))
    r.set("far_level", f(r.u(0.8, 1), 2))
    r.set("doppler", f(r.u(0.5, 1), 2))
    r.set("breath", f(r.u(0.4, 0.9), 2))
    r.set("breath_rate", f(r.lg(0.01, 0.06), 3))
    r.set("air", f(r.u(0.2, 0.4), 2))
    r.set("air_center", f(r.u(1, 2), 2))
    r.set("motion", r.pick(MOTION["Breathe"], MOTION["Aurora"], MOTION["Wave"]))
    r.set("landscape", r.pick(LAND["Tides"], LAND["Shepard"]))
    envelope(r, r.lg(10, 30), r.lg(6, 15), r.u(0.8, 1), r.lg(25, 60))
    conductor(r, True, (90, 240), (3, 5), (24, 36), (55, 67))
    r.set("brain2_on", 1)
    r.set("brain2_interval", r.pick(-12, -24, 7))
    common(r, False)


def g_gliss(r):
    r.set("motion", MOTION["Glissando"])
    r.set("motion_rate", f(r.lg(0.3, 1.5), 3))
    r.set("cloud_width", f(r.u(10, 40), 1))
    r.set("tilt", f(r.u(1.0, 1.5), 2))
    envelope(r, r.lg(4, 12), r.lg(3, 8), r.u(0.8, 1), r.lg(10, 25))
    conductor(r, True, (25, 90), (4, 6))
    common(r, False)


def g_pendulum(r):
    r.set("motion", MOTION["Pendulum"])
    r.set("motion_rate", f(r.lg(0.3, 2), 3))
    r.set("motion_depth", f(r.u(0.6, 1), 2))
    r.set("tilt", f(r.u(0.9, 1.4), 2))
    r.set("cloud_width", f(r.u(5, 25), 1))
    envelope(r, r.lg(2, 8), r.lg(2, 6), r.u(0.8, 1), r.lg(8, 20))
    conductor(r, True, (30, 120), (4, 6))
    common(r, False)


def g_waves(r):
    r.set("motion", MOTION["Wave"])
    r.set("motion_rate", f(r.lg(0.3, 1.5), 3))
    r.set("motion_depth", f(r.u(0.5, 1), 2))
    r.set("tilt", f(r.u(0.9, 1.4), 2))
    r.set("cloud_width", f(r.u(10, 35), 1))
    envelope(r, r.lg(3, 10), r.lg(3, 8), r.u(0.8, 1), r.lg(8, 25))
    conductor(r, True, (30, 120), (4, 6))
    common(r, False)


def g_shepard(r):
    r.set("motion", MOTION["Aurora"])
    r.set("landscape", r.pick(LAND["Shepard"], LAND["Tides"]))
    r.set("motion_rate", f(r.lg(0.5, 2), 3))
    r.set("tilt", f(r.u(0.8, 1.2), 2))
    r.set("cloud_width", f(r.u(15, 40), 1))
    envelope(r, r.lg(4, 12), r.lg(3, 8), r.u(0.8, 1), r.lg(10, 25))
    conductor(r, True, (45, 150), (4, 6))
    common(r, False)


def g_shimmer(r):
    r.set("shimmer", f(r.u(0.7, 1), 2))
    r.set("shimmer_rate", f(r.lg(0.3, 1.5), 3))
    r.set("presence", f(r.u(3, 6), 1))
    r.set("brightness", f(r.u(0.7, 1), 2))
    r.set("cloud_width", f(r.u(20, 50), 1))
    r.set("tilt", f(r.u(0.8, 1.2), 2))
    r.set("motion", r.pick(MOTION["Random"], MOTION["Breathe"]))
    envelope(r, r.lg(3, 10), r.lg(3, 8), r.u(0.8, 1), r.lg(8, 25))
    conductor(r, True, (30, 120), (4, 6), (48, 55), (80, 92))
    common(r, False)


def g_dark(r):
    r.set("filter_model", FILTER["LP 24"])
    r.set("cutoff", f(r.lg(150, 700), 0))
    r.set("keytrack", f(r.u(0.2, 0.5), 2))
    r.set("resonance", f(r.u(0.1, 0.5), 2))
    r.set("tilt", f(r.u(1.8, 2.6), 2))
    r.set("brain2_on", 1)
    r.set("brain2_interval", r.pick(-12, -24, -7))
    r.set("motion", r.pick(MOTION["Breathe"], MOTION["None"], MOTION["Aurora"]))
    r.set("landscape", LAND["Tides"])
    envelope(r, r.lg(8, 25), r.lg(5, 12), r.u(0.8, 1), r.lg(15, 40))
    conductor(r, False, (40, 120), (3, 5), (28, 38), (60, 72))
    r.set("brain_rate", f(r.lg(20, 60), 1))
    common(r, True)


def g_micro(r):
    scale = r.pick("Bohlen-Pierce", "Slendro", "Harmonic", "Subharmonic", "Pythagorean", "Timbre")
    r.set("scale", SCALE[scale])
    if scale == "Bohlen-Pierce":
        r.set("keymap", 1)
    if scale == "Timbre":
        r.set("inharmonic", f(r.u(0.2, 0.6), 2))
        r.set("brain_timbre", f(r.u(0.5, 1), 2))
    r.set("purity", 1)
    r.set("cloud_width", f(r.u(4, 15), 1))
    r.set("tilt", f(r.u(1.0, 1.5), 2))
    r.set("motion", r.pick(MOTION["Breathe"], MOTION["None"], MOTION["Pendulum"]))
    envelope(r, r.lg(3, 12), r.lg(3, 8), r.u(0.8, 1), r.lg(8, 25))
    conductor(r, True, (30, 120), (4, 6))
    common(r, False)


def g_keys(r):
    r.set("brain_on", 0)
    r.set("keys_depth", f(r.u(0.1, 0.3), 2))
    r.set("motion", r.pick(MOTION["None"], MOTION["Breathe"], MOTION["Wave"]))
    r.set("cloud_width", f(r.u(8, 20), 1))
    r.set("filter_model", FILTER["LP 12"])
    r.set("cutoff", f(r.lg(800, 3000), 0))
    r.set("filter_env", f(r.u(1, 3), 2))
    r.set("keytrack", f(r.u(0.4, 0.8), 2))
    envelope(r, r.lg(0.02, 0.5), r.lg(1, 4), r.u(0.5, 0.9), r.lg(2, 8))
    r.set("root", r.rng.randint(0, 11))
    r.row("velocity", "brightness", round(r.u(0.15, 0.35), 3))
    common(r, True)


RECIPES = [g_sleep, g_choirs, g_glass, g_bells, g_strings, g_organs, g_air, g_space,
           g_gliss, g_pendulum, g_waves, g_shepard, g_shimmer, g_dark, g_micro, g_keys]


# The effects per group (12.10.2026): each entry a probability and ranges. echo: Noctuary's first
# delay (level, left time in s, feedback; the right time 1.2 .. 1.6 times the left); echo2: the
# second, in series; room: early reflections, room size, near reverb, its decay; modal: the modal
# hall on the GPU (level, decay, damping, tuned share, spread in cents); far: diffusion and the
# network (2 Colourless, 3 Rotating). What a group leaves out keeps the table's default.
FX = {
    "Sleep Concert":   dict(echo=(0.6, (0.10, 0.25), (1.2, 3.0), (0.35, 0.60)), echo2=(0.3, (0.08, 0.18)),
                            room=((0.10, 0.25), (10, 25), (0.05, 0.15), (1.5, 3.0)),
                            modal=(0.8, (0.15, 0.35), (10, 25), (0.3, 0.5), (0.3, 0.8), (3, 10)), far=((0.4, 0.8), (2, 3))),
    "Choirs":          dict(echo=(0.3, (0.08, 0.15), (0.8, 2.0), (0.30, 0.50)),
                            room=((0.20, 0.40), (18, 35), (0.15, 0.30), (1.5, 3.5)),
                            modal=(0.6, (0.10, 0.25), (6, 14), (0.3, 0.5), (0.2, 0.6), (4, 12))),
    "Glass":           dict(echo=(0.7, (0.15, 0.30), (0.25, 0.9), (0.40, 0.70)),
                            modal=(0.9, (0.25, 0.45), (8, 20), (0.1, 0.3), (0.6, 1.0), (0, 4))),
    "Bells":           dict(echo=(0.5, (0.10, 0.25), (0.6, 1.8), (0.30, 0.55)),
                            modal=(1.0, (0.25, 0.45), (15, 40), (0.2, 0.4), (0.7, 1.0), (2, 8))),
    "Strings":         dict(echo=(0.3, (0.08, 0.15), (0.6, 1.5), (0.30, 0.50)),
                            room=((0.25, 0.45), (15, 30), (0.15, 0.30), (1.8, 3.5)),
                            modal=(0.5, (0.10, 0.20), (5, 12), (0.3, 0.5), (0.2, 0.5), (4, 12))),
    "Organs":          dict(room=((0.30, 0.50), (25, 40), (0.20, 0.35), (2.5, 5.0)),
                            modal=(0.6, (0.15, 0.30), (8, 18), (0.3, 0.5), (0.0, 0.3), (4, 12))),
    "Air & Noise":     dict(echo=(0.5, (0.10, 0.25), (0.4, 1.6), (0.35, 0.60)),
                            modal=(0.8, (0.20, 0.40), (6, 20), (0.4, 0.7), (0.0, 0.2), (6, 15))),
    "Deep Space":      dict(echo=(0.8, (0.15, 0.30), (1.5, 4.0), (0.50, 0.75)), echo2=(0.5, (0.10, 0.20)),
                            modal=(0.9, (0.25, 0.45), (25, 60), (0.4, 0.7), (0.3, 0.7), (4, 12)), far=((0.6, 0.9), (3, 3))),
    "Glissandi":       dict(echo=(0.5, (0.10, 0.20), (0.5, 1.5), (0.35, 0.55)),
                            modal=(0.7, (0.15, 0.30), (8, 20), (0.3, 0.5), (0.0, 0.4), (4, 12))),
    "Pendulums":       dict(echo=(0.8, (0.15, 0.30), (0.3, 1.2), (0.30, 0.60)),
                            modal=(0.5, (0.10, 0.25), (6, 15), (0.3, 0.5), (0.3, 0.7), (3, 10))),
    "Waves":           dict(echo=(0.5, (0.10, 0.20), (0.8, 2.5), (0.35, 0.60)),
                            modal=(0.8, (0.20, 0.35), (10, 25), (0.3, 0.5), (0.3, 0.7), (3, 10))),
    "Shepard & Tides": dict(echo=(0.4, (0.10, 0.20), (1.0, 2.5), (0.35, 0.60)),
                            modal=(0.9, (0.25, 0.40), (12, 30), (0.3, 0.5), (0.7, 1.0), (2, 8))),
    "Shimmer":         dict(echo=(0.8, (0.15, 0.30), (0.2, 0.8), (0.40, 0.70)),
                            modal=(0.8, (0.20, 0.40), (10, 25), (0.1, 0.3), (0.5, 0.9), (2, 8))),
    "Dark Drones":     dict(echo=(0.4, (0.10, 0.20), (2.0, 4.0), (0.40, 0.65)),
                            modal=(1.0, (0.25, 0.45), (30, 60), (0.5, 0.8), (0.2, 0.6), (4, 12)), far=((0.7, 0.9), (3, 3))),
    "Microtonal":      dict(echo=(0.4, (0.10, 0.20), (0.6, 2.0), (0.30, 0.55)),
                            modal=(1.0, (0.25, 0.45), (10, 30), (0.2, 0.5), (0.8, 1.0), (0, 5))),
    "Keys":            dict(echo=(0.4, (0.10, 0.20), (0.3, 0.9), (0.30, 0.50)),
                            room=((0.20, 0.35), (8, 18), (0.15, 0.25), (1.2, 2.5)),
                            modal=(0.5, (0.10, 0.25), (5, 12), (0.3, 0.5), (0.4, 0.8), (3, 10))),
}


# The field, the dispersion and the hall's breath per group (12.10.2026), drawn after the effects:
# field = (probability, modes, pull, radius in cents, spring, wander); disp = (probability, seconds);
# breath = (probability, amount). Modes: 1 Scale, 2 Swarm, 3 Scatter.
MOTION_FX = {
    "Sleep Concert":   dict(field=(0.2, (2,), (0.2, 0.4), (80, 300), (0.3, 0.6), (0.02, 0.08)), breath=(0.4, (0.2, 0.6))),
    "Glass":           dict(disp=(0.6, (0.1, 0.8))),
    "Bells":           dict(disp=(0.5, (0.1, 0.6))),
    "Air & Noise":     dict(field=(0.3, (3,), (0.4, 0.8), (60, 250), (0.2, 0.5), (0.05, 0.3)), disp=(0.3, (0.2, 1.0))),
    "Deep Space":      dict(field=(0.4, (2, 3), (0.3, 0.7), (100, 400), (0.1, 0.4), (0.02, 0.1)), breath=(0.6, (0.3, 0.8))),
    "Glissandi":       dict(field=(0.4, (2,), (0.4, 0.8), (100, 400), (0.1, 0.4), (0.05, 0.2))),
    "Waves":           dict(field=(0.3, (2,), (0.3, 0.6), (150, 500), (0.2, 0.5), (0.02, 0.08))),
    "Shimmer":         dict(field=(0.4, (3,), (0.4, 0.8), (60, 250), (0.2, 0.5), (0.05, 0.3)), disp=(0.3, (0.1, 0.5))),
    "Dark Drones":     dict(breath=(0.6, (0.3, 0.8))),
    "Microtonal":      dict(field=(0.4, (1,), (0.3, 0.7), (20, 80), (0.0, 0.3), (0.05, 0.1))),
    "Keys":            dict(disp=(0.4, (0.05, 0.4))),
}


def motion_effects(r, group):
    """The group's field, dispersion and hall breath, drawn after its effects."""
    fx = MOTION_FX.get(group, {})
    if "field" in fx:
        p, modes, pull, radius, spring, wander = fx["field"]
        if r.rng.random() < p:
            r.set("field_mode", r.pick(*modes))
            r.set("field_strength", f(r.u(*pull), 2))
            r.set("field_radius", f(r.u(*radius), 0))
            r.set("field_spring", f(r.u(*spring), 2))
            r.set("field_rate", f(r.lg(*wander), 3))
            r.set("field_count", r.rng.randint(2, 6))
    if "disp" in fx:
        p, span = fx["disp"]
        if r.rng.random() < p:
            r.set("dispersion", f(r.u(*span) * (1 if r.rng.random() < 0.8 else -1), 2))
    if "breath" in fx:
        p, amount = fx["breath"]
        if r.rng.random() < p:
            r.set("modal_breath", f(r.u(*amount), 2))


# Phase 9 per group (12.10.2026), drawn last: memory = (probability, level, time s, bloom s);
# tune = (probability, self-tune); paint = (probability, paint), only where the preset has a modal
# hall; spec = (probability, level, time s, tilt, scatter, feedback). Binaural is the listener's and
# never set by a preset (Presets.h keptByPresets).
P9_FX = {
    "Sleep Concert":   dict(memory=(0.5, (0.3, 0.6), (60, 180), (3, 10)), paint=(0.3, (0.3, 0.7))),
    "Choirs":          dict(memory=(0.3, (0.2, 0.5), (40, 120), (2, 6)), tune=(0.4, (0.3, 0.8))),
    "Glass":           dict(spec=(0.4, (0.12, 0.25), (0.3, 1.2), (-0.5, 1.0), (0.1, 0.5), (0.3, 0.6))),
    "Bells":           dict(spec=(0.3, (0.10, 0.20), (0.5, 1.5), (-1.0, 0.5), (0.1, 0.4), (0.3, 0.6))),
    "Strings":         dict(memory=(0.3, (0.2, 0.4), (40, 120), (2, 6)), tune=(0.5, (0.3, 0.8))),
    "Organs":          dict(memory=(0.3, (0.2, 0.4), (40, 100), (2, 5)), tune=(0.4, (0.3, 0.7))),
    "Air & Noise":     dict(paint=(0.4, (0.3, 0.8)), spec=(0.3, (0.12, 0.25), (0.4, 1.5), (-0.5, 1.0), (0.3, 0.8), (0.3, 0.6))),
    "Deep Space":      dict(memory=(0.5, (0.3, 0.6), (90, 240), (5, 15)), spec=(0.4, (0.12, 0.25), (1.5, 3.0), (0.0, 1.0), (0.2, 0.6), (0.4, 0.7))),
    "Glissandi":       dict(spec=(0.4, (0.12, 0.25), (0.5, 1.5), (0.0, 1.0), (0.2, 0.6), (0.3, 0.6))),
    "Pendulums":       dict(spec=(0.3, (0.12, 0.25), (0.3, 1.0), (-0.5, 0.5), (0.0, 0.3), (0.3, 0.6))),
    "Waves":           dict(memory=(0.3, (0.2, 0.5), (60, 150), (3, 10)), paint=(0.4, (0.3, 0.8))),
    "Shepard & Tides": dict(paint=(0.5, (0.4, 0.9))),
    "Shimmer":         dict(spec=(0.5, (0.15, 0.30), (0.3, 1.2), (0.3, 1.0), (0.2, 0.6), (0.3, 0.7))),
    "Dark Drones":     dict(memory=(0.4, (0.3, 0.6), (90, 240), (5, 15))),
    "Microtonal":      dict(memory=(0.3, (0.2, 0.5), (60, 150), (3, 8))),
    "Keys":            dict(tune=(0.3, (0.3, 0.7))),
}


def p9_effects(r, group):
    """The group's memory, self-tuning, painted hall and spectral echo, drawn last."""
    fx = P9_FX.get(group, {})
    if "memory" in fx:
        p, level, life, bloom = fx["memory"]
        if r.rng.random() < p:
            r.set("memory_level", f(r.u(*level), 2))
            r.set("memory_time", f(r.lg(*life), 0))
            r.set("memory_bloom", f(r.lg(*bloom), 1))
            r.set("memory_blur", f(r.u(0.3, 0.8), 2))
            r.set("memory_sink", f(r.u(0.4, 0.9), 2))
    if "tune" in fx:
        p, grav = fx["tune"]
        if r.rng.random() < p:
            r.set("tune_gravity", f(r.u(*grav), 2))
            r.set("tune_anchor", f(r.u(0.05, 0.3), 2))
    if "paint" in fx and "modal_level" in r.p:
        p, amount = fx["paint"]
        if r.rng.random() < p:
            r.set("modal_paint", f(r.u(*amount), 2))
    if "spec" in fx:
        p, level, time, tilt, scatter, fb = fx["spec"]
        if r.rng.random() < p:
            r.set("spec_mix", f(r.u(*level), 3))
            r.set("spec_time", f(r.lg(*time), 3))
            r.set("spec_tilt", f(r.u(*tilt), 2))
            r.set("spec_scatter", f(r.u(*scatter), 2))
            r.set("spec_feedback", f(r.u(*fb), 2))
            r.set("spec_to_far", f(r.u(0.2, 0.7), 2))


def effects(r, group):
    """The group's echoes, room, modal hall and far network, drawn after its recipe."""
    fx = FX[group]
    if "echo" in fx:
        p, mix, time, fb = fx["echo"]
        if r.rng.random() < p:
            tl = r.lg(*time)
            r.set("delay_mix", f(r.u(*mix), 3))
            r.set("delay_time_l", f(tl, 3))
            r.set("delay_time_r", f(min(4.0, tl * r.u(1.2, 1.6)), 3))
            r.set("delay_feedback", f(r.u(*fb), 2))
            r.set("delay_to_far", f(r.u(0.3, 0.8), 2))
    if "echo2" in fx:
        p, mix = fx["echo2"]
        if r.rng.random() < p:
            r.set("delay2_mix", f(r.u(*mix), 3))
            r.set("delay2_time_l", f(r.lg(1.8, 3.2), 3))
            r.set("delay2_time_r", f(r.lg(2.4, 4.0), 3))
    if "room" in fx:
        early, size, near, decay = fx["room"]
        r.set("early_level", f(r.u(*early), 2))
        r.set("early_size", f(r.u(*size), 1))
        r.set("near_mix", f(r.u(*near), 2))
        r.set("near_decay", f(r.u(*decay), 2))
    if "modal" in fx:
        p, level, decay, damp, tune, spread = fx["modal"]
        if r.rng.random() < p:
            r.set("modal_level", f(r.u(*level), 3))
            r.set("modal_decay", f(r.lg(*decay), 1))
            r.set("modal_damp", f(r.u(*damp), 2))
            r.set("modal_tune", f(r.u(*tune), 2))
            r.set("modal_spread", f(r.u(*spread), 1))
            r.set("modal_drift", f(r.u(1.0, 8.0), 1))
    if "far" in fx:
        diffuse, mode = fx["far"]
        r.set("far_diffuse", f(r.u(*diffuse), 2))
        r.set("far_mode", r.rng.randint(*mode))


# ---- Phase 10 (12.10.2026): the living landscape, the sync, the flock, the ripple, the melt, the
# reservoir, and matrix rows from the new sources.

# Rows from the new sources, by kind: (source, target, depth range). Depths are in the target's
# normalised range; a unipolar source (Lenia, what is heard, the piece's) only adds.
POOLS = {
    "chaos": [("lorenz_x", "cloud_width", (0.08, 0.2)), ("lorenz_z", "tilt", (0.04, 0.1)), ("rossler_x", "drift", (0.1, 0.25)),
              ("rossler_y", "shimmer", (0.1, 0.25)), ("lorenz_y", "presence", (0.05, 0.12))],
    "kura": [("kura1", "cloud_width", (0.06, 0.15)), ("kura2", "shimmer", (0.1, 0.25)), ("kura3", "air", (0.1, 0.25)),
             ("kura4", "brightness", (0.06, 0.15))],
    "lenia": [("lenia1", "shimmer", (0.15, 0.35)), ("lenia2", "air", (0.15, 0.35)), ("lenia3", "presence", (0.1, 0.2)),
              ("lenia4", "cloud_width", (0.1, 0.25))],
    "heard": [("centroid", "brightness", (-0.25, -0.1)), ("loudness", "depth", (0.1, 0.25)), ("flux", "shimmer", (0.2, 0.4)),
              ("roughness", "tune_gravity", (0.3, 0.6))],
    "reservoir": [("reservoir1", "brightness", (0.08, 0.2)), ("reservoir2", "cloud_width", (0.1, 0.25)),
                  ("reservoir3", "air_center", (0.1, 0.25)), ("reservoir4", "tilt", (0.04, 0.1))],
    "piece": [("beat", "cloud_width", (0.06, 0.15)), ("cascade", "shimmer", (0.15, 0.3)), ("root_age", "depth", (0.1, 0.25)),
              ("random_note", "drift", (0.1, 0.25)), ("note", "tilt", (-0.1, -0.04))],
}
VIAS = ["root_age", "lenia2", "loudness", "kura3"]   # a via that is never 0 for long (no macro: they rest at 0)


def rows_from(r, pools, count, via_p=0.3):
    """Up to `count` rows from the pools, one per source, some through a via source."""
    used = {row.split(">")[0] for row in r.rows}
    for _ in range(count):
        src, target, (lo, hi) = r.pick(*POOLS[r.pick(*pools)])
        if src in used:
            continue
        used.add(src)
        via = r.pick(*VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


def set_life(r, mode, depth, rate, character, zoom):
    """The living landscape: 1 Lenia, 2 Turing."""
    r.set("life_mode", mode)
    r.set("life_depth", f(r.u(*depth), 2))
    r.set("life_rate", f(r.u(*rate), 2))
    r.set("life_character", f(r.u(*character), 2))
    r.set("life_zoom", f(r.u(*zoom), 2))


def set_sync(r, depth, coupling, rate, spread):
    """The partials falling into step."""
    r.set("sync_depth", f(r.u(*depth), 2))
    r.set("sync_coupling", f(r.u(*coupling), 2))
    r.set("sync_rate", f(r.lg(*rate), 3))
    r.set("sync_spread", f(r.u(*spread), 2))


def set_ripple(r, depth, speed, decay):
    """The wave along the spectrum, struck by every note."""
    r.set("ripple_depth", f(r.u(*depth), 2))
    r.set("ripple_speed", f(r.lg(*speed), 3))
    r.set("ripple_decay", f(r.lg(*decay), 2))


def set_melt(r, mix, time, spread):
    """The spectrum held and melting."""
    r.set("melt_mix", f(r.u(*mix), 3))
    r.set("melt_time", f(r.lg(*time), 2))
    r.set("melt_spread", f(r.u(*spread), 2))
    r.set("melt_to_far", f(r.u(0.2, 0.6), 2))


def set_flock(r, strength, wander, spring):
    """The clouds as flocks (the field's fourth mode)."""
    r.set("field_mode", 4)
    r.set("field_strength", f(r.u(*strength), 2))
    r.set("field_rate", f(r.lg(*wander), 3))
    r.set("field_spring", f(r.u(*spring), 2))


def set_reservoir(r, chaos, memory, inp):
    """The reservoir's character (it runs only where a row reads it)."""
    r.set("reservoir_chaos", f(r.u(*chaos), 2))
    r.set("reservoir_memory", f(r.lg(*memory), 2))
    r.set("reservoir_input", f(r.u(*inp), 2))


# Phase 10 in the first sixteen groups: life = (p, modes, depth, rate, character, zoom); sync = (p,
# depth, coupling, rate Hz, spread); ripple = (p, depth, speed oct/s, decay s); melt = (p, mix, time
# s, spread oct); flock = (p, strength, wander, spring), only where no field was drawn; rows = (p,
# pools, count).
P10_FX = {
    "Sleep Concert":   dict(life=(0.3, (1,), (0.3, 0.6), (0.05, 0.3), (0.1, 0.5), (0.5, 1.0)),
                            melt=(0.4, (0.2, 0.4), (15, 40), (0.2, 0.6)), rows=(0.6, ["chaos", "kura", "lenia"], 1)),
    "Choirs":          dict(sync=(0.3, (0.2, 0.5), (0.4, 0.8), (0.2, 1.0), (0.2, 0.5)),
                            melt=(0.3, (0.15, 0.35), (8, 25), (0.2, 0.6)), rows=(0.5, ["heard", "kura"], 1)),
    "Glass":           dict(ripple=(0.5, (0.4, 0.8), (0.5, 2.5), (3, 12)), rows=(0.4, ["heard", "chaos"], 1)),
    "Bells":           dict(ripple=(0.5, (0.4, 0.8), (0.3, 1.5), (4, 15)), melt=(0.3, (0.2, 0.4), (10, 30), (0.3, 0.9)),
                            rows=(0.4, ["kura", "piece"], 1)),
    "Strings":         dict(sync=(0.3, (0.2, 0.4), (0.3, 0.7), (0.2, 0.8), (0.2, 0.5)), flock=(0.3, (0.4, 0.8), (0.05, 0.3), (0.1, 0.4)),
                            rows=(0.5, ["kura", "chaos"], 1)),
    "Organs":          dict(sync=(0.4, (0.15, 0.35), (0.6, 1.0), (4.0, 6.0), (0.05, 0.2)), rows=(0.4, ["heard", "piece"], 1)),
    "Air & Noise":     dict(life=(0.4, (2,), (0.4, 0.7), (0.2, 0.6), (0.0, 1.0), (0.3, 1.0)),
                            melt=(0.4, (0.2, 0.5), (6, 20), (0.8, 1.5)), rows=(0.6, ["reservoir", "lenia"], 1)),
    "Deep Space":      dict(life=(0.3, (1,), (0.3, 0.6), (0.05, 0.2), (0.1, 0.5), (0.5, 1.0)),
                            melt=(0.5, (0.3, 0.6), (20, 60), (0.3, 1.0)), rows=(0.7, ["chaos", "reservoir"], 2)),
    "Glissandi":       dict(flock=(0.3, (0.5, 0.9), (0.1, 0.4), (0.1, 0.3)), ripple=(0.3, (0.3, 0.6), (0.5, 2.0), (4, 12)),
                            rows=(0.4, ["chaos"], 1)),
    "Pendulums":       dict(sync=(0.6, (0.4, 0.8), (0.5, 1.0), (0.3, 1.5), (0.1, 0.4)), rows=(0.4, ["kura"], 1)),
    "Waves":           dict(ripple=(0.6, (0.4, 0.8), (0.3, 1.2), (6, 20)), life=(0.2, (2,), (0.3, 0.6), (0.1, 0.4), (0.2, 0.8), (0.4, 1.0)),
                            rows=(0.4, ["chaos", "kura"], 1)),
    "Shepard & Tides": dict(melt=(0.3, (0.2, 0.4), (10, 30), (0.3, 0.8)), rows=(0.5, ["kura", "piece"], 1)),
    "Shimmer":         dict(sync=(0.3, (0.2, 0.4), (0.4, 0.8), (2.0, 5.0), (0.2, 0.6)),
                            life=(0.3, (2,), (0.3, 0.6), (0.3, 0.8), (0.0, 1.0), (0.3, 1.0)), rows=(0.5, ["heard", "lenia"], 1)),
    "Dark Drones":     dict(melt=(0.5, (0.3, 0.6), (20, 60), (0.2, 0.8)), life=(0.3, (1,), (0.3, 0.6), (0.05, 0.2), (0.1, 0.5), (0.5, 1.0)),
                            rows=(0.6, ["reservoir", "chaos"], 1)),
    "Microtonal":      dict(sync=(0.3, (0.2, 0.5), (0.4, 0.8), (0.3, 2.0), (0.1, 0.4)), rows=(0.6, ["piece"], 1)),
    "Keys":            dict(ripple=(0.6, (0.4, 0.8), (0.5, 2.5), (3, 12)), melt=(0.3, (0.15, 0.35), (6, 20), (0.2, 0.6)),
                            rows=(0.5, ["heard", "piece"], 1)),
}


def p10_effects(r, group):
    """Phase 10 in one of the first sixteen groups, drawn after everything else."""
    fx = P10_FX.get(group, {})
    if "life" in fx:
        p, modes, *ranges = fx["life"]
        if r.rng.random() < p:
            set_life(r, r.pick(*modes), *ranges)
    if "sync" in fx:
        p, *ranges = fx["sync"]
        if r.rng.random() < p:
            set_sync(r, *ranges)
    if "ripple" in fx:
        p, *ranges = fx["ripple"]
        if r.rng.random() < p:
            set_ripple(r, *ranges)
    if "melt" in fx:
        p, *ranges = fx["melt"]
        if r.rng.random() < p:
            set_melt(r, *ranges)
    if "flock" in fx:
        p, *ranges = fx["flock"]
        if r.rng.random() < p and "field_mode" not in r.p:
            set_flock(r, *ranges)
    if "rows" in fx:
        p, pools, count = fx["rows"]
        if r.rng.random() < p:
            rows_from(r, pools, count)
            if any(row.startswith("reservoir") for row in r.rows):
                set_reservoir(r, (0.85, 1.2), (2, 10), (0.5, 1.2))


# ---- The living systems: sixteen groups, each from one of the first sixteen's sounds.

BASE = dict(zip(GROUPS[:16], RECIPES))


def based(r, *bases):
    """A new group's sound: one of the first sixteen groups' recipes with all its effects."""
    group = r.pick(*bases)
    BASE[group](r)
    effects(r, group)
    motion_effects(r, group)
    p9_effects(r, group)
    return group


ALL = tuple(GROUPS[:16])


def n_living(r):
    based(r, "Sleep Concert", "Choirs", "Strings", "Deep Space", "Shimmer", "Shepard & Tides")
    set_life(r, 1, (0.45, 0.85), (0.08, 0.5), (0.1, 0.6), (0.4, 1.0))
    r.set("lenia_rate", f(r.lg(1, 8), 2))
    rows_from(r, ["lenia"], 2)
    rows_from(r, ["kura"], 1)


def n_turing(r):
    based(r, "Glass", "Air & Noise", "Shimmer", "Waves", "Bells", "Choirs")
    set_life(r, 2, (0.45, 0.85), (0.15, 0.7), (0.0, 1.0), (0.3, 1.0))
    rows_from(r, ["lenia", "heard"], 2)


def n_sync(r):
    based(r, "Choirs", "Strings", "Organs", "Sleep Concert", "Pendulums", "Glass")
    set_sync(r, (0.45, 0.9), (0.5, 1.0), (0.2, 3.0), (0.1, 0.5))
    r.row("kura1", "sync_depth", round(r.u(0.1, 0.25), 3))
    rows_from(r, ["kura"], 1)


def n_flock(r):
    based(r, "Glissandi", "Waves", "Strings", "Air & Noise", "Shimmer", "Choirs")
    set_flock(r, (0.5, 1.0), (0.08, 0.6), (0.1, 0.4))
    rows_from(r, ["chaos"], 2)


def n_ripple(r):
    based(r, "Keys", "Bells", "Glass", "Pendulums", "Waves", "Strings")
    set_ripple(r, (0.5, 1.0), (0.3, 2.5), (3, 20))
    if r.p.get("brain_on") != 0:   # the conductor changes notes often: every change strikes the string
        r.set("auto_rate", f(r.lg(8, 30), 1))
    rows_from(r, ["heard", "piece"], 1)


def n_melt(r):
    based(r, "Sleep Concert", "Deep Space", "Dark Drones", "Choirs", "Bells", "Strings")
    set_melt(r, (0.4, 0.8), (10, 50), (0.3, 1.5))
    if r.rng.random() < 0.4:
        r.row("lorenz_x", "melt_spread", round(r.u(0.1, 0.25), 3))
    rows_from(r, ["chaos", "kura"], 1)


def n_cascade(r):
    based(r, "Glass", "Bells", "Shimmer", "Keys", "Pendulums", "Microtonal")
    r.set("spec_mix", f(r.u(0.2, 0.4), 3))
    r.set("spec_time", f(r.lg(0.3, 2.5), 3))
    r.set("spec_tilt", f(r.u(-1, 1), 2))
    r.set("spec_scatter", f(r.u(0.3, 0.9), 2))
    r.set("spec_feedback", f(r.u(0.5, 0.85), 2))
    r.set("spec_damp", f(r.u(0.2, 0.6), 2))
    r.set("spec_to_far", f(r.u(0.2, 0.6), 2))
    if r.rng.random() < 0.4:
        set_melt(r, (0.15, 0.3), (5, 15), (0.2, 0.6))
    rows_from(r, ["piece", "heard"], 1)


def n_halls(r):
    based(r, "Bells", "Organs", "Choirs", "Dark Drones", "Microtonal", "Glass")
    r.set("modal_level", f(r.u(0.3, 0.5), 3))
    r.set("modal_decay", f(r.lg(20, 60), 1))
    r.set("modal_damp", f(r.u(0.2, 0.5), 2))
    r.set("modal_tune", f(r.u(0.5, 1.0), 2))
    r.set("modal_spread", f(r.u(2, 10), 1))
    r.set("modal_breath", f(r.u(0.3, 0.9), 2))
    r.set("modal_paint", f(r.u(0.4, 1.0), 2))
    if r.rng.random() < 0.5:
        r.row("kura2", "modal_level", round(r.u(0.05, 0.15), 3))
    rows_from(r, ["kura", "lenia"], 1)


def n_ghosts(r):
    based(r, "Sleep Concert", "Strings", "Keys", "Choirs", "Deep Space", "Organs")
    r.set("memory_level", f(r.u(0.4, 0.7), 2))
    r.set("memory_time", f(r.lg(90, 300), 0))
    r.set("memory_bloom", f(r.lg(4, 15), 1))
    r.set("memory_blur", f(r.u(0.5, 1.0), 2))
    r.set("memory_sink", f(r.u(0.4, 0.9), 2))
    r.set("tune_gravity", f(r.u(0.2, 0.6), 2))
    r.row("root_age", "memory_level", round(r.u(0.1, 0.25), 3))
    rows_from(r, ["piece"], 1)


def n_attractors(r):
    based(r, *ALL)
    r.set("chaos_period", f(r.lg(20, 200), 1))
    rows_from(r, ["chaos"], 3)


def n_reservoir(r):
    based(r, *ALL)
    set_reservoir(r, (0.85, 1.25), (1, 15), (0.5, 1.5))
    rows_from(r, ["reservoir"], 3, via_p=0.2)
    if not any(row.startswith("reservoir") for row in r.rows):   # the pool's draws may all have been taken
        r.row("reservoir1", "brightness", round(r.u(0.08, 0.2), 3))


def n_listening(r):
    based(r, *ALL)
    rows_from(r, ["heard"], 3, via_p=0.15)


def n_gravity(r):
    based(r, "Microtonal", "Glass", "Organs", "Shimmer", "Choirs", "Bells")
    r.set("field_mode", r.pick(1, 2, 3))
    r.set("field_strength", f(r.u(0.5, 0.9), 2))
    r.set("field_radius", f(r.u(30, 300), 0))
    r.set("field_spring", f(r.u(0.1, 0.5), 2))
    r.set("field_rate", f(r.lg(0.02, 0.2), 3))
    r.set("field_count", r.rng.randint(2, 6))
    r.set("tune_gravity", f(r.u(0.3, 0.8), 2))
    if r.rng.random() < 0.5:
        r.set("dispersion", f(r.u(0.2, 0.8), 2))
    rows_from(r, ["chaos", "kura"], 1)


def n_smear(r):
    based(r, "Glass", "Bells", "Keys", "Air & Noise", "Glissandi", "Shimmer")
    r.set("dispersion", f(r.u(0.5, 1.5) * (1 if r.rng.random() < 0.7 else -1), 2))
    set_melt(r, (0.25, 0.5), (4, 15), (0.8, 2.0))
    rows_from(r, ["heard"], 1)


def n_lattice(r):
    based(r, "Microtonal", "Organs", "Glass", "Strings", "Choirs")
    r.set("scale", r.pick(SCALE["JI Major"], SCALE["JI Minor"], SCALE["JI 7-limit"], SCALE["JI Pentatonic"], SCALE["Otonality"]))
    r.set("purity", f(r.u(0.5, 0.9), 2))   # not quite pure: the beats are what this group plays with
    set_sync(r, (0.2, 0.45), (0.6, 1.0), (2.0, 6.0), (0.05, 0.25))
    rows_from(r, ["piece"], 2)
    if not any(row.startswith("beat") for row in r.rows):
        r.row("beat", "cloud_width", round(r.u(0.06, 0.15), 3))


def n_night(r):
    based(r, "Sleep Concert", "Deep Space", "Shepard & Tides", "Choirs", "Dark Drones")
    if r.rng.random() < 0.6:
        set_life(r, 1, (0.3, 0.6), (0.05, 0.25), (0.1, 0.5), (0.5, 1.0))
    set_melt(r, (0.2, 0.45), (15, 45), (0.2, 0.7))
    r.set("memory_level", f(r.u(0.2, 0.45), 2))
    r.set("memory_time", f(r.lg(60, 200), 0))
    rows_from(r, ["kura", "lenia", "chaos"], 2)


RECIPES = RECIPES + [n_living, n_turing, n_sync, n_flock, n_ripple, n_melt, n_cascade, n_halls,
                     n_ghosts, n_attractors, n_reservoir, n_listening, n_gravity, n_smear, n_lattice, n_night]


# ---- The sleep concerts: sixteen groups made for the night.

def num(r, key, default):
    """A parameter as the preset has it so far (its default when it names none)."""
    return float(r.p[key]) if key in r.p else default


def sleepy(r, attack=(6, 25), release=(15, 45)):
    """What every sleep concert keeps: slow in and out, darker, a slow conductor low down, nothing sudden."""
    if num(r, "attack", 2.0) < attack[0]:
        r.set("attack", f(r.lg(*attack), 3))
    if num(r, "release", 4.0) < release[0]:
        r.set("release", f(r.lg(*release), 3))
    r.set("sustain", f(r.u(0.85, 1.0), 3))
    if num(r, "brightness", 1.0) > 0.6:
        r.set("brightness", f(r.u(0.3, 0.6), 2))
    if num(r, "tilt", 1.2) < 1.4:
        r.set("tilt", f(r.u(1.4, 2.0), 2))
    if num(r, "shimmer", 0.4) > 0.5:
        r.set("shimmer", f(r.u(0.2, 0.5), 2))
    if num(r, "shimmer_rate", 0.15) > 0.3:
        r.set("shimmer_rate", f(r.lg(0.03, 0.2), 3))
    if num(r, "presence", 0.0) > 2.0:
        r.set("presence", f(r.u(0.0, 2.0), 1))
    if num(r, "motion_rate", 1.0) > 0.6:
        r.set("motion_rate", f(r.lg(0.1, 0.5), 3))
    # The conductor: on, in chords, slow, few voices, low.
    r.set("brain_on", 1)
    r.set("auto_mode", 1)
    r.set("auto_rate", f(r.lg(90, 300), 1))
    r.set("brain_rate", f(r.lg(30, 90), 1))
    r.set("brain_density", max(4, r.rng.randint(3, 5)))
    r.set("brain_low", r.rng.randint(31, 40))
    r.set("brain_high", r.rng.randint(62, 74))
    # Nothing sudden: soft echoes, slow low ripples, slow sync.
    if "delay_feedback" in r.p:
        r.set("delay_feedback", f(min(num(r, "delay_feedback", 0.4), 0.5), 2))
    if "delay_mix" in r.p:
        r.set("delay_mix", f(min(num(r, "delay_mix", 0.0), 0.15), 3))
    if "spec_mix" in r.p:
        r.set("spec_mix", f(min(num(r, "spec_mix", 0.0), 0.2), 3))
    if "ripple_depth" in r.p:
        r.set("ripple_depth", f(min(num(r, "ripple_depth", 0.0), 0.4), 2))
        r.set("ripple_speed", f(r.lg(0.1, 0.4), 3))
        r.set("ripple_decay", f(r.lg(12, 30), 2))
    if num(r, "sync_rate", 0.5) > 1.0:
        r.set("sync_rate", f(r.lg(0.05, 0.3), 3))


def setup(r, kind):
    """A kind of sleep modulation's source, set once per preset."""
    done = r.p.setdefault("_sleep", set())
    if kind in done:
        return
    done.add(kind)
    if kind == "breath":    # LFO 4: a breath, five to seven a minute
        r.set("lfo4_shape", LFO["Sine"])
        r.set("lfo4_rate", f(r.u(0.08, 0.12), 4))
    elif kind == "tide":    # LFO 3: a tide, one every two to eight minutes
        r.set("lfo3_shape", r.pick(LFO["Sine"], LFO["Triangle"]))
        r.set("lfo3_rate", f(r.lg(0.002, 0.008), 4))
    elif kind == "wander":  # LFO 2: a smooth random wander
        r.set("lfo2_shape", LFO["Random"])
        r.set("lfo2_rate", f(r.lg(0.01, 0.04), 4))
    elif kind == "chaos":   # the attractors over ten to thirty minutes
        r.set("chaos_period", f(r.lg(600, 1800), 0))
    elif kind == "kura":    # the oscillators well in step
        r.set("coherence", f(r.u(0.5, 0.9), 2))
        r.set("coherence_rate", f(r.u(0.3, 0.7), 2))
    elif kind == "lenia":   # the field slow
        r.set("lenia_rate", f(r.lg(0.5, 2.0), 2))
    elif kind == "reservoir":
        set_reservoir(r, (0.9, 1.05), (10, 30), (0.3, 0.8))


# Sleep modulations, by kind: (source, target, depth range). Slow and smooth only.
SLEEP_POOLS = {
    "breath": [("lfo4", "brightness", (0.03, 0.07)), ("lfo4", "cloud_width", (0.04, 0.1)), ("lfo4", "air", (0.05, 0.12)),
               ("lfo4", "presence", (0.05, 0.1)), ("lfo4", "depth", (0.03, 0.06))],
    "tide": [("lfo3", "depth", (0.08, 0.18)), ("lfo3", "far_level", (0.06, 0.14)), ("lfo3", "tilt", (0.03, 0.07)),
             ("lfo3", "cloud_width", (0.06, 0.14))],
    "wander": [("lfo2", "drift", (0.1, 0.25)), ("lfo2", "shimmer", (0.08, 0.2)), ("lfo2", "motion_depth", (0.08, 0.2)),
               ("lfo2", "air_center", (0.1, 0.2))],
    "chaos": [("lorenz_x", "cloud_width", (0.06, 0.15)), ("lorenz_z", "tilt", (0.03, 0.07)), ("rossler_x", "drift", (0.1, 0.2)),
              ("rossler_y", "shimmer", (0.08, 0.2)), ("lorenz_y", "depth", (0.05, 0.12))],
    "kura": [("kura1", "cloud_width", (0.05, 0.12)), ("kura2", "shimmer", (0.08, 0.2)), ("kura3", "air", (0.08, 0.2)),
             ("kura4", "brightness", (0.04, 0.1))],
    "lenia": [("lenia1", "shimmer", (0.1, 0.25)), ("lenia2", "air", (0.1, 0.25)), ("lenia3", "presence", (0.08, 0.15)),
              ("lenia4", "cloud_width", (0.08, 0.2))],
    "night": [("root_age", "brightness", (-0.2, -0.08)), ("root_age", "depth", (0.1, 0.25)), ("root_age", "far_level", (0.08, 0.2)),
              ("root_age", "memory_level", (0.1, 0.25)), ("root_age", "melt_mix", (0.1, 0.25))],
    "calm": [("loudness", "brightness", (-0.2, -0.08)), ("flux", "shimmer", (-0.2, -0.08)), ("roughness", "tune_gravity", (0.3, 0.6)),
             ("loudness", "depth", (0.08, 0.2))],
    "reservoir": [("reservoir1", "brightness", (0.05, 0.12)), ("reservoir2", "cloud_width", (0.08, 0.18)),
                  ("reservoir3", "air_center", (0.08, 0.2)), ("reservoir4", "tilt", (0.03, 0.07))],
}
SLEEP_VIAS = ["root_age", "lenia2", "kura3"]


def sleep_rows(r, kinds, count, via_p=0.25):
    """Up to `count` sleep modulations from the kinds: each a source and a target not taken yet, some through a via."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        kind = r.pick(*kinds)
        src, target, (lo, hi) = r.pick(*SLEEP_POOLS[kind])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        setup(r, kind)
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


CALM = ("Sleep Concert", "Choirs", "Strings", "Deep Space", "Dark Drones", "Shepard & Tides", "Organs", "Air & Noise")


def s_lullaby(r):
    based(r, "Sleep Concert", "Strings", "Choirs", "Organs", "Bells")
    sleepy(r)
    r.set("scale", r.pick(SCALE["JI Major"], SCALE["JI Pentatonic"], SCALE["Otonality"]))
    r.set("purity", 1)
    r.set("motion", MOTION["Breathe"])
    r.set("motion_depth", f(r.u(0.3, 0.6), 2))
    sleep_rows(r, ["breath", "kura", "night"], 4)


def s_breath(r):
    based(r, "Sleep Concert", "Choirs", "Strings", "Air & Noise", "Organs")
    sleepy(r)
    rate = r.u(0.08, 0.12)   # one breath, five to seven a minute: the room, the harmonics' pulse and LFO 4 share it
    r.p.setdefault("_sleep", set()).add("breath")
    r.set("lfo4_shape", LFO["Sine"])
    r.set("lfo4_rate", f(rate, 4))
    r.set("breath", f(r.u(0.3, 0.6), 2))
    r.set("breath_rate", f(rate, 4))
    set_sync(r, (0.3, 0.5), (0.7, 1.0), (rate, rate), (0.05, 0.15))
    r.row("lfo4", "brightness", round(r.u(0.04, 0.08), 3))
    r.row("lfo4", "cloud_width", round(r.u(0.05, 0.12), 3))
    sleep_rows(r, ["night", "calm"], 2)


def s_deep(r):
    based(r, "Dark Drones", "Deep Space", "Sleep Concert")
    sleepy(r, attack=(12, 30), release=(25, 60))
    r.set("filter_model", FILTER["LP 24"])
    r.set("cutoff", f(r.lg(150, 500), 0))
    r.set("tilt", f(r.u(2.0, 2.6), 2))
    r.set("brightness", f(r.u(0.2, 0.4), 2))
    r.set("auto_rate", f(r.lg(180, 420), 1))
    r.set("brain_density", max(4, r.rng.randint(2, 4)))
    r.set("brain_high", r.rng.randint(55, 64))
    sleep_rows(r, ["tide", "night", "chaos"], 4)


def s_dream(r):
    based(r, *CALM)
    sleepy(r)
    if r.rng.random() < 0.5:
        r.set("field_mode", 2)   # Swarm, wandering slowly
        r.set("field_strength", f(r.u(0.3, 0.6), 2))
        r.set("field_radius", f(r.u(100, 300), 0))
        r.set("field_spring", f(r.u(0.2, 0.5), 2))
        r.set("field_rate", f(r.lg(0.005, 0.02), 3))
    if r.rng.random() < 0.4:
        set_melt(r, (0.15, 0.35), (10, 30), (0.2, 0.6))
    sleep_rows(r, ["chaos"], 3)
    sleep_rows(r, ["wander"], 1)


def s_moon(r):
    based(r, "Shimmer", "Glass", "Choirs", "Sleep Concert")
    sleepy(r)
    r.set("shimmer", f(r.u(0.3, 0.5), 2))
    r.set("shimmer_rate", f(r.lg(0.03, 0.12), 3))
    if r.rng.random() < 0.5:
        set_sync(r, (0.15, 0.3), (0.5, 0.8), (0.05, 0.2), (0.2, 0.5))
    sleep_rows(r, ["kura", "breath"], 4)


def s_rain(r):
    based(r, "Air & Noise", "Sleep Concert", "Choirs")
    sleepy(r)
    r.set("air", f(r.u(0.5, 0.9), 2))
    r.set("air_jitter", f(r.lg(6, 20), 2))
    r.set("air_center", f(r.u(2, 5), 2))
    r.set("air_width", f(r.u(1200, 2400), 0))
    if r.rng.random() < 0.5:
        set_life(r, 2, (0.3, 0.5), (0.1, 0.3), (0.0, 1.0), (0.4, 1.0))
    if r.rng.random() < 0.5:
        set_melt(r, (0.2, 0.4), (8, 25), (0.6, 1.4))
    sleep_rows(r, ["lenia", "wander", "night"], 4)


def s_ocean(r):
    based(r, "Waves", "Shepard & Tides", "Sleep Concert")
    sleepy(r)
    r.set("motion", MOTION["Wave"])
    r.set("motion_rate", f(r.lg(0.1, 0.3), 3))
    r.set("motion_depth", f(r.u(0.4, 0.8), 2))
    r.set("tide", f(r.u(5, 15), 1))
    r.set("tide_period", f(r.u(2, 8), 1))
    if r.rng.random() < 0.5:
        set_ripple(r, (0.2, 0.4), (0.1, 0.3), (15, 30))
    sleep_rows(r, ["breath", "tide"], 4)


def s_cradle(r):
    based(r, "Pendulums", "Sleep Concert", "Strings")
    sleepy(r)
    r.set("motion", MOTION["Pendulum"])
    r.set("motion_rate", f(r.lg(0.1, 0.25), 3))
    r.set("motion_depth", f(r.u(0.4, 0.7), 2))
    set_sync(r, (0.2, 0.4), (0.6, 0.9), (0.1, 0.2), (0.1, 0.3))
    sleep_rows(r, ["kura", "breath", "night"], 4)


def s_star(r):
    based(r, "Deep Space", "Glass", "Bells", "Sleep Concert")
    sleepy(r)
    r.set("brain_density", max(4, r.rng.randint(2, 3)))
    set_melt(r, (0.35, 0.7), (20, 60), (0.2, 0.8))
    sleep_rows(r, ["chaos", "tide", "night"], 4)


def s_hypna(r):
    based(r, *CALM)
    sleepy(r)
    if r.rng.random() < 0.6:
        set_life(r, 1, (0.3, 0.6), (0.05, 0.2), (0.1, 0.5), (0.5, 1.0))
    if r.rng.random() < 0.5:
        set_melt(r, (0.2, 0.4), (10, 30), (0.3, 0.9))
    sleep_rows(r, ["reservoir"], 3, via_p=0.4)
    sleep_rows(r, ["lenia"], 1)
    if not any(row.startswith("reservoir") for row in r.rows):
        setup(r, "reservoir")
        r.row("reservoir1", "brightness", round(r.u(0.05, 0.12), 3))


def s_choirs(r):
    based(r, "Choirs")
    sleepy(r)
    r.set("lfo2_rate", f(r.lg(0.004, 0.02), 4))   # the vowel turns slowly
    if r.rng.random() < 0.5:
        r.set("memory_level", f(r.u(0.3, 0.55), 2))
        r.set("memory_time", f(r.lg(90, 240), 0))
    sleep_rows(r, ["kura", "breath", "night"], 3)


def s_warm(r):
    based(r, "Organs", "Strings", "Dark Drones", "Sleep Concert")
    sleepy(r)
    r.set("brain_density", max(4, r.rng.randint(2, 3)))
    r.set("brain2_on", 1)
    r.set("brain2_interval", -12)
    r.set("brain2_depth", f(r.u(0.6, 0.9), 2))
    set_sync(r, (0.2, 0.4), (0.6, 1.0), (0.05, 0.15), (0.1, 0.3))
    sleep_rows(r, ["calm", "tide"], 4)


def s_snow(r):
    based(r, "Glass", "Bells", "Shimmer")
    sleepy(r, attack=(2, 8))
    set_melt(r, (0.3, 0.6), (10, 30), (0.3, 1.0))
    if r.rng.random() < 0.5:
        set_ripple(r, (0.15, 0.3), (0.1, 0.3), (10, 25))
    sleep_rows(r, ["lenia", "kura", "calm"], 4)


def s_forest(r):
    based(r, "Air & Noise", "Choirs", "Strings", "Sleep Concert")
    sleepy(r)
    set_life(r, r.pick(1, 2), (0.4, 0.7), (0.05, 0.3), (0.1, 0.8), (0.4, 1.0))
    r.set("air", f(r.u(0.2, 0.5), 2))
    sleep_rows(r, ["lenia", "wander", "chaos"], 4)


def s_tides(r):
    based(r, "Shepard & Tides", "Waves", "Glissandi")
    sleepy(r)
    r.set("motion", MOTION["Aurora"])
    r.set("landscape", LAND["Tides"])
    r.set("motion_rate", f(r.lg(0.1, 0.4), 3))
    r.set("tide", f(r.u(8, 20), 1))
    r.set("tide_period", f(r.u(3, 12), 1))
    sleep_rows(r, ["tide", "night"], 4)


def s_afterglow(r):
    based(r, "Sleep Concert", "Strings", "Choirs", "Keys", "Organs")
    sleepy(r)
    r.set("memory_level", f(r.u(0.4, 0.7), 2))
    r.set("memory_time", f(r.lg(120, 300), 0))
    r.set("memory_bloom", f(r.lg(5, 15), 1))
    r.set("memory_blur", f(r.u(0.5, 1.0), 2))
    r.set("memory_sink", f(r.u(0.5, 0.9), 2))
    if r.rng.random() < 0.5:
        set_melt(r, (0.2, 0.4), (15, 40), (0.2, 0.6))
    sleep_rows(r, ["night", "calm", "kura"], 4)


RECIPES = RECIPES + [s_lullaby, s_breath, s_deep, s_dream, s_moon, s_rain, s_ocean, s_cradle,
                     s_star, s_hypna, s_choirs, s_warm, s_snow, s_forest, s_tides, s_afterglow]


# ---- Phase 13 (13.10.2026): the animated pictures, the spectral comb, Stretch and Shift.

PIC = {"Kaleidoscope": 3, "Tunnel": 4, "Spiral": 5, "Flow": 6, "Feedback": 7, "Rain": 8, "Starfield": 9, "Moire": 10}


def set_picture(r, mode, depth=(0.5, 0.85), rate=(0.1, 0.5), turn=(0.2, 1.5), sides=(3, 12), character=(0.0, 0.6)):
    """An animated picture in the living landscape (over the preset's landscape)."""
    r.set("life_mode", PIC[mode])
    r.set("life_depth", f(r.u(*depth), 2))
    r.set("life_rate", f(r.u(*rate), 2))
    r.set("life_turn", f(r.u(*turn) * r.pick(1, -1), 2))
    r.set("life_sides", r.rng.randint(*sides))
    r.set("life_character", f(r.u(*character), 2))
    r.set("life_zoom", f(r.u(0.6, 1.0), 2))


def set_comb(r, depth=(0.3, 0.7), density=(1, 4), sweep=(0.02, 0.2), stereo=(0.2, 0.8), direction=None):
    """The spectral comb (a sweep up or down, or the given direction)."""
    r.set("comb_depth", f(r.u(*depth), 2))
    r.set("comb_density", f(r.lg(*density), 2))
    r.set("comb_sweep", f(r.lg(*sweep) * (direction if direction else r.pick(1, -1)), 3))
    r.set("comb_stereo", f(r.u(*stereo), 2))


# What the first forty-eight groups take, drawn last: comb = (p, depth, density, sweep, stereo);
# stretch = (p, cents an octave); shift = (p, Hz, either way); picture = (p, modes, depth, rate, turn).
SLOW_PIC = ((0.3, 0.6), (0.03, 0.15), (0.05, 0.3))   # the sleep concerts' pictures: depth, rate, turn
SLOW_COMB = ((0.2, 0.5), (0.5, 2), (0.01, 0.04), (0.2, 0.6))
P13_FX = {
    "Sleep Concert":   dict(picture=(0.15, ["Kaleidoscope", "Spiral", "Flow"], (0.3, 0.5), (0.05, 0.2), (0.1, 0.3))),
    "Choirs":          dict(comb=(0.2, (0.3, 0.6), (1, 3), (0.02, 0.1), (0.3, 0.7))),
    "Glass":           dict(comb=(0.3, (0.4, 0.8), (2, 6), (0.05, 0.3), (0.3, 0.8)), stretch=(0.3, (1180, 1240)), shift=(0.15, (3, 25))),
    "Bells":           dict(stretch=(0.4, (1170, 1250)), shift=(0.2, (2, 20))),
    "Strings":         dict(comb=(0.15, (0.3, 0.5), (1, 2), (0.02, 0.08), (0.2, 0.6))),
    "Organs":          dict(comb=(0.2, (0.3, 0.6), (2, 4), (0.03, 0.1), (0.3, 0.8))),
    "Air & Noise":     dict(comb=(0.3, (0.5, 0.9), (1, 4), (0.05, 0.3), (0.3, 0.8)), picture=(0.2, ["Flow", "Rain"], (0.4, 0.7), (0.1, 0.4), (0.2, 1.0))),
    "Deep Space":      dict(picture=(0.25, ["Starfield", "Spiral", "Tunnel"], (0.3, 0.6), (0.05, 0.25), (0.1, 0.5)), shift=(0.1, (1, 8))),
    "Glissandi":       dict(comb=(0.2, (0.3, 0.6), (1, 3), (0.05, 0.2), (0.3, 0.7)), picture=(0.15, ["Spiral", "Tunnel"], (0.4, 0.7), (0.1, 0.4), (0.2, 1.0))),
    "Pendulums":       dict(picture=(0.15, ["Moire"], (0.4, 0.7), (0.1, 0.3), (0.2, 0.8))),
    "Waves":           dict(picture=(0.2, ["Rain", "Flow"], (0.4, 0.7), (0.1, 0.3), (0.1, 0.5)), comb=(0.15, (0.3, 0.6), (1, 2), (0.02, 0.1), (0.2, 0.6))),
    "Shepard & Tides": dict(comb=(0.35, (0.4, 0.8), (1, 2), (0.03, 0.12), (0.2, 0.6)), picture=(0.2, ["Spiral"], (0.4, 0.7), (0.05, 0.3), (0.1, 0.5))),
    "Shimmer":         dict(comb=(0.3, (0.4, 0.8), (2, 6), (0.05, 0.3), (0.4, 0.9)), picture=(0.2, ["Kaleidoscope", "Moire"], (0.4, 0.7), (0.2, 0.5), (0.3, 1.5))),
    "Dark Drones":     dict(shift=(0.15, (2, 15)), picture=(0.15, ["Feedback", "Flow"], (0.3, 0.6), (0.05, 0.2), (0.1, 0.4))),
    "Microtonal":      dict(stretch=(0.3, (1150, 1260))),
    "Keys":            dict(comb=(0.15, (0.3, 0.5), (1, 3), (0.03, 0.1), (0.2, 0.6)), stretch=(0.25, (1195, 1215))),
    "Living Fields":   dict(comb=(0.15, (0.3, 0.6), (1, 3), (0.02, 0.1), (0.2, 0.6))),
    "Turing Gardens":  dict(comb=(0.15, (0.3, 0.6), (1, 3), (0.02, 0.1), (0.2, 0.6))),
    "Synchrony":       dict(comb=(0.15, (0.3, 0.6), (1, 3), (0.02, 0.1), (0.2, 0.6))),
    "Flocks":          dict(picture=(0.2, ["Flow"], (0.4, 0.7), (0.1, 0.4), (0.2, 1.0))),
    "Ripples":         dict(picture=(0.25, ["Rain"], (0.4, 0.7), (0.1, 0.4), (0.1, 0.5))),
    "Melting Spectra": dict(comb=(0.2, (0.3, 0.6), (1, 3), (0.02, 0.1), (0.2, 0.6)), picture=(0.15, ["Feedback"], (0.3, 0.6), (0.05, 0.2), (0.1, 0.5))),
    "Spectral Cascades": dict(comb=(0.3, (0.4, 0.8), (2, 6), (0.05, 0.3), (0.3, 0.8)), stretch=(0.2, (1180, 1240))),
    "Resonant Halls":  dict(stretch=(0.25, (1170, 1250)), shift=(0.1, (2, 12))),
    "Ghosts & Memory": dict(picture=(0.15, ["Feedback", "Flow"], (0.3, 0.6), (0.05, 0.2), (0.1, 0.4))),
    "Strange Attractors": dict(shift=(0.2, (2, 15)), picture=(0.2, ["Feedback"], (0.4, 0.7), (0.1, 0.3), (0.2, 1.0))),
    "Reservoir Minds": dict(comb=(0.2, (0.3, 0.6), (1, 4), (0.03, 0.15), (0.2, 0.7))),
    "Self-Listening":  dict(comb=(0.2, (0.3, 0.6), (1, 4), (0.03, 0.15), (0.2, 0.7))),
    "Gravity Wells":   dict(stretch=(0.3, (1170, 1250))),
    "Smear & Dispersion": dict(comb=(0.3, (0.4, 0.8), (1, 4), (0.05, 0.25), (0.3, 0.8)), shift=(0.15, (2, 15))),
    "Lattices & Beats": dict(stretch=(0.3, (1180, 1230)), comb=(0.15, (0.3, 0.6), (1, 3), (0.02, 0.1), (0.2, 0.6))),
    "Night Gardens":   dict(picture=(0.3, ["Kaleidoscope", "Flow", "Starfield"], (0.3, 0.6), (0.05, 0.2), (0.1, 0.4))),
    "Lullabies":       dict(picture=(0.2, ["Kaleidoscope", "Moire"]) + SLOW_PIC),
    "Slow Breath":     dict(comb=(0.2,) + SLOW_COMB),
    "Deep Sleep":      dict(picture=(0.2, ["Feedback", "Flow"]) + SLOW_PIC),
    "Dream Drift":     dict(picture=(0.35, ["Flow", "Spiral", "Feedback"]) + SLOW_PIC),
    "Moonlight":       dict(picture=(0.35, ["Kaleidoscope", "Moire"]) + SLOW_PIC, comb=(0.2,) + SLOW_COMB),
    "Night Rain":      dict(picture=(0.5, ["Rain"]) + SLOW_PIC),
    "Ocean Sleep":     dict(picture=(0.35, ["Rain", "Flow"]) + SLOW_PIC),
    "Cradle":          dict(picture=(0.2, ["Moire"]) + SLOW_PIC),
    "Starfield":       dict(picture=(0.6, ["Starfield", "Spiral"]) + SLOW_PIC),
    "Hypnagogia":      dict(picture=(0.4, ["Feedback", "Flow", "Kaleidoscope"]) + SLOW_PIC),
    "Twilight Choirs": dict(comb=(0.2,) + SLOW_COMB),
    "Warm Drones":     dict(comb=(0.2,) + SLOW_COMB, stretch=(0.15, (1190, 1215))),
    "Snowfall":        dict(picture=(0.4, ["Starfield", "Rain"]) + SLOW_PIC, comb=(0.15,) + SLOW_COMB),
    "Forest Night":    dict(comb=(0.15,) + SLOW_COMB),
    "Slow Tides":      dict(picture=(0.3, ["Spiral", "Flow"]) + SLOW_PIC, comb=(0.2,) + SLOW_COMB),
    "Afterglow":       dict(picture=(0.2, ["Feedback"]) + SLOW_PIC),
}


def p13_effects(r, group):
    """Phase 13 in one of the first forty-eight groups, drawn after everything else."""
    fx = P13_FX.get(group, {})
    if "comb" in fx:
        p, depth, density, sweep, stereo = fx["comb"]
        if r.rng.random() < p:
            set_comb(r, depth, density, sweep, stereo)
    if "stretch" in fx:
        p, cents = fx["stretch"]
        if r.rng.random() < p:
            r.set("stretch", f(r.u(*cents), 1))
    if "shift" in fx:
        p, hz = fx["shift"]
        if r.rng.random() < p:
            r.set("shift", f(r.u(*hz) * r.pick(1, -1), 2))
    if "picture" in fx:
        p, modes, depth, rate, turn = fx["picture"]
        if r.rng.random() < p and num(r, "life_mode", 0) == 0:   # a living landscape that grows stays
            set_picture(r, r.pick(*modes), depth, rate, turn, character=(0.0, 0.5))


# ---- The visions: sixteen groups, each from one of the first sixteen's sounds, one new means in front.

VISION_POOLS = {
    "turn": [("lfo2", "life_turn", (0.04, 0.12))],
    "depth": [("kura2", "life_depth", (0.08, 0.18)), ("rossler_x", "life_depth", (0.08, 0.18))],
    "comb": [("kura1", "comb_density", (0.05, 0.12)), ("lorenz_x", "comb_depth", (0.1, 0.2)), ("lfo3", "comb_depth", (0.1, 0.2))],
    "shift": [("lfo3", "shift", (0.008, 0.025))],
}


def vision_rows(r, kinds, count, via_p=0.25):
    """Rows onto the new means' knobs, their sources set slowly (the sleep concerts' setups)."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*VISION_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        elif src.startswith("kura"):
            setup(r, "kura")
        elif src.startswith(("lorenz", "rossler")):
            setup(r, "chaos")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


def landscape_any(r):
    """A factory landscape for a picture to be made of."""
    r.set("landscape", r.pick(*LAND.values()))


def v_pictured(mode, bases, comb_p=0.3, **ranges):
    """A recipe: the sound of one of `bases`, the picture `mode` in front, now and then a slow comb."""
    def recipe(r):
        based(r, *bases)
        landscape_any(r)
        set_picture(r, mode, **ranges)
        if r.rng.random() < comb_p:
            set_comb(r, (0.2, 0.5), (1, 3), (0.02, 0.1), (0.2, 0.6))
        vision_rows(r, ["turn", "depth"], 2)
        rows_from(r, ["kura", "lenia", "chaos"], 1)
    return recipe


v_kaleido = v_pictured("Kaleidoscope", ("Shimmer", "Glass", "Choirs", "Sleep Concert", "Strings", "Air & Noise"))
v_tunnel = v_pictured("Tunnel", ("Deep Space", "Glissandi", "Shepard & Tides", "Dark Drones", "Air & Noise"))
v_spiral = v_pictured("Spiral", ("Shepard & Tides", "Glissandi", "Waves", "Deep Space", "Shimmer"), comb_p=0.4)
v_flow = v_pictured("Flow", ("Air & Noise", "Choirs", "Strings", "Sleep Concert", "Waves"), character=(0.2, 0.8))
v_feedback = v_pictured("Feedback", ("Dark Drones", "Deep Space", "Organs", "Sleep Concert", "Strings"))
v_rain = v_pictured("Rain", ("Glass", "Bells", "Keys", "Air & Noise", "Waves"), comb_p=0.15, rate=(0.2, 0.7), character=(0.2, 0.9))
v_stars = v_pictured("Starfield", ("Deep Space", "Glass", "Shimmer", "Bells", "Sleep Concert"), comb_p=0.15)
v_moire = v_pictured("Moire", ("Organs", "Strings", "Choirs", "Pendulums", "Shimmer"), sides=(3, 8))


def v_stretched(r):
    based(r, "Bells", "Glass", "Microtonal", "Organs", "Strings", "Choirs")
    r.set("stretch", f(r.u(1100, 1300), 1))
    r.set("scale", SCALE["Timbre"])   # the tuning made from the stretched spectrum: consonant again
    r.set("purity", 1)
    if r.rng.random() < 0.4:
        set_sync(r, (0.2, 0.4), (0.5, 0.9), (0.1, 0.8), (0.1, 0.4))
    rows_from(r, ["kura", "chaos"], 2)


def v_metals(r):
    based(r, "Bells", "Glass", "Dark Drones", "Organs", "Keys")
    r.set("shift", f(r.u(5, 80) * r.pick(1, 1, -1), 1))
    if r.rng.random() < 0.4:
        r.set("stretch", f(r.u(1170, 1240), 1))
    vision_rows(r, ["shift"], 1)
    rows_from(r, ["kura", "chaos"], 1)


def v_comb(r):
    based(r, "Organs", "Strings", "Choirs", "Air & Noise", "Shimmer", "Keys")
    set_comb(r, (0.5, 1.0), (1, 6), (0.05, 0.5), (0.3, 1.0))
    vision_rows(r, ["comb"], 2)
    rows_from(r, ["kura", "heard"], 1)


def v_barber(r):
    based(r, "Shepard & Tides", "Glissandi", "Organs", "Choirs", "Strings")
    up = r.pick(1, -1)   # the comb and the spiral travel the same way: a rise (or fall) without end
    set_comb(r, (0.5, 0.9), (0.5, 2), (0.04, 0.2), (0.1, 0.5), direction=up)
    if r.rng.random() < 0.6:
        landscape_any(r)
        set_picture(r, "Spiral", depth=(0.4, 0.7), rate=(0.1, 0.4), turn=(0.1, 0.6))
    vision_rows(r, ["depth"], 1)
    rows_from(r, ["kura"], 1)


def v_painted(r):
    based(r, "Sleep Concert", "Choirs", "Air & Noise", "Shimmer", "Waves")
    r.set("motion", MOTION["Aurora"])
    r.set("motion_depth", f(r.u(0.4, 0.8), 2))
    landscape_any(r)
    set_picture(r, r.pick("Kaleidoscope", "Flow"), depth=(0.3, 0.6), rate=(0.05, 0.3), turn=(0.1, 0.6))
    if r.rng.random() < 0.4:
        set_comb(r, (0.2, 0.5), (1, 3), (0.02, 0.1), (0.2, 0.6))
    vision_rows(r, ["turn"], 1)
    rows_from(r, ["lenia", "kura"], 1)


def v_prism(r):
    based(r, "Glass", "Shimmer", "Bells", "Keys")
    set_comb(r, (0.4, 0.8), (2, 6), (0.03, 0.2), (0.4, 1.0))
    r.set("stretch", f(r.u(1185, 1225), 1))
    landscape_any(r)
    set_picture(r, "Kaleidoscope", depth=(0.4, 0.7), rate=(0.1, 0.4), turn=(0.3, 1.5), sides=(6, 12))
    vision_rows(r, ["comb", "turn"], 2)


def v_alien(r):
    based(r, "Choirs", "Strings", "Organs", "Sleep Concert", "Deep Space")
    r.set("stretch", f(r.u(1120, 1280), 1))
    r.set("scale", SCALE["Timbre"])
    r.set("purity", 1)
    set_sync(r, (0.2, 0.45), (0.5, 0.9), (0.1, 0.6), (0.1, 0.4))
    r.set("memory_level", f(r.u(0.2, 0.5), 2))
    r.set("memory_time", f(r.lg(60, 200), 0))
    rows_from(r, ["kura", "reservoir"], 2)
    if any(row.startswith("reservoir") for row in r.rows):
        set_reservoir(r, (0.9, 1.1), (3, 15), (0.4, 1.0))


def v_machine(r):
    based(r, *ALL)
    landscape_any(r)
    set_picture(r, r.pick(*PIC), depth=(0.3, 0.7), rate=(0.1, 0.5), turn=(0.2, 1.2))
    if r.rng.random() < 0.6:
        set_comb(r, (0.3, 0.7), (1, 4), (0.03, 0.2), (0.2, 0.8))
    if r.rng.random() < 0.4:
        r.set("stretch", f(r.u(1170, 1240), 1))
    if r.rng.random() < 0.3:
        r.set("shift", f(r.u(2, 20) * r.pick(1, -1), 1))
    vision_rows(r, ["turn", "depth", "comb", "shift"], 2)
    rows_from(r, ["reservoir", "kura"], 1)
    if any(row.startswith("reservoir") for row in r.rows):
        set_reservoir(r, (0.9, 1.1), (3, 15), (0.4, 1.0))


RECIPES = RECIPES + [v_kaleido, v_tunnel, v_spiral, v_flow, v_feedback, v_rain, v_stars, v_moire,
                     v_stretched, v_metals, v_comb, v_barber, v_painted, v_prism, v_alien, v_machine]


# ---- Phase 16 (14.10.2026): swarms and chimeras, the Fluid and the Islands, turbulence, MPE.

LIFE_FLUID, LIFE_ISLANDS = 11, 12
MPE_T = {"Off": 0, "Level": 1, "Filter": 2, "Brightness": 3, "Width": 4, "Nearer": 5, "Shimmer": 6, "Motion": 7, "Breath": 8}


def set_swarm(r, state, depth=(0.3, 0.7), rate=(0.1, 1.2), reach=(10, 50)):
    """The partials as swarmalators. Where their states lie (simulated, 14.10.2026): a phase wave
    circling through pitch and field without coupling and with attraction, or with strong coupling
    and repulsion; two groups pulsing against each other with both; broken waves at the borders
    between; each for itself with repulsion and little coupling."""
    r.set("sync_mode", 2)
    r.set("sync_depth", f(r.u(*depth), 2))
    r.set("sync_rate", f(r.lg(*rate), 3))
    r.set("sync_reach", f(r.u(*reach), 1))
    if state == "wave":
        coupling, swarm = (0.0, r.u(0.4, 1.0)) if r.rng.random() < 0.5 else (r.u(0.85, 1.0), r.u(-0.8, -0.3))
        spread = r.u(0.03, 0.2)
    elif state == "twin":
        coupling, swarm, spread = r.u(0.3, 1.0), r.u(0.3, 1.0), r.u(0.03, 0.3)
    elif state == "splinter":
        if r.rng.random() < 0.5:
            coupling, swarm, spread = r.u(0.5, 0.7), r.u(-0.6, -0.4), r.u(0.03, 0.15)
        else:
            coupling, swarm, spread = 0.0, r.u(0.25, 0.4), r.u(0.2, 0.35)
    else:
        coupling, swarm, spread = r.u(0.0, 0.3), r.u(-1.0, -0.3), r.u(0.1, 0.4)
    r.set("sync_coupling", f(coupling, 2))
    r.set("sync_swarm", f(swarm, 2))
    r.set("sync_spread", f(spread, 2))


def set_chimera(r, depth=(0.3, 0.7), rate=(0.1, 1.0)):
    """A chimera: the partials coupled to their neighbours with a lag, alike in their rates."""
    r.set("sync_mode", 1)
    r.set("sync_depth", f(r.u(*depth), 2))
    r.set("sync_coupling", f(r.u(0.6, 1.0), 2))
    r.set("sync_rate", f(r.lg(*rate), 3))
    r.set("sync_spread", f(r.u(0.0, 0.04), 3))
    r.set("sync_lag", f(r.u(0.3, 0.65), 2))


def set_turb(r, amount=(0.4, 1.0), settle=(2, 20)):
    """The energy cascade."""
    r.set("turbulence", f(r.u(*amount), 2))
    r.set("turbulence_time", f(r.lg(*settle), 2))


def set_mpe(r, presses, press_depth, slides, slide_depth):
    """What a played note's pressure and slide move (MPE)."""
    r.set("mpe_press", MPE_T[r.pick(*presses)])
    r.set("mpe_press_depth", f(r.u(*press_depth), 2))
    r.set("mpe_slide", MPE_T[r.pick(*slides)])
    r.set("mpe_slide_depth", f(r.u(*slide_depth), 2))
    if MPE_T["Filter"] in (r.p.get("mpe_press"), r.p.get("mpe_slide")) and int(num(r, "filter_model", 0)) == 0:
        r.set("filter_model", FILTER["LP 12"])   # a filter for the hand to move
        r.set("cutoff", f(r.lg(600, 3000), 0))
        r.set("resonance", f(r.u(0.1, 0.4), 2))


P16_POOLS = {
    "swarm": [("lfo2", "sync_reach", (0.08, 0.2)), ("kura1", "sync_swarm", (0.1, 0.25)), ("lorenz_x", "sync_depth", (0.08, 0.18))],
    "life": [("lfo3", "life_rate", (0.08, 0.2)), ("kura2", "life_depth", (0.08, 0.18))],
    "turb": [("loudness", "turbulence", (0.1, 0.25)), ("lfo3", "turbulence", (0.08, 0.2)), ("rossler_x", "turbulence", (0.08, 0.2))],
}


def p16_rows(r, kinds, count, via_p=0.25):
    """Rows onto the new means' knobs, their sources set slowly."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P16_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        elif src.startswith("kura"):
            setup(r, "kura")
        elif src.startswith(("lorenz", "rossler")):
            setup(r, "chaos")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


def q_swarms(r):
    based(r, "Choirs", "Strings", "Organs", "Sleep Concert", "Shimmer", "Glass")
    set_swarm(r, "wave")
    p16_rows(r, ["swarm"], 1)
    rows_from(r, ["kura"], 1)


def q_splinters(r):
    based(r, "Glass", "Shimmer", "Bells", "Strings", "Air & Noise", "Keys")
    set_swarm(r, "splinter", rate=(0.3, 2.5))
    p16_rows(r, ["swarm"], 1)
    rows_from(r, ["chaos"], 1)


def q_chimeras(r):
    based(r, "Choirs", "Organs", "Strings", "Sleep Concert", "Deep Space", "Pendulums")
    set_chimera(r)
    rows_from(r, ["kura", "lenia"], 2)


def q_twins(r):
    based(r, "Pendulums", "Bells", "Glass", "Organs", "Keys", "Waves")
    set_swarm(r, "twin", rate=(0.1, 0.8), reach=(20, 60))
    p16_rows(r, ["swarm"], 1)


def q_currents(r):
    based(r, "Sleep Concert", "Choirs", "Strings", "Deep Space", "Air & Noise", "Waves")
    set_life(r, LIFE_FLUID, (0.4, 0.75), (0.05, 0.4), (0.0, 0.4), (0.6, 1.0))
    p16_rows(r, ["life"], 1)


def q_vortex(r):
    based(r, "Air & Noise", "Glass", "Shimmer", "Waves", "Glissandi", "Dark Drones")
    set_life(r, LIFE_FLUID, (0.5, 0.85), (0.4, 1.0), (0.6, 1.0), (0.6, 1.0))
    rows_from(r, ["heard"], 1)


def q_plumes(r):
    based(r, "Bells", "Keys", "Glass", "Pendulums", "Strings")
    set_life(r, LIFE_FLUID, (0.5, 0.9), (0.2, 0.7), (0.3, 0.8), (0.7, 1.0))
    p16_rows(r, ["life"], 1)


def q_islands(r):
    based(r, "Choirs", "Organs", "Strings", "Shimmer", "Deep Space", "Sleep Concert")
    set_life(r, LIFE_ISLANDS, (0.4, 0.8), (0.2, 0.8), (0.6, 1.0), (0.6, 1.0))
    p16_rows(r, ["life"], 1)


def q_labyrinths(r):
    based(r, "Glass", "Air & Noise", "Shimmer", "Organs", "Microtonal")
    set_life(r, LIFE_ISLANDS, (0.4, 0.8), (0.3, 0.9), (0.0, 0.4), (0.5, 1.0))
    rows_from(r, ["kura"], 1)


def q_archipelagos(r):
    based(r, *CALM)
    sleepy(r)
    set_life(r, LIFE_ISLANDS, (0.3, 0.6), (0.1, 0.4), (0.5, 1.0), (0.6, 1.0))
    sleep_rows(r, ["breath", "tide", "night"], 2)


def q_gongs(r):
    based(r, "Bells", "Dark Drones", "Deep Space", "Organs")
    set_turb(r, (0.6, 1.0), (2, 12))
    if r.rng.random() < 0.4:
        r.set("stretch", f(r.u(1180, 1240), 1))
    p16_rows(r, ["turb"], 1)


def q_bronze(r):
    based(r, "Organs", "Strings", "Choirs", "Sleep Concert", "Shepard & Tides")
    set_turb(r, (0.4, 0.8), (6, 30))
    p16_rows(r, ["turb"], 1)
    rows_from(r, ["kura"], 1)


def q_cascades(r):
    based(r, "Glass", "Shimmer", "Bells", "Keys", "Air & Noise")
    set_turb(r, (0.5, 1.0), (1, 8))
    p16_rows(r, ["turb"], 1)


def q_pressure(r):
    based(r, "Keys", "Strings", "Organs", "Choirs", "Glass", "Bells")
    if r.rng.random() < 0.7:
        r.set("brain_on", 0)   # an instrument for the hands
    set_mpe(r, ["Level", "Filter", "Nearer", "Width"], (0.4, 0.9), ["Brightness", "Filter", "Shimmer", "Motion"], (0.4, 0.9))


def q_voices(r):
    based(r, "Choirs", "Strings", "Sleep Concert", "Organs")
    if r.rng.random() < 0.6:
        r.set("brain_on", 0)
    r.set("filter_model", FILTER["Formant"])   # the slide moves the vowel
    r.set("cutoff", f(r.lg(300, 2500), 0))
    r.set("resonance", f(r.u(0.2, 0.6), 2))
    set_mpe(r, ["Level", "Nearer"], (0.4, 0.8), ["Filter"], (0.3, 0.7))


def q_storms(r):
    based(r, *ALL)
    if r.rng.random() < 0.5:
        set_life(r, LIFE_FLUID, (0.4, 0.8), (0.3, 0.9), (0.4, 1.0), (0.6, 1.0))
    else:
        set_life(r, LIFE_ISLANDS, (0.4, 0.8), (0.3, 0.9), (0.2, 1.0), (0.6, 1.0))
    if r.rng.random() < 0.5:
        set_swarm(r, r.pick("wave", "splinter", "twin"))
    else:
        set_chimera(r)
    set_turb(r, (0.3, 0.8), (2, 15))
    p16_rows(r, ["swarm", "life", "turb"], 2)


RECIPES = RECIPES + [q_swarms, q_splinters, q_chimeras, q_twins, q_currents, q_vortex, q_plumes, q_islands,
                     q_labyrinths, q_archipelagos, q_gongs, q_bronze, q_cascades, q_pressure, q_voices, q_storms]


# The new means in the groups before, where they fit, drawn after everything else (what a preset had
# stays): turb = (p, amount, settle); fluid / islands = (p, depth, rate, character), only where no
# living landscape lives yet; swarm = (p, states), making a sync it has a swarm or a chimera (or
# giving one); mpe = (p, presses, slides).
SLOW = ((0.3, 0.55), (0.05, 0.3))
P16_FX = {
    "Glass":             dict(turb=(0.25, (0.3, 0.7), (1, 8))),
    "Bells":             dict(turb=(0.35, (0.4, 0.8), (2, 10))),
    "Strings":           dict(mpe=(0.4, ["Level"], ["Width", "Brightness"])),
    "Organs":            dict(turb=(0.2, (0.2, 0.5), (6, 20))),
    "Air & Noise":       dict(fluid=(0.2, (0.4, 0.7), (0.2, 0.6), (0.3, 0.9))),
    "Deep Space":        dict(fluid=(0.15, (0.3, 0.6), (0.05, 0.3), (0.0, 0.5))),
    "Waves":             dict(fluid=(0.2, (0.4, 0.7), (0.1, 0.5), (0.2, 0.7))),
    "Dark Drones":       dict(turb=(0.2, (0.3, 0.6), (6, 20))),
    "Keys":              dict(mpe=(0.5, ["Level", "Filter"], ["Brightness", "Filter"])),
    "Synchrony":         dict(swarm=(0.4, ["wave", "twin", "splinter", "chimera"])),
    "Flocks":            dict(swarm=(0.2, ["wave", "splinter"])),
    "Ripples":           dict(fluid=(0.2, (0.4, 0.7), (0.2, 0.6), (0.3, 0.8))),
    "Spectral Cascades": dict(turb=(0.4, (0.4, 0.8), (1, 8))),
    "Resonant Halls":    dict(turb=(0.3, (0.3, 0.7), (3, 15))),
    "Night Gardens":     dict(islands=(0.15,) + SLOW + ((0.5, 1.0),)),
    "Deep Sleep":        dict(islands=(0.2,) + SLOW + ((0.6, 1.0),)),
    "Dream Drift":       dict(islands=(0.2,) + SLOW + ((0.4, 1.0),)),
    "Ocean Sleep":       dict(fluid=(0.2,) + SLOW + ((0.0, 0.3),)),
    "Hypnagogia":        dict(islands=(0.2,) + SLOW + ((0.3, 0.9),)),
    "Slow Tides":        dict(fluid=(0.15,) + SLOW + ((0.0, 0.3),)),
    "Afterglow":         dict(islands=(0.2,) + SLOW + ((0.6, 1.0),)),
    "Stretched Worlds":  dict(turb=(0.25, (0.3, 0.7), (2, 12))),
    "Shifted Metals":    dict(turb=(0.3, (0.4, 0.8), (2, 10))),
    "Dream Machines":    dict(swarm=(0.2, ["wave", "twin", "splinter"])),
}


def p16_effects(r, group):
    """Phase 16 in one of the first sixty-four groups, drawn after everything else."""
    fx = P16_FX.get(group, {})
    if "turb" in fx:
        p, amount, settle = fx["turb"]
        if r.rng.random() < p:
            set_turb(r, amount, settle)
    for kind, mode in (("fluid", LIFE_FLUID), ("islands", LIFE_ISLANDS)):
        if kind in fx:
            p, depth, rate, character = fx[kind]
            if r.rng.random() < p and num(r, "life_mode", 0) == 0:   # a living landscape that grows stays
                set_life(r, mode, depth, rate, character, (0.6, 1.0))
    if "swarm" in fx:
        p, states = fx["swarm"]
        if r.rng.random() < p:
            depth = num(r, "sync_depth", 0.0)
            keep = (max(0.25, depth - 0.05), max(0.3, depth + 0.05)) if depth > 0.0 else (0.3, 0.6)
            state = r.pick(*states)
            if state == "chimera":
                set_chimera(r, depth=keep)
            else:
                set_swarm(r, state, depth=keep)
    if "mpe" in fx:
        p, presses, slides = fx["mpe"]
        if r.rng.random() < p:
            set_mpe(r, presses, (0.4, 0.8), slides, (0.4, 0.8))


# ---- Phase 17 (14.10.2026): the hall that grows into what it hears (or erodes), the partials' own
# time, the ripple's bend, the Orbit field.

FIELD_ORBIT = 5


def set_hall(r, level=(0.3, 0.5), decay=(10, 40), tune=(0.5, 1.0)):
    """A modal hall, where the preset has none yet (one it has stays as it is)."""
    if num(r, "modal_level", 0.0) > 0.0:
        return
    r.set("modal_level", f(r.u(*level), 3))
    r.set("modal_decay", f(r.lg(*decay), 1))
    r.set("modal_damp", f(r.u(0.2, 0.5), 2))
    r.set("modal_tune", f(r.u(*tune), 2))
    r.set("modal_spread", f(r.u(2, 10), 1))
    r.set("modal_drift", f(r.u(1.0, 8.0), 1))


def set_grow(r, grow, memory):
    """The hall's memory: growth (positive) or erosion, formed over Memory seconds."""
    r.set("hall_grow", f(r.u(*grow), 2))
    r.set("hall_memory", f(r.lg(*memory), 0))


def set_bend(r, bend, drift=None):
    """The partials' own time: their drift, shimmer and sync slower (positive) or faster where the
    spectrum is dense -- with drift enough to hear it."""
    r.set("time_bend", f(r.u(*bend), 2))
    if drift is not None and num(r, "drift", 3.0) < drift[0]:
        r.set("drift", f(r.u(*drift), 1))


def set_orbit(r, pull=(0.1, 0.5), radius=(15, 60), spring=(0.05, 0.4), wander=(0.01, 0.15)):
    """The Orbit field: Pull the wells' depth, Radius the orbits' size, Spring the damping, Wander
    the magnetic field (how fast they circle)."""
    r.set("field_mode", FIELD_ORBIT)
    r.set("field_strength", f(r.u(*pull), 2))
    r.set("field_radius", f(r.lg(*radius), 0))
    r.set("field_spring", f(r.u(*spring), 2))
    r.set("field_rate", f(r.lg(*wander), 3))


def set_linger(r, bend):
    """The ripple's bend: its waves slower where the notes are."""
    r.set("ripple_bend", f(r.u(*bend), 2))


P17_POOLS = {
    "hall": [("lfo3", "hall_grow", (0.1, 0.3)), ("rossler_x", "hall_grow", (0.1, 0.25)), ("kura2", "modal_level", (0.05, 0.12))],
    "time": [("lfo2", "time_bend", (0.15, 0.35)), ("loudness", "time_bend", (0.15, 0.35)), ("lorenz_x", "time_bend", (0.1, 0.3))],
    "orbit": [("lfo2", "field_radius", (0.06, 0.15)), ("kura1", "field_rate", (0.05, 0.15)), ("lorenz_z", "field_strength", (0.08, 0.2))],
    "ripple": [("lfo3", "ripple_bend", (0.1, 0.3)), ("flux", "ripple_bend", (0.15, 0.3))],
}


def p17_rows(r, kinds, count, via_p=0.25):
    """Rows onto the new knobs, their sources set slowly."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P17_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        elif src.startswith("kura"):
            setup(r, "kura")
        elif src.startswith(("lorenz", "rossler")):
            setup(r, "chaos")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


def h_growing(r):
    based(r, "Bells", "Organs", "Choirs", "Glass", "Strings", "Dark Drones")
    set_hall(r)
    set_grow(r, (0.5, 1.0), (300, 1800))
    p17_rows(r, ["hall"], 1)
    rows_from(r, ["kura"], 1)


def h_eroded(r):
    based(r, "Bells", "Glass", "Organs", "Microtonal", "Keys", "Air & Noise")
    set_hall(r, decay=(15, 50))
    set_grow(r, (-1.0, -0.5), (300, 1800))
    p17_rows(r, ["hall"], 1)


def h_cathedral(r):
    based(r, *CALM)
    sleepy(r)
    set_hall(r, level=(0.25, 0.45), decay=(20, 60))
    set_grow(r, (0.4, 0.9), (3600, 14400))
    sleep_rows(r, ["breath", "tide"], 2)


def h_worn(r):
    based(r, "Dark Drones", "Deep Space", "Organs", "Sleep Concert", "Shepard & Tides")
    set_hall(r, level=(0.25, 0.45), decay=(20, 60))
    set_grow(r, (-0.9, -0.4), (1800, 7200))
    sleep_rows(r, ["tide", "chaos"], 1)


def t_slow(r):
    based(r, "Choirs", "Strings", "Sleep Concert", "Organs", "Shimmer", "Deep Space")
    set_bend(r, (0.6, 1.0), drift=(6, 20))
    if num(r, "shimmer", 0.4) < 0.3:
        r.set("shimmer", f(r.u(0.3, 0.6), 2))
    p17_rows(r, ["time"], 1)


def t_quick(r):
    based(r, "Air & Noise", "Glass", "Shimmer", "Waves", "Glissandi")
    set_bend(r, (-1.0, -0.5), drift=(4, 15))
    p17_rows(r, ["time"], 1)


def t_lens(r):
    based(r, "Bells", "Glass", "Keys", "Pendulums", "Shimmer", "Microtonal")
    set_bend(r, (0.5, 1.0), drift=(4, 12))
    set_ripple(r, (0.4, 0.8), (0.3, 1.5), (5, 20))
    set_linger(r, (0.5, 1.0))
    if r.rng.random() < 0.5:
        r.set("dispersion", f(r.u(0.2, 0.8), 2))


def t_linger(r):
    based(r, "Keys", "Bells", "Glass", "Pendulums", "Waves", "Strings")
    set_ripple(r, (0.5, 1.0), (0.5, 3.0), (4, 20))
    set_linger(r, (0.6, 1.0))
    if r.p.get("brain_on") != 0:   # the conductor changes notes often: every change strikes the string
        r.set("auto_rate", f(r.lg(8, 30), 1))
    p17_rows(r, ["ripple"], 1)


def o_orbits(r):
    based(r, "Choirs", "Strings", "Organs", "Glass", "Shimmer", "Sleep Concert")
    set_orbit(r)
    p17_rows(r, ["orbit"], 1)


def o_cyclotrons(r):
    based(r, "Glass", "Bells", "Keys", "Air & Noise", "Shimmer", "Microtonal")
    set_orbit(r, pull=(0.4, 0.9), radius=(8, 30), spring=(0.02, 0.2), wander=(0.15, 0.6))
    p17_rows(r, ["orbit"], 1)


def o_planetaria(r):
    based(r, *CALM)
    sleepy(r)
    set_orbit(r, pull=(0.05, 0.25), radius=(20, 80), spring=(0.02, 0.15), wander=(0.005, 0.04))
    sleep_rows(r, ["breath", "wander"], 2)


def o_magnetic(r):
    based(r, "Choirs", "Strings", "Organs", "Sleep Concert")
    set_orbit(r, pull=(0.2, 0.6), radius=(10, 40), spring=(0.1, 0.4), wander=(0.02, 0.2))
    if r.rng.random() < 0.5:
        set_swarm(r, r.pick("wave", "twin"), depth=(0.2, 0.5))
    else:
        rows_from(r, ["kura"], 1)


def x_horizons(r):
    based(r, "Deep Space", "Dark Drones", "Sleep Concert", "Shepard & Tides", "Organs")
    if int(num(r, "filter_model", 0)) in (FILTER["LP 12"], FILTER["LP 24"]) and num(r, "cutoff", 2500.0) < 300.0:
        r.set("cutoff", f(num(r, "cutoff", 2500.0) * 2.5, 0))   # a drone's low pass this deep left one 3.6 dB under the bank's level at +12 dB
    set_bend(r, (0.7, 1.0), drift=(5, 15))
    r.set("dispersion", f(r.u(0.4, 1.2), 2))
    set_hall(r, level=(0.25, 0.45), decay=(25, 60))
    set_grow(r, (0.3, 0.8), (900, 3600))
    p17_rows(r, ["time", "hall"], 1)


def x_palaces(r):
    based(r, "Sleep Concert", "Strings", "Keys", "Choirs", "Organs")
    set_hall(r)
    set_grow(r, (0.4, 1.0), (600, 3600))
    r.set("memory_level", f(r.u(0.3, 0.6), 2))
    r.set("memory_time", f(r.lg(90, 300), 0))
    r.set("memory_bloom", f(r.lg(4, 15), 1))
    rows_from(r, ["piece"], 1)


def x_mechanics(r):
    based(r, "Bells", "Glass", "Pendulums", "Organs", "Choirs", "Microtonal")
    set_orbit(r, pull=(0.2, 0.6), radius=(10, 50), spring=(0.05, 0.3), wander=(0.02, 0.3))
    set_bend(r, (0.3, 0.8), drift=(3, 10))
    p17_rows(r, ["orbit", "time"], 1)


def x_living(r):
    based(r, *ALL)
    kinds = []
    while len(kinds) < 2:
        kinds = []
        if r.rng.random() < 0.6:
            kinds.append("hall")
        if r.rng.random() < 0.6:
            kinds.append("time")
        if r.rng.random() < 0.5 and num(r, "field_mode", 0) == 0:
            kinds.append("orbit")
        if r.rng.random() < 0.4:
            kinds.append("ripple")
    if "hall" in kinds:
        set_hall(r)
        set_grow(r, (0.4, 1.0) if r.rng.random() < 0.6 else (-1.0, -0.4), (600, 3600))
    if "time" in kinds:
        set_bend(r, (0.4, 1.0) if r.rng.random() < 0.6 else (-1.0, -0.4), drift=(4, 15))
    if "orbit" in kinds:
        set_orbit(r)
    if "ripple" in kinds:
        set_ripple(r, (0.4, 0.9), (0.4, 2.5), (4, 20))
        set_linger(r, (0.5, 1.0))
    p17_rows(r, kinds, 2)


RECIPES = RECIPES + [h_growing, h_eroded, h_cathedral, h_worn, t_slow, t_quick, t_lens, t_linger,
                     o_orbits, o_cyclotrons, o_planetaria, o_magnetic, x_horizons, x_palaces, x_mechanics, x_living]


# The new means in the groups before, where they fit, drawn after everything else (what a preset had
# stays): grow = (p, grow, memory), a quiet hall given where there is none; bend = (p, bend);
# linger = (p, bend), only where a ripple runs; orbit = (p, gentle), a Scale field or none becoming
# an orbit (gentle: the sleep concerts' slow wide circles).
P17_FX = {
    "Organs":             dict(grow=(0.15, (0.3, 0.8), (900, 3600))),
    "Dark Drones":        dict(grow=(0.15, (-0.7, -0.3), (1800, 7200))),
    "Shimmer":            dict(bend=(0.15, (-0.8, -0.3))),
    "Glass":              dict(bend=(0.1, (-0.8, -0.3))),
    "Microtonal":         dict(orbit=(0.15, False)),
    "Keys":               dict(linger=(0.4, (0.4, 0.9))),
    "Bells":              dict(linger=(0.3, (0.4, 0.9))),
    "Synchrony":          dict(bend=(0.25, (0.3, 0.8))),
    "Ripples":            dict(linger=(0.45, (0.4, 1.0))),
    "Resonant Halls":     dict(grow=(0.35, (0.3, 0.9), (600, 3600))),
    "Ghosts & Memory":    dict(grow=(0.25, (0.3, 0.8), (600, 3600))),
    "Gravity Wells":      dict(orbit=(0.35, False)),
    "Smear & Dispersion": dict(bend=(0.4, (0.4, 1.0))),
    "Deep Sleep":         dict(grow=(0.15, (0.2, 0.6), (3600, 14400))),
    "Dream Drift":        dict(bend=(0.2, (0.3, 0.8))),
    "Starfield":          dict(orbit=(0.2, True)),
    "Hypnagogia":         dict(bend=(0.2, (0.3, 0.8))),
    "Twilight Choirs":    dict(grow=(0.2, (0.2, 0.6), (1800, 7200))),
    "Warm Drones":        dict(grow=(0.2, (0.2, 0.6), (1800, 7200))),
    "Afterglow":          dict(grow=(0.15, (-0.6, -0.2), (1800, 7200))),
    "Star Streams":       dict(orbit=(0.2, True)),
    "Swarms":             dict(bend=(0.2, (0.3, 0.8))),
    "Chimeras":           dict(bend=(0.2, (0.3, 0.8))),
}


def p17_effects(r, group):
    """Phase 17 in one of the first eighty groups, drawn after everything else."""
    fx = P17_FX.get(group, {})
    if "grow" in fx:
        p, grow, memory = fx["grow"]
        if r.rng.random() < p:
            set_hall(r, level=(0.15, 0.3), decay=(15, 45))
            set_grow(r, grow, memory)
    if "bend" in fx:
        p, bend = fx["bend"]
        if r.rng.random() < p:
            set_bend(r, bend)
    if "linger" in fx:
        p, bend = fx["linger"]
        if r.rng.random() < p and num(r, "ripple_depth", 0.0) > 0.0:
            set_linger(r, bend)
    if "orbit" in fx:
        p, gentle = fx["orbit"]
        if r.rng.random() < p and int(num(r, "field_mode", 0)) in (0, 1):
            if gentle:
                set_orbit(r, pull=(0.05, 0.25), radius=(20, 80), spring=(0.02, 0.15), wander=(0.005, 0.04))
            else:
                set_orbit(r)


# ---- Phase 26 (15.10.2026): the harmonics' own lives -- registers that overblow, seasons of overtone
# families, avalanches on a rice pile, subharmonics pumped from below -- and grains, the horizon, breathers.

SLEEP_GROUPS = tuple(GROUPS[32:48])


def set_overblow(r, blow=(0.2, 0.45), time=(0.3, 1.5)):
    """Overblow near its thresholds (the octave from a breath of about 0.26, the twelfth from 0.6): how hard
    a note is played decides its register, and a note near an edge flickers."""
    r.set("overblow", f(r.u(*blow), 2))
    r.set("overblow_time", f(r.lg(*time), 2))


def set_breath_press(r, depth=(0.4, 0.9)):
    """MPE's pressure as the breath (Overblow's, and the subharmonics' pump)."""
    r.set("mpe_press", MPE_T["Breath"])
    r.set("mpe_press_depth", f(r.u(*depth), 2))


def set_seasons(r, depth=(0.5, 0.9), year=(120, 600)):
    """The seasons of the overtone families, a whole round in Year seconds."""
    r.set("seasons", f(r.u(*depth), 2))
    r.set("season_time", f(r.lg(*year), 0))


def set_avalanche(r, depth=(0.5, 0.9), rate=(0.15, 0.6), glow=(0.3, 1.0)):
    """The rice pile on every note's harmonics: below a grain a second it is mostly still."""
    r.set("avalanche", f(r.u(*depth), 2))
    r.set("avalanche_rate", f(r.lg(*rate), 3))
    r.set("avalanche_glow", f(r.lg(*glow), 2))


def set_subs(r, depth=(0.5, 0.9), time=(0.5, 2.0)):
    """The subharmonics: a loud note grows a floor under it, the slower the nearer its threshold."""
    r.set("subharmonics", f(r.u(*depth), 2))
    r.set("sub_time", f(r.lg(*time), 2))


def set_horizon(r, amount=(0.6, 1.0), height=(2.0, 4.0), colour=True):
    """The harmonics bent towards a horizon `height` octaves up -- with their upper harmonics left in, so the
    halo is heard (colour: a new group's sound may be brightened for it; a preset from before keeps its own)."""
    r.set("horizon", f(r.u(*amount), 2))
    r.set("horizon_height", f(r.u(*height), 2))
    if not colour:
        return
    if num(r, "tilt", 1.2) > 1.1:
        r.set("tilt", f(r.u(0.6, 1.1), 2))
    if num(r, "brightness", 1.0) < 0.8:
        r.set("brightness", f(r.u(0.8, 1.0), 2))


def set_grains(r, share=(0.5, 1.0), length=(0.02, 0.1), density=(0.03, 0.15)):
    """A share of the partials in grains, each born at a new place in its cloud."""
    r.set("grain", f(r.u(*share), 2))
    r.set("grain_length", f(r.lg(*length), 3))
    r.set("grain_density", f(r.lg(*density), 3))


def set_breathers(r, amount=(0.6, 1.0), lengthen=True):
    """The ripple as a sine-Gordon chain: its strikes stay as breathers, long-lived (a ripple is set where there
    is none; one there is kept, its decay lengthened unless the preset is from before and keeps its own)."""
    if num(r, "ripple_depth", 0.0) <= 0.0:
        set_ripple(r, (0.5, 0.9), (0.6, 1.5), (15, 30))
    elif lengthen:
        r.set("ripple_decay", f(max(num(r, "ripple_decay", 6.0), r.lg(15, 30)), 2))
    r.set("ripple_breathers", f(r.u(*amount), 2))


P26_POOLS = {
    "blow": [("lfo4", "overblow", (0.1, 0.25)), ("pressure", "overblow", (0.2, 0.4)), ("lfo2", "overblow", (0.08, 0.2))],
    "season": [("lfo2", "seasons", (0.1, 0.25)), ("root_age", "seasons", (0.1, 0.3))],
    "avalanche": [("lfo2", "avalanche_rate", (0.1, 0.25)), ("loudness", "avalanche", (0.1, 0.3)),
                  ("flux", "avalanche_rate", (0.1, 0.2))],
    "sub": [("pressure", "subharmonics", (0.2, 0.4)), ("lfo3", "subharmonics", (0.1, 0.25)),
            ("root_age", "subharmonics", (0.15, 0.3))],
    "horizon": [("lfo3", "horizon_height", (0.08, 0.2)), ("lfo2", "horizon", (0.1, 0.25)),
                ("lorenz_x", "horizon_height", (0.06, 0.15))],
    "grain": [("lfo2", "grain_density", (0.1, 0.25)), ("lfo4", "grain_length", (0.05, 0.15)), ("kura1", "grain", (0.1, 0.2))],
    "breather": [("lfo3", "ripple_breathers", (0.1, 0.2)), ("flux", "ripple_depth", (0.1, 0.2))],
}


def p26_rows(r, kinds, count, via_p=0.2):
    """Rows onto the new knobs, their sources set slowly."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P26_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        elif src == "lfo4":
            setup(r, "breath")
        elif src.startswith("kura"):
            setup(r, "kura")
        elif src.startswith(("lorenz", "rossler")):
            setup(r, "chaos")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


def high_register(r, low=(55, 62)):
    """The conductor up high, so a floor can open under it (and no Foundation: brain_low 55 and up)."""
    if r.p.get("brain_on") == 0:
        return
    lo = r.rng.randint(*low)
    r.set("brain_low", lo)
    r.set("brain_high", r.rng.randint(lo + 18, min(lo + 30, 96)))


def e_flutes(r):
    based(r, "Organs", "Air & Noise", "Choirs", "Strings", "Glass")
    set_overblow(r, (0.2, 0.45), (0.2, 1.0))
    if r.rng.random() < 0.6:
        set_breath_press(r)
    p26_rows(r, ["blow"], 1)


def e_registers(r):
    based(r, *CALM)
    set_overblow(r, (0.1, 0.3), (0.6, 3.0))
    setup(r, "breath")
    r.row("lfo4", "overblow", round(r.u(0.15, 0.3), 3))   # the register rises and falls with a slow breath
    sleep_rows(r, ["tide"], 1)


def e_seasons(r):
    based(r, "Choirs", "Strings", "Organs", "Glass", "Shimmer", "Sleep Concert", "Bells")
    set_seasons(r, (0.5, 0.9), (60, 300))
    p26_rows(r, ["season"], 1)


def e_years(r):
    based(r, *CALM)
    sleepy(r)
    set_seasons(r, (0.4, 0.8), (600, 3600))
    sleep_rows(r, ["breath", "tide"], 2)


def e_avalanches(r):
    based(r, "Bells", "Glass", "Keys", "Strings", "Shimmer", "Microtonal")
    set_avalanche(r, (0.5, 0.9), (0.15, 0.6), (0.3, 1.0))
    p26_rows(r, ["avalanche"], 1)


def e_glacier(r):
    based(r, "Dark Drones", "Deep Space", "Shepard & Tides", "Sleep Concert", "Organs")
    set_avalanche(r, (0.6, 1.0), (0.05, 0.2), (1.0, 3.0))
    sleep_rows(r, ["tide"], 1)


def e_subterranea(r):
    based(r, "Glass", "Shimmer", "Choirs", "Strings", "Bells")
    set_subs(r, (0.6, 1.0), (0.8, 3.0))
    high_register(r)
    r.row("root_age", "subharmonics", round(r.u(0.15, 0.3), 3))   # the longer the harmony stands, the deeper
    p26_rows(r, ["sub"], 1)


def e_doubling(r):
    based(r, "Bells", "Organs", "Dark Drones", "Strings", "Choirs")
    set_subs(r, (0.6, 1.0), (0.3, 1.5))
    set_breath_press(r)
    if r.rng.random() < 0.4:   # up and down at once: turbulence above, the subharmonics below
        set_turb(r, amount=(0.3, 0.7))
    p26_rows(r, ["sub"], 1)


def e_halo(r):
    based(r, "Choirs", "Organs", "Strings", "Sleep Concert", "Deep Space", "Shimmer")
    set_horizon(r, (0.7, 1.0), (2.0, 4.0))
    p26_rows(r, ["horizon"], 1)


def e_curtains(r):
    based(r, "Deep Space", "Shepard & Tides", "Sleep Concert", "Choirs", "Shimmer")
    set_horizon(r, (0.5, 1.0), (1.5, 3.5))
    setup(r, "tide")
    r.row("lfo3", "horizon_height", round(r.u(0.1, 0.25), 3))   # the halo travels like a curtain
    p26_rows(r, ["horizon"], 1)


def e_rain(r):
    based(r, "Glass", "Bells", "Keys", "Shimmer", "Air & Noise", "Strings")
    set_grains(r, (0.6, 1.0), (0.015, 0.08), (0.02, 0.12))
    p26_rows(r, ["grain"], 1)


def e_grain_breath(r):
    based(r, "Choirs", "Strings", "Sleep Concert", "Organs", "Deep Space", "Air & Noise")
    set_grains(r, (0.5, 1.0), (0.15, 0.8), (0.25, 0.7))
    p26_rows(r, ["grain"], 1)


def e_breathers(r):
    based(r, "Keys", "Bells", "Glass", "Strings", "Pendulums", "Waves")
    set_breathers(r)
    if r.p.get("brain_on") != 0:   # every change of the conductor's strikes the string
        r.set("auto_rate", f(r.lg(10, 40), 1))
    p26_rows(r, ["breather"], 1)


def e_ecology(r):
    based(r, *ALL)
    kinds = []
    while len(kinds) < 2:
        kinds = [k for k in ("blow", "season", "avalanche", "sub") if r.rng.random() < 0.5]
    if "blow" in kinds:
        set_overblow(r, (0.15, 0.4), (0.3, 1.5))
    if "season" in kinds:
        set_seasons(r, (0.4, 0.8), (90, 480))
    if "avalanche" in kinds:
        set_avalanche(r, (0.4, 0.8), (0.1, 0.4), (0.4, 1.2))
    if "sub" in kinds:
        set_subs(r, (0.5, 0.9), (0.5, 2.0))
    p26_rows(r, kinds, 2)


def e_night(r):
    based(r, *CALM)
    sleepy(r)
    kinds = []
    while len(kinds) < 2:
        kinds = [k for k in ("season", "sub", "breather", "grain") if r.rng.random() < 0.5]
    if "season" in kinds:
        set_seasons(r, (0.3, 0.7), (900, 3600))
    if "sub" in kinds:
        set_subs(r, (0.4, 0.8), (2.0, 6.0))
    if "breather" in kinds:
        set_breathers(r, (0.5, 0.9))
        r.set("ripple_depth", f(min(num(r, "ripple_depth", 0.4), 0.4), 2))
    if "grain" in kinds:
        set_grains(r, (0.3, 0.7), (0.3, 1.0), (0.3, 0.7))
    sleep_rows(r, ["breath", "tide"], 1)


def e_wild(r):
    based(r, *ALL)
    set_overblow(r, (0.3, 0.7), (0.1, 0.5))
    set_avalanche(r, (0.7, 1.0), (0.5, 2.0), (0.2, 0.6))
    if r.rng.random() < 0.5:
        set_subs(r, (0.6, 1.0), (0.3, 1.0))
    if r.rng.random() < 0.4:
        set_grains(r, (0.3, 0.7), (0.02, 0.1), (0.05, 0.2))
    p26_rows(r, ["blow", "avalanche"], 2)


RECIPES = RECIPES + [e_flutes, e_registers, e_seasons, e_years, e_avalanches, e_glacier, e_subterranea, e_doubling,
                     e_halo, e_curtains, e_rain, e_grain_breath, e_breathers, e_ecology, e_night, e_wild]


# The new means in the groups before, where they fit, drawn after everything else (what a preset had stays):
# kind -> the share of the group's presets that get it. The sleep concerts get the gentle kinds, gently.
P26_FX = {
    "Organs": dict(blow=0.2), "Choirs": dict(blow=0.1, season=0.1), "Strings": dict(season=0.1),
    "Bells": dict(sub=0.15, avalanche=0.1), "Glass": dict(avalanche=0.15, grain=0.1), "Keys": dict(avalanche=0.1),
    "Dark Drones": dict(sub=0.2, horizon=0.1), "Deep Space": dict(horizon=0.15), "Shimmer": dict(grain=0.15),
    "Air & Noise": dict(grain=0.2), "Ripples": dict(breather=0.3), "Gong Blooms": dict(sub=0.3),
    "Bronze Swells": dict(sub=0.25), "Pressure Pads": dict(blow=0.25), "Expressive Voices": dict(blow=0.2),
    "Snowfall": dict(grain=0.25), "Night Rain": dict(grain=0.25), "Raindrops": dict(grain=0.2),
    "Warm Drones": dict(season=0.2), "Slow Tides": dict(season=0.2), "Lingering Waves": dict(breather=0.35),
    "Planetaria": dict(season=0.2), "Celestial Mechanics": dict(season=0.2), "Event Horizons": dict(horizon=0.3),
    "Gravity Lenses": dict(horizon=0.2), "Living Storms": dict(avalanche=0.25), "Shimmer Cascades": dict(avalanche=0.2),
}


def p26_effects(r, group):
    """Phase 26 in one of the first ninety-six groups, drawn after everything else (the floor too)."""
    fx = P26_FX.get(group, {})
    gentle = group in SLEEP_GROUPS
    for kind, share in fx.items():
        if r.rng.random() >= share:
            continue
        if kind == "blow":
            set_overblow(r, (0.15, 0.35), (0.5, 2.0))   # by velocity: their pressure keeps what it moved
        elif kind == "season":
            set_seasons(r, (0.3, 0.6) if gentle else (0.4, 0.8), (900, 3600) if gentle else (120, 600))
        elif kind == "avalanche":
            set_avalanche(r, (0.4, 0.8), (0.1, 0.4), (0.4, 1.2))
        elif kind == "sub":
            set_subs(r, (0.4, 0.8), (1.0, 4.0))
        elif kind == "horizon":
            set_horizon(r, (0.4, 0.8), (2.5, 4.5), colour=False)
        elif kind == "grain":
            if gentle:
                set_grains(r, (0.2, 0.5), (0.3, 1.0), (0.3, 0.7))
            else:
                set_grains(r, (0.3, 0.7), (0.02, 0.2), (0.05, 0.3))
        elif kind == "breather":
            set_breathers(r, (0.5, 0.9), lengthen=False)


# ---- Phase 27 (16.10.2026): Talbot timbres, the phantom layer, the chime field, the dream, the premonition.

CHIME = {"Tubes": 0, "Glass": 1, "Bamboo": 2, "Bells": 3}
PHANTOM_LINE = {"Melody": 0, "Echo": 1, "Chord": 2}


def set_talbot(r, mode, depth=(0.4, 0.9), period=(20, 180)):
    """A Talbot timbre: Revival (0) falls apart and comes back whole after the period, Bloch (1) swings up and down."""
    r.set("talbot", f(r.u(*depth), 2))
    r.set("talbot_mode", mode)
    r.set("talbot_time", f(r.lg(*period), 1))
    if num(r, "tilt", 1.2) > 1.3:   # the upper harmonics a Talbot timbre brings up must be there to be heard
        r.set("tilt", f(r.u(0.8, 1.3), 2))


def set_phantom(r, line, level=(0.25, 0.6), width=(0.08, 0.2)):
    """The phantom layer: its noise's level, what it carries, how sharply."""
    r.set("phantom", f(r.u(*level), 2))
    r.set("phantom_line", PHANTOM_LINE[line])
    r.set("phantom_width", f(r.u(*width), 3))


def set_chimes(r, kind, level=(0.4, 0.85), wind=(0.35, 0.6), gusts=(0.3, 0.7), decay=(3, 10), pitch=(-0.5, 0.5)):
    """The chime field: its kind, level, wind, gusts, ring, register."""
    r.set("chimes", f(r.u(*level), 2))
    r.set("chime_kind", CHIME[kind])
    r.set("wind", f(r.u(*wind), 2))
    r.set("gusts", f(r.u(*gusts), 2))
    r.set("chime_decay", f(r.lg(*decay), 2))
    r.set("chime_pitch", f(r.u(*pitch), 2))


def set_dream(r, level=(0.4, 0.8), focus=(0.4, 0.9), drift=(0.2, 0.6), depth=(0.6, 0.95)):
    """The dream: it needs the conductor, which plays what it remembers."""
    r.set("dream", f(r.u(*level), 2))
    r.set("dream_focus", f(r.u(*focus), 2))
    r.set("dream_drift", f(r.u(*drift), 2))
    r.set("dream_depth", f(r.u(*depth), 2))
    r.set("brain_on", 1)


def set_premonition(r, depth=(0.5, 1.0), time=(3, 8)):
    """The premonition of the conductor's notes."""
    r.set("premonition", f(r.u(*depth), 2))
    r.set("premonition_time", f(r.lg(*time), 2))
    r.set("brain_on", 1)


P27_POOLS = {
    "chimes": [("lfo2", "wind", (0.08, 0.2)), ("lfo3", "gusts", (0.1, 0.2)), ("lorenz_x", "wind", (0.06, 0.15))],
    "phantom": [("lfo3", "phantom", (0.08, 0.18)), ("lfo2", "phantom_width", (0.1, 0.2))],
    "dream": [("root_age", "dream", (0.15, 0.3)), ("lfo3", "dream_focus", (0.1, 0.25))],
    "talbot": [("lfo2", "talbot", (0.1, 0.25)), ("kura2", "talbot", (0.1, 0.2))],
    "premonition": [("lfo3", "premonition", (0.1, 0.25))],
}


def p27_rows(r, kinds, count, via_p=0.2):
    """Rows onto the new knobs, their sources set slowly."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P27_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        elif src.startswith("kura"):
            setup(r, "kura")
        elif src.startswith(("lorenz", "rossler")):
            setup(r, "chaos")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


def d_phantom_choirs(r):
    based(r, "Choirs", "Sleep Concert", "Strings", "Organs", "Deep Space")
    set_phantom(r, r.pick("Melody", "Melody", "Echo", "Chord"))
    p27_rows(r, ["phantom"], 1)


def d_inner(r):
    based(r, *CALM)
    sleepy(r)
    set_phantom(r, r.pick("Melody", "Echo"), level=(0.3, 0.6))
    sleep_rows(r, ["breath", "tide"], 1)


def d_carpets(r):
    based(r, "Choirs", "Strings", "Organs", "Glass", "Shimmer", "Bells")
    set_talbot(r, 0, depth=(0.5, 1.0), period=(15, 150))
    p27_rows(r, ["talbot"], 1)


def d_bloch(r):
    based(r, "Choirs", "Strings", "Sleep Concert", "Deep Space", "Organs", "Waves")
    set_talbot(r, 1, depth=(0.5, 1.0), period=(10, 120))
    p27_rows(r, ["talbot"], 1)


def d_glass(r):
    based(r, *CALM)
    set_chimes(r, "Glass", decay=(4, 12), pitch=(-0.3, 0.7))
    p27_rows(r, ["chimes"], 1)


def d_bamboo(r):
    based(r, "Sleep Concert", "Deep Space", "Air & Noise", "Dark Drones", "Strings")
    set_chimes(r, "Bamboo", wind=(0.4, 0.65), decay=(2, 6), pitch=(-0.5, 0.3))
    p27_rows(r, ["chimes"], 1)


def d_tubes(r):
    based(r, *CALM)
    set_chimes(r, "Tubes", decay=(5, 14))
    p27_rows(r, ["chimes"], 1)


def d_temple(r):
    based(r, "Bells", "Deep Space", "Dark Drones", "Sleep Concert", "Organs")
    set_chimes(r, "Bells", wind=(0.3, 0.55), decay=(6, 16), pitch=(-0.6, 0.3))
    p27_rows(r, ["chimes"], 1)


def d_storm(r):
    based(r, "Air & Noise", "Dark Drones", "Deep Space", "Waves", "Strings")
    set_chimes(r, r.pick("Tubes", "Glass", "Bamboo", "Bells"), wind=(0.6, 0.85), gusts=(0.6, 1.0), decay=(2, 8))
    p27_rows(r, ["chimes"], 2)


def d_rooms(r):
    based(r, "Choirs", "Strings", "Sleep Concert", "Organs", "Keys", "Glass")
    set_dream(r)
    p27_rows(r, ["dream"], 1)


def d_memories(r):
    based(r, *CALM)
    sleepy(r)
    set_dream(r, level=(0.3, 0.6), drift=(0.1, 0.3), depth=(0.75, 1.0))
    sleep_rows(r, ["breath", "tide"], 1)


def d_premonitions(r):
    based(r, "Choirs", "Strings", "Organs", "Bells", "Glass", "Deep Space")
    set_premonition(r)
    if num(r, "attack", 2.0) > 3.0:   # the swell is drawn into the note: an attack too slow would leave a gap after it
        r.set("attack", f(r.u(0.5, 3.0), 3))
    p27_rows(r, ["premonition"], 1)


def d_breathing_in(r):
    based(r, *CALM)
    sleepy(r)
    set_premonition(r, depth=(0.4, 0.8), time=(6, 12))
    sleep_rows(r, ["breath"], 1)


def d_phantom_gardens(r):
    based(r, *CALM)
    set_chimes(r, r.pick("Glass", "Bells", "Tubes"), level=(0.3, 0.6), wind=(0.3, 0.5), decay=(4, 12))
    set_phantom(r, "Melody", level=(0.25, 0.5))
    p27_rows(r, ["chimes", "phantom"], 1)


def d_lucid(r):
    based(r, "Choirs", "Strings", "Sleep Concert", "Organs", "Shimmer", "Deep Space")
    set_dream(r, level=(0.35, 0.7))
    if r.rng.random() < 0.6:
        set_talbot(r, r.pick(0, 1), depth=(0.3, 0.7), period=(30, 240))
    if r.rng.random() < 0.6:
        set_premonition(r, depth=(0.4, 0.8))
    p27_rows(r, ["dream", "talbot"], 1)


def d_elsewhere(r):
    based(r, *ALL)
    kinds = []
    while len(kinds) < 2:
        kinds = [k for k in ("chimes", "phantom", "dream", "talbot", "premonition") if r.rng.random() < 0.45]
    if "chimes" in kinds:
        set_chimes(r, r.pick("Tubes", "Glass", "Bamboo", "Bells"), level=(0.3, 0.7))
    if "phantom" in kinds:
        set_phantom(r, r.pick("Melody", "Echo", "Chord"), level=(0.2, 0.5))
    if "dream" in kinds:
        set_dream(r, level=(0.3, 0.6))
    if "talbot" in kinds:
        set_talbot(r, r.pick(0, 1), depth=(0.3, 0.8))
    if "premonition" in kinds:
        set_premonition(r, depth=(0.4, 0.9))
    p27_rows(r, kinds, 2)


RECIPES = RECIPES + [d_phantom_choirs, d_inner, d_carpets, d_bloch, d_glass, d_bamboo, d_tubes, d_temple, d_storm,
                     d_rooms, d_memories, d_premonitions, d_breathing_in, d_phantom_gardens, d_lucid, d_elsewhere]


# ---- Phase 28 (16.10.2026): the weather in the wind, the bloom, the swarmalators, the physarum.

SURFACE = {"Water": 0, "Leaves": 1, "Stone": 2, "Tin Roof": 3}
FOLIAGE = {"Broadleaf": 0, "Pine": 1, "Grass": 2, "Dry Leaves": 3}
SHORE = {"Sand": 0, "Pebbles": 1, "Rocks": 2}
# The swarmalators' states (O'Keeffe): like phases gathering (J) against near ones falling into step (K).
SWARM_STATES = {"ring": ((0.7, 1.0), (-0.05, 0.05)), "sync": ((0.3, 1.0), (0.3, 1.0)),
                "splinter": ((0.7, 1.0), (-0.4, -0.1)), "turning": ((0.8, 1.0), (-1.0, -0.6)),
                "disc": ((0.2, 0.45), (-1.0, -0.8))}


def set_wind(r, wind=(0.3, 0.6), gusts=(0.3, 0.7)):
    """The wind, for the chimes and the weather."""
    r.set("wind", f(r.u(*wind), 2))
    r.set("gusts", f(r.u(*gusts), 2))


def set_rain(r, surface, level=(0.3, 0.7), rate=(150, 2500), showers=(0.3, 0.9), tune=None):
    """Rain: what it falls on, how much, how patchy, how many drops sing the scale."""
    r.set("rain", f(r.u(*level), 2))
    r.set("rain_rate", f(r.lg(*rate), 1))
    r.set("rain_surface", SURFACE[surface])
    r.set("rain_showers", f(r.u(*showers), 2))
    if tune:
        r.set("rain_tune", f(r.u(*tune), 2))


def set_leaves(r, foliage, level=(0.3, 0.7)):
    """Leaves in the wind."""
    r.set("leaves", f(r.u(*level), 2))
    r.set("foliage", FOLIAGE[foliage])


def set_surf(r, shore, level=(0.4, 0.8), swell=(7, 14), distance=(0.4, 0.8)):
    """A sea on a shore."""
    r.set("surf", f(r.u(*level), 2))
    r.set("surf_swell", f(r.u(*swell), 1))
    r.set("shore", SHORE[shore])
    r.set("surf_distance", f(r.u(*distance), 2))


def set_bloom(r, level=(0.3, 0.7), size=(0.8, 1.8), decay=(5, 20), drive=(0.3, 0.8), glide=(-0.3, 0.6)):
    """The plate everything rings."""
    r.set("bloom", f(r.u(*level), 2))
    r.set("bloom_size", f(r.u(*size), 2))
    r.set("bloom_decay", f(r.lg(*decay), 1))
    r.set("bloom_drive", f(r.u(*drive), 2))
    r.set("bloom_glide", f(r.u(*glide), 2))


def set_swarmal(r, state, depth=(0.4, 0.8), rate=(0.1, 0.8), speed=(0.5, 3.0), spread=(0.0, 0.3)):
    """The swarmalators in one of their states."""
    (jlo, jhi), (klo, khi) = SWARM_STATES[state]
    r.set("swarmal", f(r.u(*depth), 2))
    r.set("swarmal_gather", f(r.u(jlo, jhi), 2))
    r.set("swarmal_sync", f(r.u(klo, khi), 2))
    r.set("swarmal_rate", f(r.lg(*rate), 3))
    r.set("swarmal_speed", f(r.lg(*speed), 2))
    r.set("swarmal_spread", f(r.u(*spread), 2))


def set_physarum(r, share=(0.2, 0.6), trail=(2, 15), pull=(0.3, 0.7), radius=(60, 250), spring=(0.0, 0.3)):
    """The field as the physarum: its crawlers, its trail, their speed, their reach, their way home."""
    r.set("field_mode", 6)
    r.set("physarum_share", f(r.u(*share), 2))
    r.set("physarum_trail", f(r.lg(*trail), 1))
    r.set("field_strength", f(r.u(*pull), 2))
    r.set("field_radius", f(r.lg(*radius), 0))
    r.set("field_spring", f(r.u(*spring), 2))


P28_POOLS = {
    "wind": [("lfo2", "wind", (0.08, 0.2)), ("lfo3", "gusts", (0.1, 0.25))],
    "rain": [("lfo3", "rain", (0.1, 0.25)), ("lfo2", "rain_showers", (0.1, 0.2))],
    "leaves": [("lfo2", "leaves", (0.08, 0.2))],
    "surf": [("lfo3", "surf", (0.08, 0.2)), ("lfo3", "surf_distance", (0.08, 0.2))],
    "bloom": [("lfo2", "bloom_drive", (0.1, 0.25)), ("lfo3", "bloom", (0.08, 0.2))],
    "swarmal": [("lfo3", "swarmal_sync", (0.08, 0.2)), ("lfo2", "swarmal_gather", (0.08, 0.2))],
    "physarum": [("lfo2", "physarum_share", (0.08, 0.2)), ("lfo3", "field_radius", (0.08, 0.2))],
}


def p28_rows(r, kinds, count, via_p=0.2):
    """Rows onto the new knobs, their sources set slowly."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P28_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


def w_rain_water(r):
    based(r, *CALM)
    if r.rng.random() < 0.5:
        sleepy(r)
    set_rain(r, "Water", rate=(200, 3000))
    set_wind(r, wind=(0.2, 0.5))
    p28_rows(r, ["rain"], 1)


def w_tin_roofs(r):
    based(r, "Bells", "Glass", "Keys", "Strings", "Sleep Concert", "Organs")
    set_rain(r, "Tin Roof", rate=(60, 600), tune=(0.6, 1.0))
    set_wind(r, wind=(0.2, 0.5))
    p28_rows(r, ["rain"], 1)


def w_forest_rain(r):
    based(r, *CALM)
    if r.rng.random() < 0.4:
        sleepy(r)
    set_rain(r, "Leaves", rate=(400, 4000))
    set_leaves(r, r.pick("Broadleaf", "Grass"), level=(0.2, 0.5))
    set_wind(r, wind=(0.3, 0.6))
    p28_rows(r, ["rain", "leaves"], 1)


def w_stone_gardens(r):
    based(r, "Bells", "Glass", "Deep Space", "Sleep Concert", "Strings", "Organs")
    set_rain(r, "Stone", rate=(40, 400), showers=(0.5, 1.0))
    if r.rng.random() < 0.4:
        set_chimes(r, r.pick("Bells", "Tubes", "Bamboo"), level=(0.25, 0.5))
    set_wind(r, wind=(0.2, 0.45))
    p28_rows(r, ["rain", "wind"], 1)


def w_rustling(r):
    based(r, *ALL)
    set_leaves(r, "Broadleaf", level=(0.35, 0.75))
    set_wind(r, wind=(0.4, 0.75), gusts=(0.4, 0.9))
    p28_rows(r, ["leaves", "wind"], 1)


def w_pine(r):
    based(r, "Deep Space", "Dark Drones", "Choirs", "Strings", "Air & Noise", "Organs", "Shepard & Tides")
    set_leaves(r, "Pine", level=(0.35, 0.75))
    set_wind(r, wind=(0.5, 0.85), gusts=(0.3, 0.8))
    p28_rows(r, ["leaves", "wind"], 1)


def w_seashores(r):
    based(r, *CALM)
    if r.rng.random() < 0.5:
        sleepy(r)
    set_surf(r, "Sand")
    set_wind(r, wind=(0.2, 0.55))
    p28_rows(r, ["surf"], 1)


def w_pebbles(r):
    based(r, *CALM)
    set_surf(r, "Pebbles", distance=(0.3, 0.7))
    set_wind(r, wind=(0.3, 0.6))
    p28_rows(r, ["surf"], 1)


def w_storm_coasts(r):
    based(r, "Air & Noise", "Dark Drones", "Deep Space", "Waves", "Strings")
    set_surf(r, "Rocks", level=(0.5, 0.9), swell=(9, 18))
    set_wind(r, wind=(0.65, 0.95), gusts=(0.6, 1.0))
    if r.rng.random() < 0.6:
        set_rain(r, r.pick("Water", "Stone"), level=(0.3, 0.6), rate=(1500, 8000), showers=(0.6, 1.0))
    elif r.rng.random() < 0.5:
        set_leaves(r, "Dry Leaves", level=(0.3, 0.6))
    p28_rows(r, ["surf", "wind", "rain"], 2)


def w_tamtam(r):
    based(r, "Bells", "Glass", "Keys", "Shimmer", "Deep Space", "Dark Drones")
    set_bloom(r, drive=(0.4, 0.9), glide=(-0.4, 0.6))
    p28_rows(r, ["bloom"], 1)


def w_thunder(r):
    based(r, "Dark Drones", "Deep Space", "Air & Noise", "Organs", "Strings")
    set_bloom(r, level=(0.4, 0.8), size=(1.5, 2.0), decay=(10, 40), drive=(0.6, 1.0), glide=(-0.6, 0.2))
    if r.rng.random() < 0.3:
        set_surf(r, "Rocks", level=(0.3, 0.6))
        set_wind(r, wind=(0.5, 0.8))
    p28_rows(r, ["bloom"], 1)


def w_swarm_rings(r):
    based(r, "Choirs", "Strings", "Organs", "Glass", "Shimmer", "Sleep Concert", "Deep Space", "Bells")
    set_swarmal(r, "ring")
    p28_rows(r, ["swarmal"], 1)


def w_fireflies(r):
    based(r, *ALL)
    set_swarmal(r, r.pick("sync", "splinter", "turning", "disc"), rate=(0.3, 2.0))
    p28_rows(r, ["swarmal"], 1)


def w_slime(r):
    based(r, "Choirs", "Strings", "Organs", "Glass", "Shimmer", "Deep Space", "Bells")
    set_physarum(r)
    p28_rows(r, ["physarum"], 1)


def w_mycelium(r):
    based(r, *CALM)
    sleepy(r)
    set_physarum(r, share=(0.15, 0.4), trail=(5, 25), pull=(0.2, 0.5), radius=(40, 150), spring=(0.05, 0.3))
    sleep_rows(r, ["breath", "tide"], 1)


def w_weather_gardens(r):
    based(r, *ALL)
    kinds = []
    while len(kinds) < 2:
        kinds = [k for k in ("rain", "leaves", "surf", "bloom", "swarmal", "physarum") if r.rng.random() < 0.4]
    if "rain" in kinds:
        set_rain(r, r.pick("Water", "Leaves", "Stone", "Tin Roof"), level=(0.25, 0.6), tune=(0.0, 0.8))
    if "leaves" in kinds:
        set_leaves(r, r.pick("Broadleaf", "Pine", "Grass", "Dry Leaves"), level=(0.25, 0.6))
    if "surf" in kinds:
        set_surf(r, r.pick("Sand", "Pebbles", "Rocks"), level=(0.3, 0.7))
    if "bloom" in kinds:
        set_bloom(r, level=(0.25, 0.6))
    if "swarmal" in kinds:
        set_swarmal(r, r.pick("ring", "sync", "splinter", "turning"))
    if "physarum" in kinds:
        set_physarum(r, share=(0.15, 0.45))
    if {"rain", "leaves", "surf"} & set(kinds):
        set_wind(r)
    p28_rows(r, kinds, 2)


RECIPES = RECIPES + [w_rain_water, w_tin_roofs, w_forest_rain, w_stone_gardens, w_rustling, w_pine, w_seashores,
                     w_pebbles, w_storm_coasts, w_tamtam, w_thunder, w_swarm_rings, w_fireflies, w_slime, w_mycelium,
                     w_weather_gardens]


# ---- Phase 29 (16.10.2026): the wave room, the topological halo, the quantum walk.

TURN = {"Counter-clockwise": 0, "Clockwise": 1}


def set_room(r, level=(0.4, 0.9), size=(0.4, 1.0), absorb=(0.1, 0.6), walk=(0.2, 0.7)):
    """The wave room: its level, size, walls, the listener's place."""
    r.set("wave_room", f(r.u(*level), 2))
    r.set("room_size", f(r.u(*size), 2))
    r.set("room_absorb", f(r.u(*absorb), 2))
    r.set("room_walk", f(r.u(*walk), 2))


def set_halo(r, level=(0.4, 0.9), speed=(6, 30), topology=(0.0, 0.2), disorder=(0.0, 0.3), turn=None):
    """The topological halo: its level, once round, topology, disorder, which way."""
    r.set("halo", f(r.u(*level), 2))
    r.set("halo_speed", f(r.lg(*speed), 1))
    r.set("halo_topology", f(r.u(*topology), 2))
    r.set("halo_disorder", f(r.u(*disorder), 2))
    r.set("halo_turn", TURN[turn or r.pick("Counter-clockwise", "Clockwise")])


def set_quantum(r, amount=(0.6, 1.0), time=(40, 240), spread=(0.1, 0.7)):
    """The quantum walk on the Tonnetz: it needs the conductor, whose root it moves."""
    r.set("quantum", f(r.u(*amount), 2))
    r.set("quantum_time", f(r.lg(*time), 1))
    r.set("quantum_spread", f(r.u(*spread), 2))
    r.set("brain_on", 1)


P29_POOLS = {
    "room": [("lfo2", "room_walk", (0.15, 0.35)), ("lfo3", "room_absorb", (0.08, 0.2))],
    "halo": [("lfo3", "halo_speed", (0.1, 0.25)), ("lfo2", "halo_disorder", (0.1, 0.3))],
    "quantum": [("lfo3", "quantum_spread", (0.1, 0.3))],
}


def p29_rows(r, kinds, count, via_p=0.2):
    """Rows onto the new knobs, their sources set slowly."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P29_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


def z_chapel(r):
    based(r, "Choirs", "Organs", "Sleep Concert", "Strings", "Bells")
    set_room(r, size=(0.35, 0.6), absorb=(0.0, 0.25))
    p29_rows(r, ["room"], 1)


def z_stone(r):
    based(r, "Choirs", "Organs", "Deep Space", "Dark Drones", "Bells", "Strings")
    set_room(r, size=(0.8, 1.0), absorb=(0.0, 0.2))
    p29_rows(r, ["room"], 1)


def z_curtained(r):
    based(r, "Keys", "Strings", "Glass", "Sleep Concert", "Choirs")
    set_room(r, level=(0.3, 0.7), size=(0.3, 0.55), absorb=(0.5, 0.95))
    p29_rows(r, ["room"], 1)


def z_walking(r):
    based(r, *CALM)
    set_room(r, walk=(0.3, 0.6))
    setup(r, "wander")
    r.row("lfo2", "room_walk", round(r.u(0.25, 0.45), 3))
    p29_rows(r, ["room"], 1)


def z_standing(r):
    based(r, "Dark Drones", "Deep Space", "Organs", "Air & Noise", "Shepard & Tides")
    set_room(r, level=(0.6, 1.0), size=(0.5, 0.9), absorb=(0.0, 0.15))
    p29_rows(r, ["room"], 1)


def z_halo_rings(r):
    based(r, "Choirs", "Strings", "Glass", "Bells", "Shimmer", "Organs", "Keys")
    set_halo(r, turn="Counter-clockwise")
    p29_rows(r, ["halo"], 1)


def z_counter(r):
    based(r, "Glass", "Bells", "Keys", "Shimmer", "Strings", "Pendulums")
    set_halo(r, speed=(4, 15), turn="Clockwise")
    p29_rows(r, ["halo"], 1)


def z_edge(r):
    based(r, *ALL)
    set_halo(r, disorder=(0.4, 1.0))
    p29_rows(r, ["halo"], 1)


def z_still(r):
    based(r, "Choirs", "Strings", "Sleep Concert", "Deep Space", "Organs", "Glass")
    set_halo(r, topology=(0.6, 1.0))
    p29_rows(r, ["halo"], 1)


def z_halo_chapels(r):
    based(r, "Choirs", "Organs", "Bells", "Glass", "Strings")
    set_halo(r, level=(0.3, 0.7))
    set_room(r, level=(0.3, 0.7), absorb=(0.05, 0.4))
    p29_rows(r, ["halo", "room"], 1)


def z_quantum(r):
    based(r, "Choirs", "Strings", "Organs", "Keys", "Glass", "Sleep Concert")
    set_quantum(r, time=(30, 150))
    p29_rows(r, ["quantum"], 1)


def z_interference(r):
    based(r, *CALM)
    sleepy(r)
    set_quantum(r, time=(120, 480), spread=(0.4, 1.0))
    sleep_rows(r, ["breath", "tide"], 1)


def z_tonnetz(r):
    based(r, "Choirs", "Strings", "Organs", "Deep Space", "Dark Drones", "Bells")
    set_quantum(r, spread=(0.0, 0.35))
    p29_rows(r, ["quantum"], 1)


def z_quantum_halos(r):
    based(r, "Glass", "Bells", "Choirs", "Strings", "Shimmer")
    set_quantum(r, time=(40, 180))
    set_halo(r, level=(0.35, 0.8))
    p29_rows(r, ["quantum", "halo"], 1)


def z_resonant(r):
    based(r, "Bells", "Dark Drones", "Deep Space", "Organs", "Glass")
    set_room(r, level=(0.4, 0.8))
    if r.rng.random() < 0.6:
        set_bloom(r, level=(0.25, 0.55))
    p29_rows(r, ["room"], 1)


def z_topologies(r):
    based(r, *ALL)
    kinds = []
    while len(kinds) < 2:
        kinds = [k for k in ("room", "halo", "quantum") if r.rng.random() < 0.6]
    if "room" in kinds:
        set_room(r, level=(0.3, 0.7))
    if "halo" in kinds:
        set_halo(r, level=(0.3, 0.7), topology=(0.0, 0.6), disorder=(0.0, 0.6))
    if "quantum" in kinds:
        set_quantum(r)
    if r.rng.random() < 0.3:
        set_swarmal(r, r.pick("ring", "splinter"), depth=(0.3, 0.6))
    p29_rows(r, kinds, 2)


RECIPES = RECIPES + [z_chapel, z_stone, z_curtained, z_walking, z_standing, z_halo_rings, z_counter, z_edge, z_still,
                     z_halo_chapels, z_quantum, z_interference, z_tonnetz, z_quantum_halos, z_resonant, z_topologies]

# ---- Phase 30 (16.10.2026): the night -- the Aeolian harp, thunder, the singing ice --, streams and Risset's rhythm,
# the night arc, the headset.

STREAMS = {"Odd & Even": 0, "By Three": 1, "Registers": 2, "Members": 3}
RISSET_WAY = {"Slowing": 0, "Quickening": 1}


def set_harp(r, level=(0.4, 0.85), gauge=(0.2, 0.8), wind=(0.35, 0.75), gusts=(0.3, 0.8)):
    """The Aeolian harp in the wind: its level, its octave (mostly as tuned), its gauge, and the wind it stands in."""
    r.set("harp", f(r.u(*level), 2))
    r.set("harp_pitch", r.pick(-1, 0, 0, 0, 1))
    r.set("harp_gauge", f(r.u(*gauge), 2))
    set_wind(r, wind=wind, gusts=gusts)


def set_thunder(r, level=(0.3, 0.8), distance=(1.0, 6.0), rumble=(0.3, 0.9)):
    """A thunderstorm: how often it strikes, how far off, how it rolls."""
    r.set("thunder", f(r.u(*level), 2))
    r.set("thunder_distance", f(r.lg(*distance), 2))
    r.set("thunder_rumble", f(r.u(*rumble), 2))


def set_ice(r, level=(0.4, 0.85), thickness=(0.05, 0.25), cold=(0.2, 0.7)):
    """The singing ice: its level, its thickness, the cold that cracks it."""
    r.set("ice", f(r.u(*level), 2))
    r.set("ice_thickness", f(r.lg(*thickness), 3))
    r.set("ice_cold", f(r.u(*cold), 2))


def set_streams(r, kind, depth=(0.4, 0.9), rate=(0.5, 4.0), fusion=(0.0, 0.3)):
    """Streams: how the partials part, how much and how fast they move, how fused they are."""
    r.set("streams", STREAMS[kind])
    r.set("stream_depth", f(r.u(*depth), 2))
    r.set("stream_rate", f(r.lg(*rate), 2))
    r.set("fusion", f(r.u(*fusion), 2))


def set_risset(r, way, depth=(0.4, 0.8), rate=(0.6, 3.0), time=(20, 120)):
    """Risset's rhythm: how deep it pulses, its middle tempo, an octave's time, which way."""
    r.set("risset", f(r.u(*depth), 2))
    r.set("risset_rate", f(r.lg(*rate), 2))
    r.set("risset_time", f(r.lg(*time), 1))
    r.set("risset_way", RISSET_WAY[way])


def set_night(r, arc=(0.5, 1.0)):
    """The night arc from the real sun."""
    r.set("night_arc", f(r.u(*arc), 2))


def set_headset(r, hands=(0.5, 1.0)):
    """The headset in the cloud: the binaural cloud held in the room as the head turns, the hands reaching in."""
    r.set("binaural", 1)
    r.set("head_tracking", 1)
    r.set("vr_hands", f(r.u(*hands), 2))


P30_POOLS = {
    "harp": [("lfo2", "harp_gauge", (0.1, 0.3)), ("lfo3", "wind", (0.1, 0.25))],
    "thunder": [("lfo3", "thunder", (0.1, 0.3)), ("lightning", "brightness", (0.1, 0.3))],
    "ice": [("lfo3", "ice_cold", (0.1, 0.3)), ("lfo2", "ice_thickness", (0.05, 0.15))],
    "streams": [("lfo2", "fusion", (0.2, 0.45)), ("lfo3", "stream_depth", (0.1, 0.3))],
    "risset": [("lfo3", "risset", (0.1, 0.25))],
    "night": [("night", "cutoff", (-0.3, -0.1)), ("night", "far_level", (0.1, 0.25))],
    "headset": [("lfo3", "vr_hands", (0.1, 0.25))],
}


def p30_rows(r, kinds, count, via_p=0.2):
    """Rows onto the new knobs, their sources set slowly (the night's own sources need no setup)."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P30_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


def n_harps(r):
    based(r, "Choirs", "Strings", "Glass", "Air & Noise", "Sleep Concert", "Deep Space", "Shimmer")
    set_harp(r)
    p30_rows(r, ["harp"], 1)


def n_harp_gardens(r):
    based(r, *CALM)
    set_harp(r, level=(0.35, 0.7), wind=(0.3, 0.6))
    if r.rng.random() < 0.6:
        set_leaves(r, r.pick("Broadleaf", "Pine", "Grass"), level=(0.2, 0.5))
    if r.rng.random() < 0.4:
        set_chimes(r, r.pick("Tubes", "Glass", "Bamboo", "Bells"), level=(0.25, 0.55), wind=(0.3, 0.6))
    p30_rows(r, ["harp"], 1)


def n_distant(r):
    based(r, "Dark Drones", "Deep Space", "Sleep Concert", "Organs", "Strings", "Choirs")
    if r.rng.random() < 0.5:
        sleepy(r)
    set_thunder(r, level=(0.3, 0.6), distance=(4.0, 10.0), rumble=(0.5, 1.0))
    p30_rows(r, ["thunder"], 1)


def n_summer(r):
    based(r, *ALL)
    set_thunder(r, distance=(1.0, 4.0))
    set_rain(r, r.pick("Water", "Leaves", "Stone", "Tin Roof"), level=(0.3, 0.6), rate=(800, 6000), showers=(0.5, 1.0))
    set_wind(r, wind=(0.4, 0.75), gusts=(0.5, 0.9))
    p30_rows(r, ["thunder"], 1)


def n_rolling(r):
    based(r, "Dark Drones", "Deep Space", "Organs", "Air & Noise", "Strings")
    set_thunder(r, level=(0.5, 0.9), distance=(1.5, 5.0), rumble=(0.7, 1.0))
    p30_rows(r, ["thunder"], 1)


def n_lakes(r):
    based(r, "Glass", "Shimmer", "Choirs", "Deep Space", "Bells", "Sleep Concert", "Strings")
    set_ice(r)
    p30_rows(r, ["ice"], 1)


def n_frozen(r):
    based(r, *CALM)
    sleepy(r)
    set_ice(r, level=(0.3, 0.6), thickness=(0.08, 0.3), cold=(0.1, 0.4))
    sleep_rows(r, ["breath", "tide"], 1)


def n_thin_ice(r):
    based(r, "Glass", "Shimmer", "Air & Noise", "Bells", "Keys")
    set_ice(r, level=(0.5, 0.9), thickness=(0.03, 0.08), cold=(0.5, 0.9))
    p30_rows(r, ["ice"], 1)


def n_twin(r):
    based(r, "Choirs", "Strings", "Organs", "Glass", "Keys", "Air & Noise")
    set_streams(r, "Odd & Even", fusion=(0.0, 0.2))
    p30_rows(r, ["streams"], 1)


def n_fusion(r):
    based(r, "Choirs", "Organs", "Strings", "Sleep Concert", "Shimmer")
    set_streams(r, r.pick("Odd & Even", "By Three", "Registers"), fusion=(0.3, 0.7))
    setup(r, "wander")
    r.row("lfo2", "fusion", round(r.u(0.3, 0.5), 3))
    p30_rows(r, ["streams"], 1)


def n_parting(r):
    based(r, "Air & Noise", "Shimmer", "Deep Space", "Glass", "Choirs")
    set_streams(r, "Members", depth=(0.3, 0.7), rate=(0.2, 1.5), fusion=(0.0, 0.4))
    p30_rows(r, ["streams"], 1)


def n_ritardando(r):
    based(r, *CALM)
    if r.rng.random() < 0.5:
        sleepy(r)
    set_risset(r, "Slowing")
    p30_rows(r, ["risset"], 1)


def n_accelerando(r):
    based(r, "Glass", "Keys", "Bells", "Pendulums", "Shimmer", "Strings", "Air & Noise")
    set_risset(r, "Quickening", rate=(1.0, 4.0))
    p30_rows(r, ["risset"], 1)


def n_arcs(r):
    based(r, *CALM)
    if r.rng.random() < 0.5:
        sleepy(r)
    set_night(r)
    p30_rows(r, ["night"], 1)


def n_inside(r):
    based(r, "Choirs", "Strings", "Glass", "Shimmer", "Deep Space", "Organs", "Bells")
    set_headset(r)
    world = r.pick("halo", "room", "physarum", "wind")
    if world == "halo":
        set_halo(r, level=(0.3, 0.7))
    elif world == "room":
        set_room(r, level=(0.3, 0.7))
    elif world == "physarum":
        set_physarum(r, share=(0.2, 0.5))
    else:
        set_chimes(r, r.pick("Tubes", "Glass", "Bamboo", "Bells"), level=(0.25, 0.55))
        if r.rng.random() < 0.5:
            set_leaves(r, r.pick("Broadleaf", "Pine", "Grass"), level=(0.2, 0.45))
    p30_rows(r, ["headset"], 1)


def n_night_weather(r):
    based(r, *ALL)
    kinds = []
    while len(kinds) < 2:
        kinds = [k for k in ("harp", "thunder", "ice", "streams", "risset", "night") if r.rng.random() < 0.4]
    if "harp" in kinds:
        set_harp(r, level=(0.3, 0.65))
    if "thunder" in kinds:
        set_thunder(r, level=(0.25, 0.6), distance=(2.0, 8.0))
    if "ice" in kinds:
        set_ice(r, level=(0.3, 0.65))
    if "streams" in kinds:
        set_streams(r, r.pick("Odd & Even", "By Three", "Registers", "Members"), depth=(0.3, 0.7), fusion=(0.0, 0.6))
    if "risset" in kinds:
        set_risset(r, r.pick("Slowing", "Slowing", "Quickening"), depth=(0.3, 0.6))
    if "night" in kinds:
        set_night(r, arc=(0.4, 0.9))
    p30_rows(r, kinds, 2)


RECIPES = RECIPES + [n_harps, n_harp_gardens, n_distant, n_summer, n_rolling, n_lakes, n_frozen, n_thin_ice, n_twin,
                     n_fusion, n_parting, n_ritardando, n_accelerando, n_arcs, n_inside, n_night_weather]

# ---- Phase 31 (16.10.2026): the night chorus, the time mirror.

CHORUS_KIND = {"Meadow": 0, "Treetops": 1, "Pond": 2, "Summer Night": 3}


def set_chorus(r, kind, level=(0.35, 0.8), warmth=(14, 26), sync=(0.2, 0.8), tune=(0.0, 0.3)):
    """The night chorus: who calls, how loud, how warm the night, how far they answer, how tuned."""
    r.set("chorus", f(r.u(*level), 2))
    r.set("chorus_kind", CHORUS_KIND[kind])
    r.set("chorus_warmth", f(r.u(*warmth), 1))
    r.set("chorus_sync", f(r.u(*sync), 2))
    r.set("chorus_tune", f(r.u(*tune), 2))


def set_mirror(r, level=(0.5, 1.0), time=(2.0, 5.0), room=True):
    """The time mirror in the wave room (which it needs: set as well unless the recipe set it)."""
    if room and float(r.p.get("wave_room", 0)) <= 0.0:
        set_room(r, level=(0.35, 0.75))
    r.set("mirror", f(r.u(*level), 2))
    r.set("mirror_time", f(r.u(*time), 2))


P31_POOLS = {
    "chorus": [("lfo3", "chorus_warmth", (0.1, 0.25)), ("lfo2", "chorus_sync", (0.15, 0.35)),
               ("night", "chorus", (0.2, 0.4))],
    "mirror": [("lfo3", "mirror", (0.1, 0.3)), ("lfo2", "mirror_time", (0.1, 0.25))],
}


def p31_rows(r, kinds, count, via_p=0.2):
    """Rows onto the new knobs, their sources set slowly (the night's own sources need no setup)."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P31_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


def k_meadows(r):
    based(r, *CALM)
    if r.rng.random() < 0.4:
        sleepy(r)
    set_chorus(r, "Meadow")
    p31_rows(r, ["chorus"], 1)


def k_treetops(r):
    based(r, "Glass", "Shimmer", "Strings", "Air & Noise", "Deep Space", "Choirs")
    set_chorus(r, "Treetops")
    p31_rows(r, ["chorus"], 1)


def k_ponds(r):
    based(r, *CALM)
    if r.rng.random() < 0.4:
        sleepy(r)
    set_chorus(r, "Pond")
    p31_rows(r, ["chorus"], 1)


def k_summer(r):
    based(r, *ALL)
    set_chorus(r, "Summer Night", warmth=(18, 27))
    p31_rows(r, ["chorus"], 1)


def k_warm(r):
    based(r, "Strings", "Choirs", "Glass", "Keys", "Shimmer", "Organs")
    set_chorus(r, r.pick("Meadow", "Treetops", "Summer Night"), warmth=(24, 30))
    p31_rows(r, ["chorus"], 1)


def k_cool(r):
    based(r, *CALM)
    sleepy(r)
    set_chorus(r, r.pick("Meadow", "Pond", "Summer Night"), level=(0.3, 0.6), warmth=(6, 12))
    if r.rng.random() < 0.5:
        set_night(r, arc=(0.4, 0.9))
    sleep_rows(r, ["breath", "tide"], 1)


def k_answering(r):
    based(r, "Choirs", "Strings", "Organs", "Glass", "Bells")
    set_chorus(r, r.pick("Meadow", "Treetops", "Pond"), sync=(0.8, 1.0))
    p31_rows(r, ["chorus"], 1)


def k_tuned(r):
    based(r, "Glass", "Bells", "Keys", "Choirs", "Strings", "Shimmer")
    set_chorus(r, r.pick("Meadow", "Treetops", "Pond", "Summer Night"), tune=(0.6, 1.0))
    p31_rows(r, ["chorus"], 1)


def k_mirrors(r):
    based(r, "Choirs", "Strings", "Organs", "Glass", "Bells", "Keys")
    set_mirror(r)
    p31_rows(r, ["mirror"], 1)


def k_reverse_halls(r):
    based(r, "Choirs", "Organs", "Strings", "Dark Drones", "Deep Space")
    set_room(r, size=(0.8, 1.0), absorb=(0.0, 0.3))
    set_mirror(r, time=(3.0, 6.0), room=False)
    p31_rows(r, ["mirror"], 1)


def k_mirror_chapels(r):
    based(r, "Choirs", "Bells", "Glass", "Sleep Concert", "Strings")
    set_room(r, size=(0.3, 0.6), absorb=(0.05, 0.4))
    set_mirror(r, time=(1.5, 3.0), room=False)
    p31_rows(r, ["mirror"], 1)


def k_converging(r):
    based(r, "Glass", "Bells", "Choirs", "Strings", "Shimmer")
    set_halo(r, level=(0.3, 0.7))
    set_mirror(r, level=(0.4, 0.8))
    p31_rows(r, ["mirror"], 1)


def k_storm(r):
    based(r, *ALL)
    set_chorus(r, r.pick("Pond", "Summer Night"), level=(0.3, 0.65))
    set_thunder(r, level=(0.25, 0.6), distance=(2.5, 8.0))
    set_rain(r, r.pick("Water", "Leaves"), level=(0.25, 0.55), rate=(400, 3000), showers=(0.4, 0.9))
    set_wind(r, wind=(0.3, 0.6))
    p31_rows(r, ["chorus"], 1)


def k_lake(r):
    based(r, *CALM)
    set_chorus(r, "Pond", level=(0.3, 0.65))
    if r.rng.random() < 0.6:
        set_harp(r, level=(0.25, 0.55), wind=(0.25, 0.5))
    else:
        set_surf(r, "Sand", level=(0.25, 0.5), distance=(0.6, 0.9))
        set_wind(r, wind=(0.2, 0.45))
    p31_rows(r, ["chorus"], 1)


def k_concerts(r):
    based(r, *CALM)
    if r.rng.random() < 0.5:
        sleepy(r)
    set_chorus(r, r.pick("Meadow", "Treetops", "Pond", "Summer Night"), level=(0.3, 0.65))
    set_night(r, arc=(0.4, 0.9))
    if r.rng.random() < 0.5:
        set_risset(r, "Slowing", depth=(0.2, 0.5))
    p31_rows(r, ["chorus"], 1)


def k_nocturnes(r):
    based(r, *ALL)
    kinds = []
    while len(kinds) < 2:
        kinds = [k for k in ("chorus", "mirror", "harp", "ice", "streams", "thunder") if r.rng.random() < 0.4]
    if "chorus" in kinds:
        set_chorus(r, r.pick("Meadow", "Treetops", "Pond", "Summer Night"), level=(0.25, 0.6))
    if "mirror" in kinds:
        set_mirror(r, level=(0.3, 0.7))
    if "harp" in kinds:
        set_harp(r, level=(0.25, 0.6))
    if "ice" in kinds:
        set_ice(r, level=(0.25, 0.6))
    if "streams" in kinds:
        set_streams(r, r.pick("Odd & Even", "Registers", "Members"), depth=(0.3, 0.6), fusion=(0.0, 0.6))
    if "thunder" in kinds:
        set_thunder(r, level=(0.2, 0.5), distance=(4.0, 10.0))
    p31_rows(r, [k for k in kinds if k in ("chorus", "mirror")] or ["chorus"], 2)


RECIPES = RECIPES + [k_meadows, k_treetops, k_ponds, k_summer, k_warm, k_cool, k_answering, k_tuned, k_mirrors,
                     k_reverse_halls, k_mirror_chapels, k_converging, k_storm, k_lake, k_concerts, k_nocturnes]

# ---- Phase 32 (16.10.2026): the floor. After the bass audit (the conductor on, the share of the power under 150 Hz):
# a floor under every preset, and sixteen groups of deep floors -- organ points, pressure, sub octaves, fifths.


def set_floor(r, floor=(0.45, 0.8), foundation=(0.6, 0.95), pedal=None, pressure=None, rate=(0.04, 0.3), sub=None,
              fifth=None, breath=None):
    """The floor: the conductor on, its foundation, Floor's share, and what stands beside it."""
    r.set("brain_on", 1)
    r.set("brain_foundation", f(r.u(*foundation), 2))
    r.set("floor", f(r.u(*floor), 2))
    if pedal:
        r.set("pedal", f(r.u(*pedal), 2))
    if pressure:
        r.set("pressure", f(r.u(*pressure), 2))
        r.set("pressure_rate", f(r.lg(*rate), 3))
        if float(num(r, "motion_depth", 1.0)) > 0.4:   # the clouds' breathing would cover the beat
            r.set("motion_depth", f(r.u(0.15, 0.4), 2))
    if sub:
        r.set("floor_sub", f(r.u(*sub), 2))
    if fifth:
        r.set("floor_fifth", f(r.u(*fifth), 2))
    if breath:
        r.set("floor_breath", f(r.u(*breath), 2))


def low_register(r, low=(31, 38), high=(55, 67)):
    """The conductor deep: its register from low to high."""
    r.set("brain_low", int(r.u(*low)))
    r.set("brain_high", int(r.u(*high)))


P32_POOLS = {
    "floor": [("lfo3", "floor_sub", (0.1, 0.3)), ("lfo3", "floor_fifth", (0.1, 0.25)), ("night", "pressure", (0.1, 0.3)),
              ("lfo2", "pressure_rate", (0.1, 0.25)), ("lfo3", "floor", (0.1, 0.25))],
}


def p32_rows(r, count, via_p=0.2):
    """Rows onto the floor's knobs, their sources set slowly."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P32_POOLS["floor"])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


DARK = ("Dark Drones", "Deep Space", "Organs", "Choirs", "Sleep Concert", "Strings")


def u_organ_points(r):
    based(r, "Organs", "Choirs", "Dark Drones", "Strings")
    set_floor(r, pedal=(1.0, 1.0), fifth=(0.3, 0.6) if r.rng.random() < 0.4 else None)
    p32_rows(r, 1)


def u_pressure(r):
    based(r, "Dark Drones", "Deep Space", "Organs", "Sleep Concert")
    set_floor(r, pressure=(0.5, 1.0))
    p32_rows(r, 1)


def u_sub_abysses(r):
    based(r, "Dark Drones", "Deep Space")
    low_register(r)
    set_floor(r, sub=(0.6, 1.0), breath=(0.2, 0.7))
    p32_rows(r, 1)


def u_fifth_pillars(r):
    based(r, "Organs", "Strings", "Choirs", "Bells")
    set_floor(r, fifth=(0.5, 0.9), sub=(0.2, 0.5) if r.rng.random() < 0.5 else None)
    p32_rows(r, 1)


def u_breathing(r):
    based(r, *CALM)
    if r.rng.random() < 0.5:
        sleepy(r)
    set_floor(r, sub=(0.4, 0.8), fifth=(0.3, 0.7), breath=(0.6, 1.0))
    p32_rows(r, 1)


def u_cathedral(r):
    based(r, "Organs", "Choirs")
    set_floor(r, pedal=(0.6, 1.0), fifth=(0.3, 0.6))
    set_hall(r, level=(0.35, 0.55), decay=(25, 50))
    p32_rows(r, 1)


def u_abyssal(r):
    based(r, "Dark Drones", "Deep Space", "Air & Noise")
    low_register(r)
    set_floor(r, sub=(0.5, 0.9), pressure=(0.3, 0.7))
    p32_rows(r, 1)


def u_monoliths(r):
    based(r, "Dark Drones", "Organs", "Deep Space")
    r.set("filter_model", 3)   # LP24: dark, the floor kept under it
    r.set("cutoff", f(r.lg(150, 450), 0))
    set_floor(r, pedal=(1.0, 1.0), pressure=(0.4, 0.8), sub=(0.3, 0.7))
    p32_rows(r, 1)


def u_iron(r):
    based(r, "Bells", "Glass", "Shimmer")
    set_floor(r, pedal=(0.7, 1.0), fifth=(0.4, 0.8))
    p32_rows(r, 1)


def u_tectonic(r):
    based(r, "Dark Drones", "Deep Space")
    set_floor(r, pressure=(0.6, 1.0), rate=(0.03, 0.12), sub=(0.3, 0.7))
    set_thunder(r, level=(0.2, 0.45), distance=(6.0, 12.0), rumble=(0.6, 1.0))
    p32_rows(r, 1)


def u_caverns(r):
    based(r, "Dark Drones", "Choirs", "Organs", "Deep Space")
    set_room(r, size=(0.7, 1.0), absorb=(0.0, 0.3))
    set_floor(r, sub=(0.3, 0.7))
    p32_rows(r, 1)


def u_undertow(r):
    based(r, *CALM)
    set_risset(r, "Slowing", depth=(0.3, 0.6))
    set_floor(r, pedal=(0.5, 0.9), pressure=(0.2, 0.6))
    p32_rows(r, 1)


def u_low_chapels(r):
    based(r, "Choirs", "Sleep Concert", "Strings")
    set_room(r, size=(0.3, 0.6), absorb=(0.1, 0.4))
    set_floor(r, pedal=(0.4, 1.0), fifth=(0.2, 0.5), breath=(0.3, 0.8))
    p32_rows(r, 1)


def u_night_pressure(r):
    based(r, *CALM)
    set_night(r, arc=(0.5, 1.0))
    set_floor(r, pressure=(0.4, 0.9), sub=(0.3, 0.7))
    if r.rng.random() < 0.3:
        set_chorus(r, r.pick("Meadow", "Pond"), level=(0.2, 0.4), warmth=(8, 16))
    p32_rows(r, 1)


def u_deep_bells(r):
    based(r, "Bells", "Glass", "Keys")
    set_floor(r, sub=(0.5, 0.9), fifth=(0.3, 0.6), breath=(0.3, 0.8))
    p32_rows(r, 1)


def u_floors_storms(r):
    based(r, *DARK)
    set_floor(r, pedal=(0.5, 1.0) if r.rng.random() < 0.5 else None, pressure=(0.3, 0.8),
              sub=(0.3, 0.7) if r.rng.random() < 0.5 else None)
    set_thunder(r, level=(0.25, 0.6), distance=(2.0, 8.0))
    if r.rng.random() < 0.6:
        set_rain(r, r.pick("Water", "Leaves", "Stone", "Tin Roof"), level=(0.25, 0.5), rate=(400, 3000))
        set_wind(r, wind=(0.3, 0.6))
    p32_rows(r, 1)


RECIPES = RECIPES + [u_organ_points, u_pressure, u_sub_abysses, u_fifth_pillars, u_breathing, u_cathedral, u_abyssal,
                     u_monoliths, u_iron, u_tectonic, u_caverns, u_undertow, u_low_chapels, u_night_pressure,
                     u_deep_bells, u_floors_storms]

# ---- Phase 33 (16.10.2026): space -- a star's oscillations, a black hole in the field, mergers, the redshift hall.

STAR_KIND = {"Sun": 0, "Red Giant": 1, "White Dwarf": 2}


def set_star(r, kind, level=(0.4, 0.8), age=(0.1, 0.9), spin=(0.1, 0.6), pitch=(-3.0, -1.0)):
    """A star: which, how loud, how old, how fast it turns, its spacing against the root."""
    r.set("star", f(r.u(*level), 2))
    r.set("star_kind", STAR_KIND[kind])
    r.set("star_age", f(r.u(*age), 2))
    r.set("star_spin", f(r.u(*spin), 2))
    r.set("star_pitch", f(r.u(*pitch), 2))


def set_hole(r, level=(0.4, 0.9), fall=(20, 120), place=(-0.6, 0.6)):
    """A black hole: how much of the cloud it takes, how long a fall, where it stands."""
    r.set("black_hole", f(r.u(*level), 2))
    r.set("hole_fall", f(r.lg(*fall), 1))
    r.set("hole_place", f(r.u(*place), 2))


def set_merger(r, rate=(0.4, 0.9), mass=(35, 120), ratio=(1.0, 4.0), time=(40, 180)):
    """Mergers: how often, the ringdown's pitch, the masses' ratio, the inspiral's length."""
    r.set("merger", f(r.u(*rate), 2))
    r.set("merger_mass", f(r.lg(*mass), 1))
    r.set("merger_ratio", f(r.lg(*ratio), 2))
    r.set("merger_time", f(r.lg(*time), 1))


def set_redshift(r, amount=(0.5, 1.0), time=(8, 60)):
    """The redshift hall (with the modal hall it needs, unless the recipe set it)."""
    if float(num(r, "modal_level", 0)) <= 0.0:
        set_hall(r, level=(0.3, 0.5), decay=(15, 40))
    r.set("redshift", f(r.u(*amount), 2))
    r.set("redshift_time", f(r.lg(*time), 1))


P33_POOLS = {
    "star": [("lfo3", "star_spin", (0.1, 0.3)), ("lfo2", "star_age", (0.1, 0.25)), ("lfo3", "star", (0.1, 0.25))],
    "hole": [("lfo3", "black_hole", (0.1, 0.3)), ("lfo2", "hole_place", (0.2, 0.5))],
    "merger": [("merger", "brightness", (-0.3, -0.1)), ("merger", "far_level", (0.1, 0.3))],
    "redshift": [("lfo3", "redshift", (0.1, 0.3)), ("lfo2", "redshift_time", (0.1, 0.25))],
}


def p33_rows(r, kinds, count, via_p=0.2):
    """Rows onto the new knobs, their sources set slowly (Merger needs no setup)."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P33_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


SPACE = ("Deep Space", "Dark Drones", "Choirs", "Strings", "Sleep Concert", "Organs", "Shimmer", "Glass")


def s_sun(r):
    based(r, *SPACE)
    set_star(r, "Sun")
    p33_rows(r, ["star"], 1)


def s_giants(r):
    based(r, "Deep Space", "Dark Drones", "Organs", "Choirs")
    set_star(r, "Red Giant", pitch=(-2.0, 0.0))
    p33_rows(r, ["star"], 1)


def s_dwarfs(r):
    based(r, "Glass", "Bells", "Shimmer", "Deep Space", "Strings")
    set_star(r, "White Dwarf", pitch=(-2.0, 0.5))
    p33_rows(r, ["star"], 1)


def s_spinning(r):
    based(r, *SPACE)
    set_star(r, r.pick("Sun", "Red Giant", "White Dwarf"), spin=(0.7, 1.0))
    p33_rows(r, ["star"], 1)


def s_ageing(r):
    based(r, *CALM)
    set_star(r, r.pick("Sun", "Red Giant"), age=(0.7, 1.0))
    p33_rows(r, ["star"], 1)


def s_star_choirs(r):
    based(r, "Choirs", "Sleep Concert", "Strings")
    set_star(r, r.pick("Sun", "Red Giant"), level=(0.3, 0.6))
    if r.rng.random() < 0.5:
        set_night(r, arc=(0.4, 0.9))
    p33_rows(r, ["star"], 1)


def s_accretion(r):
    based(r, *SPACE)
    set_hole(r, fall=(8, 30))
    if r.rng.random() < 0.4:
        set_turb(r, amount=(0.3, 0.7))
    p33_rows(r, ["hole"], 1)


def s_falling(r):
    based(r, *CALM)
    set_hole(r, level=(0.5, 1.0), fall=(60, 240))
    p33_rows(r, ["hole"], 1)


def s_rings(r):
    based(r, "Glass", "Shimmer", "Choirs", "Bells", "Strings")
    set_hole(r, level=(0.3, 0.6), fall=(120, 300), place=(-0.3, 0.3))
    p33_rows(r, ["hole"], 1)


def s_mergers(r):
    based(r, *SPACE)
    set_merger(r, rate=(0.7, 1.0), time=(30, 90))
    p33_rows(r, ["merger"], 1)


def s_distant_mergers(r):
    based(r, *CALM)
    set_merger(r, rate=(0.3, 0.6), mass=(30, 60), time=(120, 300))
    p33_rows(r, ["merger"], 1)


def s_redshift_halls(r):
    based(r, "Organs", "Choirs", "Bells", "Strings", "Glass", "Dark Drones")
    set_redshift(r)
    p33_rows(r, ["redshift"], 1)


def s_receding(r):
    based(r, *SPACE)
    set_redshift(r, amount=(0.3, 0.7), time=(20, 90))
    r.set("far_level", f(r.u(0.8, 1.0), 2))
    p33_rows(r, ["redshift"], 1)


def s_cosmic_floors(r):
    based(r, "Dark Drones", "Deep Space", "Organs")
    set_star(r, r.pick("Sun", "Red Giant", "White Dwarf"), level=(0.3, 0.6))
    set_floor(r, pedal=(0.6, 1.0), sub=(0.3, 0.7))
    p33_rows(r, ["star"], 1)


def s_quiet(r):
    based(r, *CALM)
    sleepy(r)
    set_star(r, r.pick("Sun", "Red Giant"), level=(0.25, 0.5))
    set_redshift(r, amount=(0.3, 0.6), time=(30, 100))
    sleep_rows(r, ["breath", "tide"], 1)


def s_gravity_choir(r):
    based(r, *SPACE)
    kinds = []
    while len(kinds) < 2:
        kinds = [k for k in ("star", "hole", "merger", "redshift") if r.rng.random() < 0.5]
    if "star" in kinds:
        set_star(r, r.pick("Sun", "Red Giant", "White Dwarf"), level=(0.3, 0.6))
    if "hole" in kinds:
        set_hole(r, level=(0.3, 0.7))
    if "merger" in kinds:
        set_merger(r, rate=(0.3, 0.7))
    if "redshift" in kinds:
        set_redshift(r, amount=(0.3, 0.8))
    p33_rows(r, kinds, 2)


RECIPES = RECIPES + [s_sun, s_giants, s_dwarfs, s_spinning, s_ageing, s_star_choirs, s_accretion, s_falling, s_rings,
                     s_mergers, s_distant_mergers, s_redshift_halls, s_receding, s_cosmic_floors, s_quiet,
                     s_gravity_choir]

# ---- Phase 34 (16.10.2026): light and depth -- scintillation, hydrogen's lines and its dark lines, a derelict's modes,
# the ocean's deep channel.

WRECK_SHAPE = {"Hull": 0, "Tank": 1, "Truss": 2, "Plate": 3}


def set_scint(r, depth=(0.4, 0.9), strength=(0.3, 0.8), speed=(0.2, 1.5)):
    """Scintillation: how far the partials follow the screen, how strongly it scatters, how fast it drifts."""
    r.set("scintillation", f(r.u(*depth), 2))
    r.set("scint_strength", f(r.u(*strength), 2))
    r.set("scint_speed", f(r.lg(*speed), 2))


def set_lines(r, lines=(0.7, 1.0), heat=(0.1, 0.6), zeeman=None, absorb=None):
    """Hydrogen's lines on the voices, their heat, Zeeman's triplets, the dark lines."""
    r.set("lines", f(r.u(*lines), 2))
    r.set("line_heat", f(r.u(*heat), 2))
    if zeeman:
        r.set("zeeman", f(r.lg(*zeeman), 2))
    if absorb:
        r.set("absorption", f(r.u(*absorb), 2))


def set_wreck(r, shape, level=(0.4, 0.8), size=(-2.0, 0.0), hits=(2, 20), snap=(0.1, 0.6), decay=(4, 20)):
    """A derelict: its structure, its level, its size against the root, its micrometeorites, its snaps, its ring."""
    r.set("wreck", f(r.u(*level), 2))
    r.set("wreck_shape", WRECK_SHAPE[shape])
    r.set("wreck_size", f(r.u(*size), 2))
    r.set("wreck_hits", f(r.lg(*hits), 1))
    r.set("wreck_snap", f(r.u(*snap), 2))
    r.set("wreck_decay", f(r.lg(*decay), 1))


def set_sofar(r, wet=(0.3, 0.7), range_=(300, 1500), depth=(0.0, 0.5)):
    """The deep channel: how much, how far, how far off its axis."""
    r.set("sofar", f(r.u(*wet), 2))
    r.set("sofar_range", f(r.lg(*range_), 0))
    r.set("sofar_depth", f(r.u(*depth), 2))


P34_POOLS = {
    "scint": [("lfo3", "scintillation", (0.1, 0.3)), ("lfo2", "scint_speed", (0.1, 0.3))],
    "lines": [("lfo3", "lines", (0.1, 0.3)), ("lfo2", "line_heat", (0.1, 0.3)), ("lfo3", "zeeman", (0.1, 0.25))],
    "wreck": [("night", "wreck_snap", (0.2, 0.4)), ("lfo3", "wreck_hits", (0.1, 0.3))],
    "sofar": [("lfo3", "sofar", (0.1, 0.3)), ("lfo2", "sofar_depth", (0.1, 0.3))],
}


def p34_rows(r, kinds, count, via_p=0.2):
    """Rows onto the new knobs, their sources set slowly."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P34_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


def l_twinkling(r):
    based(r, "Glass", "Shimmer", "Strings", "Choirs", "Bells", "Deep Space")
    set_scint(r)
    p34_rows(r, ["scint"], 1)


def l_turbulent(r):
    based(r, *SPACE)
    set_scint(r, depth=(0.7, 1.0), strength=(0.7, 1.0), speed=(0.5, 3.0))
    p34_rows(r, ["scint"], 1)


def l_hydrogen(r):
    based(r, "Choirs", "Strings", "Organs", "Sleep Concert", "Deep Space")
    set_lines(r)
    p34_rows(r, ["lines"], 1)


def l_balmer_bells(r):
    based(r, "Bells", "Glass", "Keys")
    set_lines(r, lines=(0.5, 1.0), heat=(0.0, 0.3))
    p34_rows(r, ["lines"], 1)


def l_zeeman(r):
    based(r, *SPACE)
    set_lines(r, zeeman=(0.1, 2.0))
    p34_rows(r, ["lines"], 1)


def l_dark_lines(r):
    based(r, "Air & Noise", "Deep Space", "Shimmer", "Dark Drones")
    r.set("cloud_width", f(r.u(50, 100), 1))
    r.set("air", f(r.u(0.5, 1.0), 2))
    r.set("air_width", f(r.u(1200, 2400), 0))
    set_lines(r, lines=(0.0, 0.0), heat=(0.2, 0.8), absorb=(0.6, 1.0))
    p34_rows(r, ["lines"], 1)


def l_nebula(r):
    based(r, *CALM)
    if r.rng.random() < 0.5:
        sleepy(r)
    set_lines(r, lines=(0.6, 1.0), heat=(0.5, 1.0))
    if r.rng.random() < 0.5:
        set_scint(r, depth=(0.2, 0.5))
    p34_rows(r, ["lines", "scint"], 1)


def l_hulls(r):
    based(r, "Dark Drones", "Deep Space", "Organs", "Air & Noise")
    set_wreck(r, "Hull")
    p34_rows(r, ["wreck"], 1)


def l_tanks(r):
    based(r, "Dark Drones", "Deep Space", "Bells", "Choirs")
    set_wreck(r, "Tank")
    p34_rows(r, ["wreck"], 1)


def l_trusses(r):
    based(r, "Dark Drones", "Deep Space", "Strings", "Air & Noise")
    set_wreck(r, "Truss", size=(-3.0, -1.0))
    p34_rows(r, ["wreck"], 1)


def l_plates(r):
    based(r, "Bells", "Glass", "Shimmer", "Dark Drones")
    set_wreck(r, "Plate", size=(-1.0, 1.0))
    p34_rows(r, ["wreck"], 1)


def l_snaps(r):
    based(r, *CALM)
    set_wreck(r, r.pick("Hull", "Tank", "Truss", "Plate"), hits=(0.5, 3), snap=(0.6, 1.0))
    set_night(r, arc=(0.5, 1.0))
    p34_rows(r, ["wreck"], 1)


def l_channels(r):
    based(r, *SPACE)
    set_sofar(r)
    p34_rows(r, ["sofar"], 1)


def l_crossings(r):
    based(r, "Dark Drones", "Deep Space", "Organs", "Sleep Concert")
    set_sofar(r, wet=(0.4, 0.8), range_=(1200, 3000), depth=(0.2, 0.8))
    p34_rows(r, ["sofar"], 1)


def l_whale_roads(r):
    based(r, "Dark Drones", "Deep Space", "Strings", "Choirs")
    low_register(r)
    set_sofar(r, wet=(0.4, 0.8), range_=(500, 2000))
    set_floor(r, pedal=(0.4, 1.0), sub=(0.3, 0.7))
    p34_rows(r, ["sofar"], 1)


def l_lost_signals(r):
    based(r, *SPACE)
    kinds = []
    while len(kinds) < 2:
        kinds = [k for k in ("scint", "lines", "wreck", "sofar") if r.rng.random() < 0.5]
    if "scint" in kinds:
        set_scint(r, depth=(0.3, 0.7))
    if "lines" in kinds:
        set_lines(r, lines=(0.4, 0.9))
    if "wreck" in kinds:
        set_wreck(r, r.pick("Hull", "Tank", "Truss", "Plate"), level=(0.3, 0.6))
    if "sofar" in kinds:
        set_sofar(r, wet=(0.2, 0.5))
    p34_rows(r, kinds, 2)


RECIPES = RECIPES + [l_twinkling, l_turbulent, l_hydrogen, l_balmer_bells, l_zeeman, l_dark_lines, l_nebula,
                     l_hulls, l_tanks, l_trusses, l_plates, l_snaps, l_channels, l_crossings, l_whale_roads,
                     l_lost_signals]

# ---- Phase 35 (16.10.2026): plasma and voice -- the magnetosphere as a VLF receiver hears it, the throat of the abyss.


def set_magneto(r, level=(0.4, 0.8), whistlers=(1, 8), dispersion=(30, 90), dawn=(0.0, 0.4), gyro=(2500, 6000),
                hiss=(0.0, 0.3)):
    """The magnetosphere: its level, whistlers a minute and their dispersion, the dawn chorus, its band, the hiss."""
    r.set("magneto", f(r.u(*level), 2))
    r.set("whistlers", f(r.lg(*whistlers), 1) if whistlers[1] > 0 else 0)
    r.set("whistler_dispersion", f(r.lg(*dispersion), 1))
    r.set("dawn_chorus", f(r.u(*dawn), 2))
    r.set("gyro", f(r.lg(*gyro), 0))
    r.set("hiss", f(r.u(*hiss), 2))


def set_throat(r, level=(0.4, 0.8), size=(24, 40), sub=(0.3, 1.0), vowel=(0.0, 0.6), voices=(1, 4)):
    """Throats: their level, the tract's length, kargyraa, the vowel, how many."""
    r.set("throat", f(r.u(*level), 2))
    r.set("throat_size", f(r.u(*size), 1))
    r.set("throat_sub", f(r.u(*sub), 2))
    r.set("throat_vowel", f(r.u(*vowel), 2))
    r.set("throat_voices", int(r.u(voices[0], voices[1] + 0.999)))


P35_POOLS = {
    "magneto": [("lfo3", "dawn_chorus", (0.1, 0.3)), ("night", "whistlers", (0.1, 0.3)), ("lfo2", "hiss", (0.1, 0.25))],
    "throat": [("lfo3", "throat_vowel", (0.15, 0.4)), ("lfo2", "throat_sub", (0.1, 0.3)), ("lfo3", "throat", (0.1, 0.2))],
}


def p35_rows(r, kinds, count, via_p=0.2):
    """Rows onto the new knobs, their sources set slowly."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P35_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


def v_whistlers(r):
    based(r, *CALM)
    set_magneto(r, whistlers=(2, 12))
    set_night(r, arc=(0.4, 0.9))
    p35_rows(r, ["magneto"], 1)


def v_sferics(r):
    based(r, *SPACE)
    set_magneto(r, whistlers=(3, 15), dispersion=(20, 60))
    set_thunder(r, level=(0.2, 0.5), distance=(4.0, 12.0))
    p35_rows(r, ["magneto"], 1)


def v_dawn(r):
    based(r, *CALM)
    set_magneto(r, whistlers=(0.5, 3), dawn=(0.6, 1.0))
    p35_rows(r, ["magneto"], 1)


def v_auroras(r):
    based(r, *SPACE)
    set_magneto(r, dawn=(0.3, 0.8), hiss=(0.2, 0.5))
    set_scint(r, depth=(0.3, 0.7))
    p35_rows(r, ["magneto"], 1)


def v_hiss(r):
    based(r, "Air & Noise", "Deep Space", "Dark Drones", "Sleep Concert")
    set_magneto(r, whistlers=(0.5, 3), hiss=(0.6, 1.0))
    p35_rows(r, ["magneto"], 1)


def v_receivers(r):
    based(r, *SPACE)
    set_magneto(r, whistlers=(2, 10), dawn=(0.2, 0.7), hiss=(0.2, 0.6))
    p35_rows(r, ["magneto"], 2)


def v_monks(r):
    based(r, "Dark Drones", "Organs", "Choirs", "Deep Space")
    set_throat(r, voices=(2, 4))
    set_floor(r, pedal=(0.6, 1.0))
    p35_rows(r, ["throat"], 1)


def v_kargyraa(r):
    based(r, "Organs", "Choirs", "Dark Drones")
    set_throat(r, sub=(0.7, 1.0), voices=(1, 2))
    set_hall(r, level=(0.3, 0.5), decay=(20, 45))
    p35_rows(r, ["throat"], 1)


def v_giants(r):
    based(r, "Dark Drones", "Deep Space")
    low_register(r)
    set_throat(r, size=(38, 45), voices=(1, 3))
    p35_rows(r, ["throat"], 1)


def v_vowels(r):
    based(r, *CALM)
    set_throat(r, vowel=(0.0, 1.0))
    r.row("lfo3", "throat_vowel", round(r.u(0.25, 0.5), 3), None)
    setup(r, "tide")
    p35_rows(r, ["throat"], 1)


def v_abyssal(r):
    based(r, "Dark Drones", "Deep Space", "Choirs")
    set_throat(r, size=(32, 45), voices=(2, 4))
    set_sofar(r, wet=(0.2, 0.5), range_=(300, 1200))
    set_floor(r, sub=(0.3, 0.7))
    p35_rows(r, ["throat"], 1)


def v_caves(r):
    based(r, "Glass", "Shimmer", "Choirs", "Strings")
    set_throat(r, size=(17, 24), sub=(0.0, 0.3), vowel=(0.5, 1.0))
    set_room(r, size=(0.5, 0.9), absorb=(0.0, 0.3))
    p35_rows(r, ["throat"], 1)


def v_throat_thunder(r):
    based(r, "Dark Drones", "Deep Space", "Organs")
    set_throat(r, sub=(0.5, 1.0))
    set_thunder(r, level=(0.25, 0.6), distance=(2.0, 8.0))
    p35_rows(r, ["throat"], 1)


def v_cosmic(r):
    based(r, *SPACE)
    set_throat(r, level=(0.3, 0.6))
    set_star(r, r.pick("Sun", "Red Giant", "White Dwarf"), level=(0.3, 0.6))
    p35_rows(r, ["throat"], 1)


def v_ionosphere(r):
    based(r, *SPACE)
    set_magneto(r, whistlers=(1, 6), dawn=(0.1, 0.5), hiss=(0.1, 0.4))
    set_lines(r, lines=(0.3, 0.8))
    p35_rows(r, ["magneto"], 1)


def v_void(r):
    based(r, *SPACE)
    kinds = []
    while len(kinds) < 2:
        kinds = [k for k in ("magneto", "throat", "sofar", "star") if r.rng.random() < 0.5]
    if "magneto" in kinds:
        set_magneto(r, level=(0.3, 0.6))
    if "throat" in kinds:
        set_throat(r, level=(0.3, 0.6))
    if "sofar" in kinds:
        set_sofar(r, wet=(0.2, 0.5))
    if "star" in kinds:
        set_star(r, r.pick("Sun", "Red Giant", "White Dwarf"), level=(0.25, 0.5))
    p35_rows(r, [k for k in kinds if k in ("magneto", "throat")] or ["throat"], 2)


RECIPES = RECIPES + [v_whistlers, v_sferics, v_dawn, v_auroras, v_hiss, v_receivers, v_monks, v_kargyraa, v_giants,
                     v_vowels, v_abyssal, v_caves, v_throat_thunder, v_cosmic, v_ionosphere, v_void]


# ---- Phase 38 (02.12.2026; Rene: "Ideen fuer mehr (Weltraum-orientierte) neue coole Presets, die bislang noch nicht
# abgedeckt sind ... massig"): three sections of sixteen groups more, each a place or a time of space no group had --
# the worlds and moons of a solar system, the ships and voyages, deep time and its cataclysms. No new means: each
# recipe puts the instrument's own (stars, holes, lines, wrecks, the deep channel, the magnetosphere, rain, wind, ice,
# thunder, orbits, halos, grains, avalanches, blooms, seasons, the horizon) together as the place sounds.

def set_pulsar(r, level=(0.2, 0.45), period=(0.02, 0.06), dm=(0.1, 0.4), nulling=(0.1, 0.4), tune=True):
    """The pulsar (Engine::renderPulsar): its level, its turn, its dispersion, its nulling, tuned to the root or not."""
    r.set("pulsar", f(r.u(*level), 2))
    r.set("pulsar_period", f(r.lg(*period), 3))
    r.set("pulsar_dm", f(r.u(*dm), 2))
    r.set("pulsar_nulling", f(r.u(*nulling), 2))
    r.set("pulsar_tune", 1 if tune else 0)


def set_meteors(r, level=(0.3, 0.6), rate=(2, 12), trail=(0.2, 0.6), pitch=(-1.0, 0.5), shower=(0.2, 0.7)):
    """Meteors' radio echoes (Engine::renderMeteors): level, a minute, the dense trails, register, the shower."""
    r.set("meteors", f(r.u(*level), 2))
    r.set("meteor_rate", f(r.lg(*rate), 1))
    r.set("meteor_trail", f(r.u(*trail), 2))
    r.set("meteor_pitch", f(r.u(*pitch), 2))
    r.set("meteor_shower", f(r.u(*shower), 2))


def set_primordial(r, level=(0.3, 0.6), fall=(0.2, 0.8), time=(60, 300), peaks=(0.2, 0.7)):
    """The primordial sound (Engine::renderPrimordial): level, how far it sinks, an epoch, the peaks' sharpness."""
    r.set("primordial", f(r.u(*level), 2))
    r.set("primordial_fall", f(r.u(*fall), 2))
    r.set("primordial_time", f(r.lg(*time), 0))
    r.set("primordial_peaks", f(r.u(*peaks), 2))


def set_rings(r, level=(0.3, 0.6), density=(10, 120), size=(0.2, 0.8), shear=(0.2, 0.8), clumps=(0.4, 0.9)):
    """The ring particles (Engine::renderRings): level, collisions a second, the grains' size, the shear, the clumps."""
    r.set("rings", f(r.u(*level), 2))
    r.set("ring_density", f(r.lg(*density), 1))
    r.set("ring_size", f(r.u(*size), 2))
    r.set("ring_shear", f(r.u(*shear), 2))
    r.set("ring_clumps", f(r.u(*clumps), 2))


P36_POOLS = {
    "pulsar": [("lfo3", "pulsar", (0.1, 0.25)), ("lfo2", "pulsar_nulling", (0.1, 0.3))],
    "meteors": [("lfo3", "meteor_rate", (0.1, 0.3)), ("night", "meteors", (0.1, 0.3))],
    "primordial": [("lfo3", "primordial_peaks", (0.1, 0.3)), ("lfo2", "primordial", (0.1, 0.2))],
    "rings": [("lfo3", "ring_density", (0.1, 0.3)), ("lfo2", "ring_clumps", (0.1, 0.3))],
}


def p36_rows(r, kinds, count, via_p=0.2):
    """Rows onto the four new sounds' knobs, their sources set slowly."""
    taken = {tuple(row.split(":")[0].split(">")) for row in r.rows}
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        src, target, (lo, hi) = r.pick(*P36_POOLS[r.pick(*kinds)])
        if (src, target) in taken:
            continue
        taken.add((src, target))
        if src == "lfo2":
            setup(r, "wander")
        elif src == "lfo3":
            setup(r, "tide")
        via = r.pick(*SLEEP_VIAS) if r.rng.random() < via_p else None
        r.row(src, target, round(r.u(lo, hi), 3), via)


#: Each modulation kind -> the rows function of its phase (space_rows dispatches; the floor's takes no kinds).
ROWS_OF = {}
for _pools, _rows in ((P16_POOLS, p16_rows), (P17_POOLS, p17_rows), (P26_POOLS, p26_rows), (P27_POOLS, p27_rows),
                      (P28_POOLS, p28_rows), (P29_POOLS, p29_rows), (P30_POOLS, p30_rows), (P31_POOLS, p31_rows),
                      (P33_POOLS, p33_rows), (P34_POOLS, p34_rows), (P35_POOLS, p35_rows), (P36_POOLS, p36_rows)):
    for _kind in _pools:
        ROWS_OF.setdefault(_kind, _rows)
for _kind in ("breath", "tide", "wander", "calm"):
    ROWS_OF[_kind] = sleep_rows
ROWS_OF["comb"] = vision_rows


def space_rows(r, kinds, count):
    """Up to `count` rows onto the knobs of the kinds given, each through its own phase's pool and setup."""
    for _ in range(count):
        if len(r.rows) >= 16:
            return
        kind = r.pick(*kinds)
        if kind == "floor":
            p32_rows(r, 1)
        else:
            ROWS_OF[kind](r, [kind], 1)


WORLD = ("Deep Space", "Dark Drones", "Strings", "Choirs", "Organs", "Glass", "Shimmer", "Sleep Concert")


def far(r, lo, hi):
    """The far plane's share, set outright (a place far off, or one with no air to carry it near)."""
    r.set("far_level", f(r.u(lo, hi), 2))


# -- the worlds and moons


def w_coronal_rain(r):
    based(r, *SPACE)
    set_star(r, "Sun", level=(0.35, 0.65), spin=(0.15, 0.45))
    set_rain(r, "Water", level=(0.2, 0.45), rate=(120, 600), showers=(0.4, 0.9), tune=(0.5, 0.9))
    if r.rng.random() < 0.5:
        set_magneto(r, level=(0.15, 0.3), whistlers=(0, 0), dawn=(0.0, 0.1), hiss=(0.1, 0.3))
    space_rows(r, ["star", "rain"], 2)


def w_venus(r):
    # not the floor's pressure (it stood next to Pressure Drones): the clouds' super-rotation as a halo, their wind,
    # their lightning far off
    based(r, *WORLD)
    set_wind(r, wind=(0.45, 0.75), gusts=(0.2, 0.5))
    set_halo(r, level=(0.3, 0.6), speed=(6, 20))
    if r.rng.random() < 0.6:
        set_thunder(r, level=(0.2, 0.45), distance=(3.0, 6.0), rumble=(0.5, 0.9))
    space_rows(r, ["wind", "halo", "thunder"], 2)


def w_earthrise(r):
    based(r, *CALM)
    set_star(r, "Sun", level=(0.2, 0.4), spin=(0.05, 0.2), pitch=(-2.0, -1.0))
    set_horizon(r, amount=(0.4, 0.75), height=(2.5, 4.0))
    if r.rng.random() < 0.5:
        set_night(r, arc=(0.5, 0.9))
    space_rows(r, ["star", "horizon"], 2)


def w_lunar_seas(r):
    based(r, "Deep Space", "Strings", "Sleep Concert", "Glass", "Shimmer")
    set_wreck(r, "Plate", level=(0.15, 0.35), size=(-1.0, 0.5), hits=(1, 5), snap=(0.05, 0.25), decay=(3, 10))
    set_grains(r, share=(0.15, 0.4), length=(0.03, 0.1), density=(0.02, 0.06))
    far(r, 0.15, 0.4)   # no air: what sounds, sounds close
    space_rows(r, ["wreck", "grain"], 1)


def w_martian_winds(r):
    based(r, *CALM)
    set_wind(r, wind=(0.3, 0.6), gusts=(0.4, 0.8))
    set_grains(r, share=(0.2, 0.5), length=(0.02, 0.06), density=(0.04, 0.12))
    if r.rng.random() < 0.35:
        set_harp(r, level=(0.2, 0.4), wind=(0.3, 0.6))
    space_rows(r, ["wind", "grain"], 2)


def w_dust_devils(r):
    based(r, *SPACE)
    set_turb(r, amount=(0.5, 0.9), settle=(3, 15))
    set_wind(r, wind=(0.3, 0.55), gusts=(0.5, 0.9))
    set_halo(r, level=(0.3, 0.6), speed=(6, 16))
    space_rows(r, ["turb", "halo", "wind"], 2)


def w_jovian_storms(r):
    based(r, "Dark Drones", "Deep Space", "Organs", "Strings")
    set_thunder(r, level=(0.35, 0.7), distance=(1.5, 4.5), rumble=(0.5, 0.9))
    set_turb(r, amount=(0.3, 0.7))
    if r.rng.random() < 0.6:
        set_magneto(r, level=(0.2, 0.4), whistlers=(2, 8), hiss=(0.0, 0.2))
    space_rows(r, ["thunder", "turb", "magneto"], 2)


def w_io_torus(r):
    # Jupiter's decametric bursts as the pulsar's, fast and broken (it stood next to Ionosphere with lines alone)
    based(r, *SPACE)
    set_magneto(r, level=(0.3, 0.5), whistlers=(0.5, 2), dawn=(0.1, 0.3), gyro=(1500, 4000), hiss=(0.1, 0.3))
    set_pulsar(r, level=(0.25, 0.45), period=(0.02, 0.05), dm=(0.3, 0.6), nulling=(0.4, 0.8))
    space_rows(r, ["pulsar", "magneto"], 2)


def w_ring_systems(r):
    based(r, "Glass", "Shimmer", "Bells", "Strings", "Choirs")
    set_rings(r, level=(0.35, 0.65))
    set_orbit(r)
    if r.rng.random() < 0.4:
        set_halo(r, level=(0.2, 0.45))
    space_rows(r, ["rings", "orbit"], 2)


def w_ice_moons(r):
    based(r, "Glass", "Deep Space", "Strings", "Shimmer", "Dark Drones")
    set_ice(r, level=(0.35, 0.7), thickness=(0.1, 0.3), cold=(0.4, 0.8))
    set_sofar(r, wet=(0.3, 0.6))
    space_rows(r, ["ice", "sofar"], 2)


def w_ice_geysers(r):
    based(r, *SPACE)
    set_avalanche(r, depth=(0.5, 0.85), rate=(0.1, 0.4), glow=(0.5, 1.0))
    set_ice(r, level=(0.25, 0.5))
    set_grains(r, share=(0.3, 0.6), length=(0.02, 0.08), density=(0.05, 0.15))
    space_rows(r, ["avalanche", "ice", "grain"], 2)


def w_methane_rain(r):
    based(r, *CALM)
    set_rain(r, "Water", level=(0.3, 0.55), rate=(80, 500), showers=(0.5, 0.9), tune=(0.2, 0.6))
    set_surf(r, "Sand", level=(0.15, 0.35), swell=(10, 16), distance=(0.6, 0.9))
    low_register(r)
    space_rows(r, ["rain", "surf"], 2)


def w_ice_giant_winds(r):
    # their dark rings under the gale (they stood next to the gongs with the turbulence)
    based(r, "Deep Space", "Dark Drones", "Strings", "Choirs", "Organs")
    set_wind(r, wind=(0.5, 0.8), gusts=(0.3, 0.7))
    set_rings(r, level=(0.25, 0.45), density=(8, 40), size=(0.5, 0.9), shear=(0.1, 0.4))
    if r.rng.random() < 0.5:
        set_streams(r, "Registers", depth=(0.3, 0.6), rate=(0.3, 1.5))
    space_rows(r, ["wind", "rings"], 2)


def w_kuiper(r):
    based(r, *CALM)
    sleepy(r)
    set_ice(r, level=(0.2, 0.4), thickness=(0.05, 0.2), cold=(0.6, 0.9))
    if r.rng.random() < 0.4:
        set_rings(r, level=(0.2, 0.35), density=(2, 8), size=(0.3, 0.6), shear=(0.0, 0.2))
    set_redshift(r, amount=(0.3, 0.6), time=(30, 100))
    far(r, 0.8, 1.0)
    space_rows(r, ["ice", "redshift", "tide"], 2)


def w_twilight_worlds(r):
    based(r, *CALM)
    set_star(r, "Red Giant", level=(0.3, 0.5), spin=(0.03, 0.15), pitch=(-2.0, 0.0))
    set_seasons(r, depth=(0.3, 0.6), year=(300, 600))
    set_horizon(r, amount=(0.4, 0.7))
    space_rows(r, ["star", "season"], 2)


def w_binary_suns(r):
    based(r, *SPACE)
    set_star(r, r.pick("Sun", "Red Giant", "White Dwarf"), level=(0.35, 0.65))
    set_streams(r, r.pick("Odd & Even", "Members"), depth=(0.4, 0.8), rate=(0.3, 2.0))
    space_rows(r, ["star", "streams"], 2)


# -- the ships and voyages


def v_station_nights(r):
    based(r, "Organs", "Dark Drones", "Deep Space", "Strings")
    set_wreck(r, "Tank", level=(0.2, 0.4), size=(-1.5, 0.0), hits=(0.5, 3), snap=(0.05, 0.25), decay=(5, 15))
    set_floor(r, pedal=(0.4, 0.8))
    set_magneto(r, level=(0.1, 0.25), whistlers=(0, 0), dawn=(0.0, 0.05), hiss=(0.1, 0.3))
    space_rows(r, ["wreck", "floor"], 2)


def v_orbital_dawns(r):
    based(r, *SPACE)
    set_seasons(r, depth=(0.5, 0.9), year=(90, 180))
    set_horizon(r, amount=(0.5, 0.9))
    if r.rng.random() < 0.4:
        set_bloom(r, level=(0.2, 0.4), decay=(8, 20))
    space_rows(r, ["season", "horizon"], 2)


def v_spacewalks(r):
    based(r, *CALM)
    set_magneto(r, level=(0.12, 0.25), whistlers=(0, 0), dawn=(0.0, 0.05), hiss=(0.08, 0.2))
    set_wreck(r, "Truss", level=(0.12, 0.3), hits=(0.5, 3), snap=(0.0, 0.15), decay=(3, 10))
    far(r, 0.2, 0.5)
    space_rows(r, ["breath", "wreck"], 2)


def v_solar_sails(r):
    based(r, "Shimmer", "Glass", "Strings", "Choirs", "Sleep Concert")
    set_horizon(r, amount=(0.5, 0.9), height=(2.5, 4.0))
    set_bloom(r, level=(0.2, 0.45), glide=(0.0, 0.6))
    if r.rng.random() < 0.5:
        set_star(r, "Sun", level=(0.2, 0.4))
    space_rows(r, ["horizon", "bloom", "star"], 2)


def v_tethers(r):
    based(r, "Strings", "Glass", "Shimmer", "Deep Space")
    set_harp(r, level=(0.4, 0.75), gauge=(0.1, 0.5), wind=(0.3, 0.6))
    set_magneto(r, level=(0.2, 0.4), whistlers=(1, 4), hiss=(0.0, 0.15))
    space_rows(r, ["harp", "magneto"], 2)


def v_generation_ships(r):
    # navigating by the pulsars, as the Pioneer plaque's map does: a slow beacon over the hull (no growing hall: it
    # stood next to Growing Halls)
    based(r, "Organs", "Choirs", "Strings", "Dark Drones")
    set_hall(r, level=(0.3, 0.5), decay=(15, 40))
    set_wreck(r, "Hull", level=(0.15, 0.35), hits=(0.5, 3), snap=(0.05, 0.2), decay=(8, 20))
    set_pulsar(r, level=(0.12, 0.28), period=(1.0, 3.0), dm=(0.4, 0.8), nulling=(0.1, 0.3))
    space_rows(r, ["wreck", "pulsar", "hall"], 2)


def v_cryosleep(r):
    based(r, *CALM)
    sleepy(r)
    set_ice(r, level=(0.15, 0.35), cold=(0.5, 0.8))
    set_wreck(r, "Tank", level=(0.1, 0.25), hits=(0.3, 1.5), snap=(0.0, 0.1), decay=(8, 20))
    space_rows(r, ["breath", "tide"], 2)


def v_long_probes(r):
    based(r, *SPACE)
    set_redshift(r, amount=(0.4, 0.8), time=(30, 120))
    set_magneto(r, level=(0.15, 0.35), whistlers=(0, 0), dawn=(0.0, 0.1), hiss=(0.1, 0.3))
    set_lines(r, lines=(0.3, 0.6), heat=(0.1, 0.3))
    if r.rng.random() < 0.4:
        set_pulsar(r, level=(0.1, 0.25), period=(0.8, 2.5), dm=(0.5, 0.9))
    far(r, 0.7, 1.0)
    space_rows(r, ["redshift", "lines"], 2)


def v_heliopause(r):
    based(r, "Deep Space", "Dark Drones", "Choirs", "Strings")
    set_magneto(r, level=(0.35, 0.65), whistlers=(1, 3), dawn=(0.1, 0.3), hiss=(0.2, 0.45))
    set_turb(r, amount=(0.3, 0.6))
    if r.rng.random() < 0.5:
        set_redshift(r, amount=(0.3, 0.6))
    space_rows(r, ["magneto", "turb"], 2)


def v_oort(r):
    based(r, *CALM)
    sleepy(r)
    set_ice(r, level=(0.2, 0.4), thickness=(0.05, 0.15), cold=(0.6, 0.9))
    set_grains(r, share=(0.15, 0.35), length=(0.03, 0.1), density=(0.01, 0.04))
    far(r, 0.85, 1.0)
    space_rows(r, ["tide", "wander", "ice"], 2)


def v_first_contact(r):
    based(r, *SPACE)
    set_lines(r, lines=(0.5, 0.9), zeeman=(0.5, 3.0))
    set_premonition(r, depth=(0.5, 0.9))
    if r.rng.random() < 0.5:
        set_phantom(r, r.pick("Echo", "Chord"), level=(0.2, 0.4))
    space_rows(r, ["lines", "premonition"], 2)


def v_ark_gardens(r):
    based(r, "Strings", "Choirs", "Glass", "Sleep Concert", "Shimmer")
    set_chorus(r, r.pick("Meadow", "Treetops", "Summer Night"), level=(0.2, 0.45))
    set_wreck(r, "Hull", level=(0.12, 0.3), hits=(0.3, 2), snap=(0.0, 0.1), decay=(8, 20))
    space_rows(r, ["chorus", "wreck"], 2)


def v_pulsar_beacons(r):
    based(r, *SPACE)
    if r.rng.random() < 0.5:   # a fast one humming on the root ...
        set_pulsar(r, level=(0.25, 0.45), period=(0.02, 0.06), dm=(0.1, 0.45))
    else:                      # ... or a slow one, its dispersed pulses a clock in the dark
        set_pulsar(r, level=(0.18, 0.35), period=(0.4, 2.5), dm=(0.3, 0.9))
    if r.rng.random() < 0.4:
        set_star(r, "White Dwarf", level=(0.2, 0.4), spin=(0.8, 1.0))
    space_rows(r, ["pulsar", "star"], 2)


def v_radio_dishes(r):
    # what a dish hears at night: hydrogen's line, the meteors' pings, now and then a pulsar
    based(r, *SPACE)
    set_lines(r, lines=(0.4, 0.8), heat=(0.1, 0.4))
    set_meteors(r, level=(0.25, 0.5), rate=(2, 8), trail=(0.3, 0.7))
    if r.rng.random() < 0.4:
        set_pulsar(r, level=(0.12, 0.25), period=(0.5, 2.0), dm=(0.4, 0.8))
    set_scint(r, depth=(0.3, 0.6))
    space_rows(r, ["lines", "meteors", "scint"], 2)


def v_ion_drives(r):
    based(r, "Dark Drones", "Organs", "Deep Space", "Strings")
    set_floor(r, pressure=(0.3, 0.7))
    set_comb(r, depth=(0.2, 0.45), sweep=(0.01, 0.05))
    set_magneto(r, level=(0.1, 0.25), whistlers=(0, 0), gyro=(3000, 6000), hiss=(0.1, 0.25))
    space_rows(r, ["floor", "comb"], 2)


def v_starship_wakes(r):
    based(r, *SPACE)
    set_redshift(r, amount=(0.5, 0.9), time=(8, 40))
    set_bloom(r, level=(0.2, 0.45), glide=(-0.3, 0.3))
    set_comb(r, depth=(0.2, 0.5), sweep=(0.05, 0.2), direction=-1)
    space_rows(r, ["redshift", "bloom", "comb"], 2)


# -- deep time and cataclysms


def t_first_light(r):
    # the primordial sound sinking as space expands, hydrogen's lines over it (it stood next to Hydrogen Choirs)
    based(r, "Choirs", "Strings", "Shimmer", "Glass", "Sleep Concert")
    set_primordial(r, level=(0.35, 0.6), fall=(0.5, 0.9), time=(120, 400), peaks=(0.3, 0.7))
    set_lines(r, lines=(0.3, 0.6), heat=(0.1, 0.4))
    space_rows(r, ["primordial", "lines"], 2)


def t_star_nurseries(r):
    based(r, *SPACE)
    set_hole(r, level=(0.2, 0.4), fall=(30, 90))
    set_grains(r, share=(0.3, 0.6), length=(0.03, 0.1), density=(0.04, 0.12))
    set_bloom(r, level=(0.2, 0.45))
    space_rows(r, ["hole", "bloom", "grain"], 2)


def t_dust_disks(r):
    based(r, *SPACE)
    set_rings(r, level=(0.3, 0.55), density=(80, 300), size=(0.0, 0.3), shear=(0.4, 0.9))
    set_orbit(r, pull=(0.2, 0.5))
    if r.rng.random() < 0.5:
        set_grains(r, share=(0.3, 0.7), length=(0.02, 0.08), density=(0.05, 0.15))
    space_rows(r, ["rings", "orbit"], 2)


def t_comet_tails(r):
    based(r, *SPACE)
    set_redshift(r, amount=(0.3, 0.7), time=(20, 80))
    set_grains(r, share=(0.3, 0.7), length=(0.02, 0.08), density=(0.05, 0.15))
    set_magneto(r, level=(0.2, 0.35), whistlers=(0, 0), dawn=(0.0, 0.1), hiss=(0.1, 0.3))
    if r.rng.random() < 0.4:   # the meteors its dust becomes
        set_meteors(r, level=(0.2, 0.4), rate=(1, 4), trail=(0.2, 0.5))
    space_rows(r, ["redshift", "grain", "magneto"], 2)


def t_meteor_showers(r):
    based(r, *CALM)
    set_meteors(r, level=(0.35, 0.65), rate=(6, 30), trail=(0.2, 0.7), shower=(0.5, 0.9))
    if r.rng.random() < 0.3:
        set_rain(r, "Stone", level=(0.1, 0.25), rate=(40, 200), showers=(0.6, 0.95), tune=(0.5, 1.0))
    set_scint(r, depth=(0.3, 0.6))
    space_rows(r, ["meteors", "scint"], 2)


def t_starquakes(r):
    based(r, "Dark Drones", "Deep Space", "Bells", "Organs")
    set_avalanche(r, depth=(0.6, 0.9), rate=(0.05, 0.2), glow=(0.4, 0.9))
    set_star(r, "White Dwarf", level=(0.25, 0.5))
    if r.rng.random() < 0.4:
        set_thunder(r, level=(0.15, 0.35), distance=(3.0, 6.0), rumble=(0.6, 0.9))
    space_rows(r, ["avalanche", "star"], 2)


def t_magnetars(r):
    # a slow pulsar, its pulses drawn out and broken, in a magnetosphere that never rests
    based(r, *SPACE)
    set_pulsar(r, level=(0.2, 0.4), period=(2.0, 4.0), dm=(0.5, 1.0), nulling=(0.3, 0.7), tune=False)
    set_magneto(r, level=(0.35, 0.6), whistlers=(3, 10), gyro=(4000, 6000), hiss=(0.1, 0.3))
    space_rows(r, ["pulsar", "magneto"], 2)


def t_supernova_remnants(r):
    based(r, *SPACE)
    set_bloom(r, level=(0.35, 0.65), size=(1.2, 1.8), decay=(10, 20))
    set_redshift(r, amount=(0.3, 0.7))
    if r.rng.random() < 0.5:   # the pulsar at its heart, as in the Crab
        set_pulsar(r, level=(0.15, 0.3), period=(0.02, 0.05), dm=(0.1, 0.3))
    if r.rng.random() < 0.5:
        set_lines(r, lines=(0.3, 0.6), absorb=(0.2, 0.5))
    space_rows(r, ["bloom", "redshift"], 2)


def t_planetary_nebulae(r):
    based(r, "Glass", "Shimmer", "Choirs", "Strings", "Deep Space")
    set_star(r, "White Dwarf", level=(0.25, 0.45))
    set_lines(r, lines=(0.5, 0.9), heat=(0.3, 0.6))
    set_halo(r, level=(0.25, 0.5))
    space_rows(r, ["lines", "halo", "star"], 2)


def t_quasar_jets(r):
    based(r, *SPACE)
    set_hole(r, level=(0.35, 0.65), fall=(10, 40))
    set_comb(r, depth=(0.3, 0.6), sweep=(0.05, 0.2), direction=1)
    set_magneto(r, level=(0.2, 0.4), whistlers=(0.5, 3), hiss=(0.1, 0.3))
    space_rows(r, ["hole", "comb"], 2)


def t_galactic_core(r):
    based(r, "Dark Drones", "Deep Space", "Choirs", "Organs")
    set_hole(r, level=(0.3, 0.6), fall=(60, 180))
    set_orbit(r, pull=(0.3, 0.6))
    if r.rng.random() < 0.3:   # the pulsars crowding round the centre
        set_pulsar(r, level=(0.1, 0.22), period=(0.3, 1.5), dm=(0.6, 1.0), tune=False)
    if r.rng.random() < 0.5:
        set_star(r, "Red Giant", level=(0.2, 0.4))
    space_rows(r, ["hole", "orbit"], 2)


def t_dark_matter(r):
    # the wells the primordial sound rang in, broad and low under a sub floor (it stood next to Orbits)
    based(r, *CALM)
    set_floor(r, sub=(0.4, 0.8))
    set_primordial(r, level=(0.3, 0.5), fall=(0.0, 0.3), time=(200, 600), peaks=(0.0, 0.3))
    space_rows(r, ["primordial", "floor"], 2)


def t_cosmic_web(r):
    based(r, *SPACE)
    set_talbot(r, r.pick(0, 1), depth=(0.3, 0.7))
    set_quantum(r, amount=(0.5, 0.9))
    if r.rng.random() < 0.5:   # the acoustic peaks its threads were drawn from, singing
        set_primordial(r, level=(0.2, 0.4), fall=(0.1, 0.4), peaks=(0.5, 0.9))
    if r.rng.random() < 0.5:
        set_scint(r, depth=(0.2, 0.5))
    space_rows(r, ["talbot", "quantum"], 2)


def t_lagrange(r):
    based(r, *CALM)
    set_orbit(r, pull=(0.05, 0.2), spring=(0.2, 0.5), wander=(0.005, 0.03))
    set_halo(r, level=(0.2, 0.4), speed=(20, 40))
    if r.rng.random() < 0.4:   # the Trojans gathered there
        set_rings(r, level=(0.2, 0.35), density=(3, 12), size=(0.4, 0.8), shear=(0.0, 0.2))
    space_rows(r, ["orbit", "halo", "tide"], 2)


def t_asteroid_belts(r):
    based(r, *SPACE)
    set_rings(r, level=(0.3, 0.55), density=(5, 30), size=(0.6, 1.0), shear=(0.1, 0.5))
    if r.rng.random() < 0.5:
        set_wreck(r, r.pick("Plate", "Truss"), level=(0.15, 0.3), hits=(2, 10), snap=(0.1, 0.4), decay=(3, 12))
    set_orbit(r)
    space_rows(r, ["rings", "orbit"], 2)


def t_last_stars(r):
    based(r, *CALM)
    sleepy(r)
    set_star(r, "Red Giant", level=(0.2, 0.4), age=(0.85, 1.0), spin=(0.02, 0.1))
    set_redshift(r, amount=(0.4, 0.8), time=(60, 120))   # its range ends at 120 s
    space_rows(r, ["tide", "breath", "redshift"], 2)


RECIPES = RECIPES + [w_coronal_rain, w_venus, w_earthrise, w_lunar_seas, w_martian_winds, w_dust_devils,
                     w_jovian_storms, w_io_torus, w_ring_systems, w_ice_moons, w_ice_geysers, w_methane_rain,
                     w_ice_giant_winds, w_kuiper, w_twilight_worlds, w_binary_suns,
                     v_station_nights, v_orbital_dawns, v_spacewalks, v_solar_sails, v_tethers, v_generation_ships,
                     v_cryosleep, v_long_probes, v_heliopause, v_oort, v_first_contact, v_ark_gardens,
                     v_pulsar_beacons, v_radio_dishes, v_ion_drives, v_starship_wakes,
                     t_first_light, t_star_nurseries, t_dust_disks, t_comet_tails, t_meteor_showers, t_starquakes,
                     t_magnetars, t_supernova_remnants, t_planetary_nebulae, t_quasar_jets, t_galactic_core,
                     t_dark_matter, t_cosmic_web, t_lagrange, t_asteroid_belts, t_last_stars]


def foundation(r):
    """The conductor's floor (Foundation, 14.10.2026): most presets hold their root low under the chord;
    a few float, and none whose register has no bass. Drawn last: what the preset had stays as it was
    (a recipe that set its own foundation keeps it)."""
    if "brain_foundation" in r.p:
        return
    if int(num(r, "brain_low", 36)) >= 55 or r.rng.random() < 0.15:
        return
    r.set("brain_foundation", f(r.u(0.45, 0.85), 2))


def floor_rule(r):
    """The floor under every preset (Phase 32, 16.10.2026, after the bass audit: in a quarter of the bank the floor
    was thin -- no foundation, or one covered by rain, a harp, a bright chord): a foundation wherever the conductor
    plays, those that floated too, and Floor's share. Drawn after everything: what a preset had stays as it was."""
    if int(num(r, "brain_on", 1)) < 1:
        return
    if float(num(r, "brain_foundation", 0)) <= 0.0:
        r.set("brain_foundation", f(r.u(0.45, 0.8), 2))
    if "floor" not in r.p:
        r.set("floor", f(r.u(0.35, 0.65), 2))


#: The groups that are sleep music (the Sleep Concert and the sixteen after Night Gardens): a figure there is sung.
FIGURE_SLEEP = {"Sleep Concert", "Lullabies", "Slow Breath", "Deep Sleep", "Dream Drift", "Moonlight", "Night Rain",
                "Ocean Sleep", "Cradle", "Starfield", "Hypnagogia", "Twilight Choirs", "Warm Drones", "Snowfall",
                "Forest Night", "Slow Tides", "Afterglow"}
#: The drones and the floors: sung too, and seldom.
FIGURE_DRONE = {"Dark Drones", "Deep Space", "Organ Points", "Pressure Drones", "Sub Abysses", "Fifth Pillars",
                "Breathing Floors", "Cathedral Depths", "Abyssal Plains", "Black Monoliths", "Iron Pedals",
                "Tectonic Hum", "Cavern Drones", "Undertow", "Low Chapels", "Night Pressure", "Floors & Storms",
                "Cosmic Floors", "Quiet Universe", "Monk Drones", "Kargyraa Halls", "Giant Throats", "Event Horizons"}
#: What is struck or plucked: a figure there is a line of bells.
FIGURE_STRUCK = {"Glass", "Bells", "Keys", "Pendulums", "Shimmer", "Raindrops", "Star Streams", "Prisms", "Gong Blooms",
                 "Bronze Swells", "Shimmer Cascades", "Glass Forests", "Bamboo Groves", "Stone Gardens", "Tam-Tam Halls",
                 "Aeolian Harps", "Harp Gardens", "Deep Bells", "Balmer Bells", "Twinkling Stars", "Rainfall Grains",
                 "Thermal Snaps", "Perforated Plates"}
#: The weather and the night's animals: they have their own events, a figure joins them less often.
FIGURE_NATURE = {"Night Gardens", "Rain on Water", "Tin Roofs", "Forest Rain", "Rustling Woods", "Pine Winds", "Seashores",
                 "Pebble Beaches", "Storm Coasts", "Thunder Sheets", "Firefly Swarms", "Weather Gardens", "Distant Storms",
                 "Summer Storms", "Rolling Thunder", "Singing Lakes", "Frozen Nights", "Thin Ice", "Night Weather",
                 "Cricket Meadows", "Katydid Treetops", "Frog Ponds", "Summer Nights", "Warm Evenings", "Cool Nights",
                 "Answering Choirs", "Tuned Choruses", "Storm Choruses", "Lake Nights", "Night Concerts", "Nocturnes",
                 "Storm Gardens", "Living Storms", "Night Ecology"}


def figure_rule(r, group):
    """The figures (11.11.2026): measured as played against 322 recordings (Ultimae, Robert Rich, Steve Roach, Eno),
    the bank had a median of one and a half onsets a minute where the recordings have twenty-five, and a harmony that
    moved a quarter as often -- a standing sound, which is heard as noise however it is built. So in a little more
    than half of the presets whose conductor plays, figures come round in front of the chord: lines of two to five
    notes where the sound is a line's (short where it is struck), single sung notes -- each on its own loop, the
    voices of Music for Airports 2/1 -- in the sleep music and over the drones. Drawn after everything: what a preset
    had stays as it was."""
    if int(num(r, "brain_on", 1)) < 1 or "figures" in r.p:
        return
    sung = group in FIGURE_SLEEP or group in FIGURE_DRONE
    struck = group in FIGURE_STRUCK
    chance = 0.3 if group in FIGURE_SLEEP else 0.4 if sung else 0.35 if group in FIGURE_NATURE else 0.7 if struck else 0.6
    if r.rng.random() >= chance:
        return
    if sung:
        r.set("figures", r.pick(1, 2, 2, 3))
        r.set("figure_notes", r.pick(1, 1, 2))
        r.set("figure_every", f(r.lg(24, 60), 1))
        r.set("figure_pace", f(r.lg(2.5, 6.0), 2))
        r.set("figure_attack", f(r.lg(1.2, 4.0), 2))
        r.set("figure_release", f(r.lg(7, 16), 1))
        r.set("figure_level", f(r.u(0.3, 0.5), 2))
        r.set("figure_depth", f(r.u(0.25, 0.5), 2))
        r.set("figure_pure", f(r.u(0.4, 0.75), 2))
        r.set("figure_change", f(r.u(0.05, 0.2), 2))
    else:
        r.set("figures", r.pick(1, 2, 2, 3, 3, 4))
        r.set("figure_notes", r.pick(2, 3, 3, 4, 4, 5))
        r.set("figure_every", f(r.lg(14, 38), 1))
        r.set("figure_pace", f(r.lg(0.5, 2.4), 2))
        r.set("figure_attack", f(r.lg(0.008, 0.05) if struck else r.lg(0.04, 0.6), 3))
        r.set("figure_release", f(r.lg(3.5, 9) if struck else r.lg(3, 9), 1))
        r.set("figure_level", f(r.u(0.45, 0.8), 2))
        r.set("figure_depth", f(r.u(0.08, 0.35), 2))
        r.set("figure_pure", f(r.u(0.55, 0.9), 2))
        r.set("figure_change", f(r.u(0.15, 0.4), 2))
    if r.rng.random() < 0.3:
        r.set("figure_register", r.pick(-12, -7, -5, 5, 7, 12))


#: The long loop (19.11.2026): where Robert Rich's sleep-concert loops belong -- the sleep music itself, ...
LOOP_SLEEP = FIGURE_SLEEP
#: ... the memories, dreams and phantoms, where a sound that comes round again is the point, ...
LOOP_MEMORY = {"Ghosts & Memory", "Memory Palaces", "Night Memories", "Dreaming Rooms", "Inner Voices", "Phantom Choirs",
               "Phantom Gardens", "Lucid Dreams", "Elsewhere", "Premonitions", "Time Mirrors", "Lingering Waves",
               "Choirs", "Endless Ritardando", "Night Arcs", "Nocturnes", "Lake Nights", "Inside the Cloud"}
#: ... and the drones and the halls, more seldom.
LOOP_DRONE = FIGURE_DRONE | {"Resonant Halls", "Cathedral Years", "Eroded Halls", "Growing Halls", "Halo Chapels",
                             "Chapel Air",
                             # Phase 38 (02.12.2026): the still places of space
                             "Earthrise", "Kuiper Drift", "Generation Ships", "Cryosleep", "Oort Cloud", "Dark Matter",
                             "Lagrange Points", "Last Stars"}


#: Per preset, the share of the loop's drawn Mix it keeps (work/presets/loop_trim.json, remeasure_loop.py): where the
#: loop measured more than 3 dB over the preset without it -- a feedback near 0.9 sums a held sound over many rounds --
#: its Mix comes down, so the loop plays with the sound and does not take it over.
LOOP_TRIM = ROOT / "work" / "presets" / "loop_trim.json"


def loop_rule(r, group, name=None, trim=None):
    """The long loop (LongLoop, loop_*; in the engine since 20.10.2026, in no preset until now): Rich's sleep concerts
    circle what is played on a tape loop of many seconds, each round darker and softer. In the sleep music a little
    more than half of the presets get it, in the memories and dreams somewhat less than half, in the drones and halls
    a third; nowhere else -- not what is struck, not the weather, not the bright or the quick. Not where the conductor
    hurries (a chord a round would pile up) and not where an echo or the melt already smears the sound. Drawn after
    everything: what a preset had stays as it was."""
    if "loop_mix" in r.p:
        return
    chance = 0.55 if group in LOOP_SLEEP else 0.45 if group in LOOP_MEMORY else 0.3 if group in LOOP_DRONE else 0.0
    if chance <= 0.0 or r.rng.random() >= chance:
        return
    chords = int(num(r, "auto_mode", 1)) == 1
    if chords and num(r, "auto_rate", 120) < 45:
        return
    if not chords and num(r, "brain_rate", 25) < 12:
        return
    if num(r, "delay_mix", 0) > 0.35 or num(r, "melt_mix", 0) > 0.45:
        return
    sleep = group in LOOP_SLEEP
    mix = r.u(0.2, 0.42) if sleep else r.u(0.15, 0.34)
    r.set("loop_mix", f(mix * (trim or {}).get(name, 1.0), 2))
    r.set("loop_time", f(r.lg(8, 15.5), 1))
    r.set("loop_feedback", f(r.u(0.84, 0.93) if sleep else r.u(0.8, 0.9), 2))
    r.set("loop_tone", f(r.lg(1500, 4200), 0))
    r.set("loop_drive", f(r.u(0.15, 0.45), 2))
    r.set("loop_to_far", f(r.u(0.2, 0.5), 2))


def build():
    """The bank: per group 64 presets, each a name, its parameters and its matrix."""
    levels = json.loads(LEVELS.read_text()) if LEVELS.exists() else {}
    loop_trim = json.loads(LOOP_TRIM.read_text()) if LOOP_TRIM.exists() else {}
    bank = []
    for g, (group, recipe) in enumerate(zip(GROUPS, RECIPES)):
        adjectives, nouns = NAMES[group]
        names = [f"{a} {n}" for a in adjectives for n in nouns]
        random.Random(1000 + g).shuffle(names)
        for i in range(64):
            r = Recipe(random.Random(g * 1000 + i))
            recipe(r)
            if g < 16:   # a new group's recipe brings its sound's effects itself
                effects(r, group)
                motion_effects(r, group)
                p9_effects(r, group)
                p10_effects(r, group)
            if g < 48:   # phase 13 drawn last: what the preset had stays as it was
                p13_effects(r, group)
            if g < 64:   # and phase 16 after it
                p16_effects(r, group)
            if g < 80:   # and phase 17 after that
                p17_effects(r, group)
            foundation(r)   # and the conductor's floor after everything
            if g < 96:   # and phase 26 after it, so what a preset had stays as it was
                p26_effects(r, GROUPS[g])
            floor_rule(r)   # and the floor under every preset (Phase 32), after everything
            figure_rule(r, group)   # and the figures in front of the chord (11.11.2026), after that
            # ... and out again (25.11.2026). Rene, 25.11.2026: "Die Near-Melodien im Eno-Style klingen furchtbar ... der reine Klang ist viel zu langweilig und passt nicht zum Rest, zum anderen aber auch die Melodie an fuer sich. Das sollten wir weglassen, wenn wir es nicht substantiell verbessern koennen." The rule is still drawn, so the long loop below draws as it did.
            # The figures themselves left the instrument on 29.11.2026 (Rene: "Das klingt einfach Mist. Das sollte wieder raus"); the rule stays drawn and dropped for the same reason.
            for k in [k for k in r.p if k.startswith("figure")]:
                r.p.pop(k)
            loop_rule(r, group, names[i], loop_trim)   # and the long loop where it belongs (19.11.2026), last
            r.p.pop("_sleep", None)   # the sleep modulations' bookkeeping, not a parameter
            assert len(r.rows) <= 16, (group, i, r.rows)
            name = names[i]
            if name in levels:   # the measured level, brought to the common one (at most 18 dB either way)
                r.set("master_gain", f(max(-30.0, min(12.0, TARGET_DB - levels[name])), 2))
            rich_pace.paced(r.p)   # the conductor at Rich's pace (29.11.2026, rich_pace.py)
            bank.append((name, g, " ".join(f"{k}={v}" for k, v in r.p.items()), ";".join(r.rows)))
    all_names = [name for name, *_ in bank]
    assert len(set(all_names)) == len(all_names), "preset names repeat"
    return bank


def main():
    bank = build()
    lines = ["// Generated by Tools/presets/make_presets.py -- do not edit; edit the script and run it again.",
             f"/// The factory presets: {len(GROUPS)} groups of 64 (Presets.h).",
             "const Preset Presets[] = {"]
    for name, g, params, mod in bank:
        lines.append(f'    {{ "{name}", {g}, "{params}", "{mod}" }},')
    lines.append("};")
    OUT.write_bytes(("\n".join(lines) + "\n").encode("utf-8"))
    levelled = "levelled" if LEVELS.exists() else "not levelled yet (run additiv_presets)"
    print(f"{len(bank)} presets in {len(GROUPS)} groups -> {OUT} ({levelled})")


if __name__ == "__main__":
    main()
