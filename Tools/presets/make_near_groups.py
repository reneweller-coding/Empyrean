#!/usr/bin/env python3
"""Each factory group's artist table for the near layer's Auto: Core/src/NearGroups.inc (29.11.2026).

Noctuary's Auto gives a share of every pack's presets a foreground from its artist's list (NearAuto.inc, Rene's
near_by_artist.json): the sleep concert's flutes, bows and bowls, the shortwave's beacons and dials. Empyrean's
factory bank has no packs but 304 groups; each group borrows the list of the Noctuary pack closest to it in what it
is -- a group of lullabies the sleep concert's, a group of whistlers the far relay's, a group of gongs the frozen
gong's. The mapping is below, by name; the script checks every group against Presets.cpp and every pack against the
mirror's NearAuto.inc, and writes the table in the bank's group order.

Usage: python Tools/presets/make_near_groups.py   (from the repository root)
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

#: Empyrean's group -> Noctuary's pack (its artist table)
GROUPS = {
    # sounds
    "Sleep Concert": "Sleep Concert", "Choirs": "Temple of Air", "Glass": "Glass Vitrine", "Bells": "Bowl Temple",
    "Strings": "Strings at Rest", "Organs": "Vast Chord", "Air & Noise": "Temple of Air",
    "Deep Space": "Cosmic Procession", "Glissandi": "Slow Unfolding", "Pendulums": "Slow Carousel",
    "Waves": "River Loops", "Shepard & Tides": "Slow Unfolding", "Shimmer": "Planetary",
    "Dark Drones": "Northern Dark", "Microtonal": "Silk Road Space", "Keys": "Painted Field",
    # living systems
    "Living Fields": "Gentle Systems", "Turing Gardens": "Gentle Systems", "Synchrony": "Modular Nocturne",
    "Flocks": "Forest Rite", "Ripples": "Water Hymn", "Melting Spectra": "Dream Depth",
    "Spectral Cascades": "Signal Algorithm", "Resonant Halls": "Vast Chord", "Ghosts & Memory": "Ghost Signal",
    "Strange Attractors": "Signal Algorithm", "Reservoir Minds": "Modular Nocturne", "Self-Listening": "Chamber Grey",
    "Gravity Wells": "Atom Space", "Smear & Dispersion": "Dream Depth", "Lattices & Beats": "Pulsar Field",
    "Night Gardens": "Forest Rite",
    # sleep concerts
    "Lullabies": "Sleep Concert", "Slow Breath": "Sleep Concert", "Deep Sleep": "Sleep Concert",
    "Dream Drift": "Dream Depth", "Moonlight": "Painted Field", "Night Rain": "Harbour Rain",
    "Ocean Sleep": "River Loops", "Cradle": "Sleep Concert", "Starfield": "Planetary", "Hypnagogia": "Dream Depth",
    "Twilight Choirs": "Temple of Air", "Warm Drones": "Vast Chord", "Snowfall": "Arctic Loop",
    "Forest Night": "Forest Rite", "Slow Tides": "River Loops", "Afterglow": "Desert Ember",
    # visions
    "Kaleidoscopes": "Glass Vitrine", "Tunnels": "Corridor", "Spirals": "Slow Carousel", "Ink & Flow": "Water Hymn",
    "Feedback Loops": "Loop Studio", "Raindrops": "Harbour Rain", "Star Streams": "Long Transit",
    "Moire Veils": "Fog City", "Stretched Worlds": "Slow Unfolding", "Shifted Metals": "Frozen Gong",
    "Comb Phasers": "Tape Saturation", "Barber Poles": "Slow Carousel", "Painted Light": "Painted Field",
    "Prisms": "Glass Vitrine", "Alien Harmony": "Star Rite", "Dream Machines": "Machine Depths",
    # swarms and currents
    "Swarms": "Pulsar Field", "Splinters": "Street Resonance", "Chimeras": "Hybrid Melancholy",
    "Twin Swarms": "Pulsar Field", "Currents": "River Loops", "Vortex Streets": "Weather Station",
    "Ink Plumes": "Water Hymn", "Islands": "Silk Road Space", "Labyrinths": "Corridor",
    "Archipelagos": "Silk Road Space", "Gong Blooms": "Frozen Gong", "Bronze Swells": "Low Brass Swell",
    "Shimmer Cascades": "Planetary", "Pressure Pads": "Hull Rumble", "Expressive Voices": "Water Tower Voices",
    "Living Storms": "Weather Station",
    # halls and orbits
    "Growing Halls": "Vast Chord", "Eroded Halls": "Millstone", "Cathedral Years": "Vast Chord",
    "Worn Stone": "Ritual Stone", "Slow Clocks": "Slow Carousel", "Quickened Air": "Temple of Air",
    "Gravity Lenses": "Atom Space", "Lingering Waves": "River Loops", "Orbits": "Planetary",
    "Cyclotrons": "Machine Depths", "Planetaria": "Planetary", "Magnetic Choirs": "Void Station",
    "Event Horizons": "Void Station", "Memory Palaces": "Chamber Grey", "Celestial Mechanics": "Cosmic Procession",
    "Living Architecture": "Gentle Systems",
    # lives
    "Overblown Flutes": "Silk Road Space", "Breath Registers": "Temple of Air", "Four Seasons": "Painted Field",
    "Turning Years": "Slow Unfolding", "Avalanches": "Arctic Loop", "Glacier Calving": "Arctic Loop",
    "Subterranea": "Deep Earth", "Period Doubling": "Modular Nocturne", "Halo Horizons": "Planetary",
    "Aurora Curtains": "Northern Dark", "Rainfall Grains": "Harbour Rain", "Breathing Grains": "Temple of Air",
    "Breather Chains": "Modular Nocturne", "Harmonic Ecology": "Gentle Systems", "Night Ecology": "Forest Rite",
    "Wild Harmonics": "Star Rite",
    # dreams
    "Phantom Choirs": "Ghost Signal", "Inner Voices": "Water Tower Voices", "Talbot Carpets": "Glass Vitrine",
    "Bloch Tides": "Atom Space", "Glass Forests": "Glass Vitrine", "Bamboo Groves": "Silk Road Space",
    "Wind Tubes": "Temple of Air", "Temple Winds": "Temple of Air", "Storm Gardens": "Weather Station",
    "Dreaming Rooms": "Dream Depth", "Night Memories": "Ghost Signal", "Premonitions": "Ghost Signal",
    "Breathing In": "Sleep Concert", "Phantom Gardens": "Ghost Signal", "Lucid Dreams": "Dream Depth",
    "Elsewhere": "Long Transit",
    # weather
    "Rain on Water": "Harbour Rain", "Tin Roofs": "Harbour Rain", "Forest Rain": "Forest Rite",
    "Stone Gardens": "Ritual Stone", "Rustling Woods": "Forest Rite", "Pine Winds": "Forest Rite",
    "Seashores": "River Loops", "Pebble Beaches": "Field Recordings", "Storm Coasts": "Weather Station",
    "Tam-Tam Halls": "Frozen Gong", "Thunder Sheets": "Weather Station", "Swarm Rings": "Pulsar Field",
    "Firefly Swarms": "Forest Rite", "Slime Veins": "Hybrid Melancholy", "Mycelium Nights": "Vegetal Drone",
    "Weather Gardens": "Weather Station",
    # rooms
    "Chapel Air": "Bowl Temple", "Stone Halls": "Millstone", "Curtained Rooms": "Chamber Grey",
    "Walking Rooms": "Corridor", "Standing Waves": "Vast Chord", "Halo Rings": "Bowl Temple",
    "Counter Halos": "Bowl Temple", "Edge States": "Signal Algorithm", "Still Halos": "Sustain",
    "Halo Chapels": "Bowl Temple", "Quantum Harmony": "Atom Space", "Interference Nights": "Pulsar Field",
    "Tonnetz Walks": "Silk Road Space", "Quantum Halos": "Atom Space", "Resonant Spaces": "Vast Chord",
    "Topologies": "Signal Algorithm",
    # night
    "Aeolian Harps": "Strings at Rest", "Harp Gardens": "Strings at Rest", "Distant Storms": "Weather Station",
    "Summer Storms": "Weather Station", "Rolling Thunder": "Weather Station", "Singing Lakes": "Water Hymn",
    "Frozen Nights": "Arctic Loop", "Thin Ice": "Arctic Loop", "Twin Streams": "River Loops",
    "Fusion Choirs": "Temple of Air", "Parting Clouds": "Fog City", "Endless Ritardando": "Slow Carousel",
    "Endless Accelerando": "Slow Carousel", "Night Arcs": "Northern Dark", "Inside the Cloud": "Fog City",
    "Night Weather": "Weather Station",
    # chorus
    "Cricket Meadows": "Still Meadow", "Katydid Treetops": "Forest Rite", "Frog Ponds": "Water Hymn",
    "Summer Nights": "Still Meadow", "Warm Evenings": "Desert Ember", "Cool Nights": "Northern Dark",
    "Answering Choirs": "Temple of Air", "Tuned Choruses": "Still Meadow", "Time Mirrors": "Ghost Signal",
    "Reverse Halls": "Ghost Signal", "Mirror Chapels": "Bowl Temple", "Converging Halos": "Bowl Temple",
    "Storm Choruses": "Weather Station", "Lake Nights": "Water Hymn", "Night Concerts": "Sleep Concert",
    "Nocturnes": "Modular Nocturne",
    # deep floors
    "Organ Points": "Vast Chord", "Pressure Drones": "Hull Rumble", "Sub Abysses": "Deep Earth",
    "Fifth Pillars": "Vast Chord", "Breathing Floors": "Deep Earth", "Cathedral Depths": "Vast Chord",
    "Abyssal Plains": "Deep Earth", "Black Monoliths": "Machine Depths", "Iron Pedals": "Hull Rumble",
    "Tectonic Hum": "Deep Earth", "Cavern Drones": "Deep Earth", "Undertow": "Deep Earth",
    "Low Chapels": "Bowl Temple", "Night Pressure": "Northern Dark", "Deep Bells": "Frozen Gong",
    "Floors & Storms": "Weather Station",
    # stars and gravity
    "Sun Songs": "Desert Ember", "Red Giants": "Cosmic Procession", "White Dwarfs": "Cosmic Procession",
    "Spinning Stars": "Pulsar Field", "Ageing Stars": "Cosmic Procession", "Star Choirs": "Star Rite",
    "Accretion Disks": "Atom Space", "Falling Light": "Planetary", "Einstein Rings": "Atom Space",
    "Mergers": "Void Station", "Distant Mergers": "Void Station", "Redshift Halls": "Long Transit",
    "Receding Light": "Long Transit", "Cosmic Floors": "Cosmic Procession", "Quiet Universe": "Planetary",
    "Gravity's Choir": "Star Rite",
    # light
    "Twinkling Stars": "Planetary", "Turbulent Light": "Atom Space", "Hydrogen Choirs": "Star Rite",
    "Balmer Bells": "Bowl Temple", "Zeeman Fields": "Atom Space", "Dark Lines": "Northern Dark",
    "Nebula Glow": "Planetary", "Derelict Hulls": "Hull Rumble", "Orbital Tanks": "Hull Rumble",
    "Broken Trusses": "Machine Depths", "Perforated Plates": "Street Resonance", "Thermal Snaps": "Machine Depths",
    "Deep Channels": "Deep Earth", "Ocean Crossings": "Long Transit", "Whale Roads": "Deep Earth",
    "Lost Signals": "Shortwave Dark",
    # plasma and voice
    "Whistler Nights": "Far Relay", "Sferic Storms": "Far Relay", "Dawn Choruses": "Far Relay",
    "Radio Auroras": "Shortwave Dark", "Plasma Hiss": "Shortwave Dark", "VLF Receivers": "Far Relay",
    "Monk Drones": "Ritual Stone", "Kargyraa Halls": "Ritual Stone", "Giant Throats": "Ritual Machine",
    "Vowel Tides": "Water Tower Voices", "Abyssal Choirs": "Deep Earth", "Overtone Caves": "Ritual Stone",
    "Throat & Thunder": "Drum Procession", "Cosmic Chant": "Star Rite", "Ionosphere": "Far Relay",
    "Voices of the Void": "Void Station",
    # worlds and moons (Phase 38, 02.12.2026)
    "Coronal Rain": "Planetary", "Venus Clouds": "Weather Station", "Earthrise": "Cosmic Procession",
    "Lunar Seas": "Field Absence", "Martian Winds": "Desert Ember", "Dust Devils": "Weather Station",
    "Jovian Storms": "Weather Station", "Io Torus": "Far Relay", "Ring Systems": "Glass Vitrine",
    "Ice Moons": "Arctic Loop", "Ice Geysers": "Arctic Loop", "Methane Rain": "Harbour Rain",
    "Ice Giant Winds": "Northern Dark", "Kuiper Drift": "Arctic Loop", "Twilight Worlds": "Desert Ember",
    "Binary Suns": "Planetary",
    # ships and voyages
    "Station Nights": "Void Station", "Orbital Dawns": "Planetary", "Spacewalks": "Void Station",
    "Solar Sails": "Planetary", "Singing Tethers": "Far Relay", "Generation Ships": "Long Transit",
    "Cryosleep": "Sleep Concert", "Long Probes": "Far Relay", "Heliopause": "Shortwave Dark",
    "Oort Cloud": "Arctic Loop", "First Contact": "Signal Algorithm", "Ark Gardens": "Gentle Systems",
    "Pulsar Beacons": "Pulsar Field", "Radio Dishes": "Shortwave Dark", "Ion Drives": "Machine Depths",
    "Starship Wakes": "Long Transit",
    # deep time and its cataclysms
    "First Light": "Cosmic Procession", "Star Nurseries": "Star Rite", "Dust Disks": "Planetary",
    "Comet Tails": "Long Transit", "Meteor Showers": "Far Relay", "Starquakes": "Deep Earth",
    "Magnetars": "Pulsar Field", "Supernova Remnants": "Cosmic Procession", "Planetary Nebulae": "Planetary",
    "Quasar Jets": "Signal Algorithm", "Galactic Core": "Cosmic Procession", "Dark Matter": "Northern Dark",
    "Cosmic Web": "Atom Space", "Lagrange Points": "Planetary", "Asteroid Belts": "Hull Rumble",
    "Last Stars": "Cosmic Procession",
}


def group_names():
    """The bank's group names in order (Core/src/Presets.cpp, PresetGroupNames)."""
    s = open(os.path.join(ROOT, "Core", "src", "Presets.cpp"), encoding="utf-8").read()
    block = s[s.index("PresetGroupNames[NumPresetGroups] = {"):]
    block = block[:block.index("};")]
    return re.findall(r'"((?:[^"\\]|\\.)*)"', block.split("{", 1)[1])


