"""Freesound recordings tried for each impact sound set (fetch_impact_sounds.py keeps only the CC0 ones).

Each set is built from synthesis (always) layered with short real hits cut from these takes when they are there,
so a missing or non-CC0 recording only makes that set lean more on synthesis.
"""
SOURCES = {
    # A steel plate hit: the splat and ping of metal struck hard.
    "Steel": [262516, 592960, 182240, 182262],
    # Soil: a bullet or a stone thumping into dirt.
    "Dirt": [789388, 150837, 150838, 150839, 319222],
    # Dry leaves on the forest floor crunching (437356 dropped: a steady rustle, not a hit).
    "Litter": [460236, 407654, 421616],
    # Sawn wood and logs knocked hard.
    "Wood": [319226, 325267, 325271, 245293, 269717],
    # Rock and stone cracking, chips and pebbles scattering.
    "Rock": [179360, 431019, 569503],
    "Gravel": [179341, 567249],
    # Paper and cardboard punched.
    "Paper": [369746, 561496, 198233],
    # Ricochets: a deformed bullet whining away.
    "Ricochet": [30932, 148840, 148827],
}