def pack_names():
    """Noctuary's packs with a near table (the mirror's NearAuto.inc)."""
    s = open(os.path.join(ROOT, "Core", "near", "src", "NearAuto.inc"), encoding="utf-8").read()
    return set(re.findall(r'\{ "([^"]+)", [0-9.]+f, \d+, \d+ \}', s))


def main():
    groups, packs = group_names(), pack_names()
    if len(groups) != 304:   # Phase 38 (02.12.2026): 48 groups more
        sys.exit(f"make_near_groups: {len(groups)} groups in Presets.cpp, 304 expected")
    missing = [g for g in groups if g not in GROUPS]
    unknown = sorted({p for p in GROUPS.values() if p not in packs})
    stray = [g for g in GROUPS if g not in groups]
    if missing or unknown or stray:
        sys.exit(f"make_near_groups: groups without a pack {missing}, unknown packs {unknown}, stray {stray}")
    out = ["// Generated by Tools/presets/make_near_groups.py -- do not edit; edit the script and run it again.",
           "/// Each factory group's artist table for the near layer's Auto: the Noctuary pack (NearAuto.inc) it draws",
           "/// its foregrounds from, in the bank's group order.",
           "static const char *const NearGroupPacks[] = {"]
    for g in groups:
        out.append(f'    "{GROUPS[g]}",   // {g}')
    out.append("};")
    path = os.path.join(ROOT, "Core", "src", "NearGroups.inc")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    used = len(set(GROUPS.values()))
    print(f"make_near_groups: {len(groups)} groups onto {used} of Noctuary's {len(packs)} packs -> {path}")


if __name__ == "__main__":
    main()
