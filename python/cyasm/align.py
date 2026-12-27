"""The partials of bars and bells, given the same number in zones that play together.

Between two recorded notes, the player blends partial k of one with partial k of the other. That is
right for harmonics. Free ratios are numbered as they were found, so that one more weak partial in
a zone shifts all those above it, and the blend plays tones that are in neither. Here a mode of the
instrument keeps its number from one pitch to the next, followed by its ratio. A zone without it has
it silent, at the ratio that its neighbours give it.

Only neighbouring pitches play together, so that a number serves again once its mode is far enough.
When there are still too few, the weakest partials share theirs, where it is heard the least: no
partial is ever left out.
"""
from __future__ import annotations

import numpy as np

from .model import Zone

# A mode's ratio changes by less than this from one pitch to the next (bars are not tuned alike).
FARTHEST = 0.04
# What the player plays without being asked for more (cyasm::InstrumentConfig).
MOST_PARTIALS = 96
# A number is free again for another mode this many pitches after its last one.
APART = 3


def align_partials(zones: list[Zone], most: int = MOST_PARTIALS) -> bool:
    """Renumbers the partials of the zones, in place, when one of them has free ratios. Returns
    whether it did."""
    if len(zones) < 2 or all(zone.ratios is None for zone in zones):
        return False
    ratios, levels = [], []
    for zone in zones:
        k = np.arange(1, zone.harmonics.shape[1] + 1, dtype=np.float64)
        ratios.append(k * np.sqrt(1.0 + zone.inharmonicity * k * k) if zone.ratios is None
                      else np.asarray(zone.ratios, dtype=np.float64))
        peak = np.max(zone.harmonics, axis=0, initial=0.0)
        levels.append(peak / max(np.max(peak, initial=0.0), 1e-12))
    most = max(most, max(len(each) for each in ratios))
    pitches = sorted({zone.root_note for zone in zones})
    place = np.array([pitches.index(zone.root_note) for zone in zones])

    # From the lowest pitch up: every partial, the strongest first, takes its mode's number.
    ratio_of = np.ones(most)             # Each number's ratio, where it was last given.
    level_of = np.zeros(most)            # Its strongest level at that pitch.
    seen = np.full(most, -APART - 1)     # That pitch.
    number_of = [np.zeros(0, dtype=int)] * len(zones)
    for index in sorted(range(len(zones)), key=lambda index: (place[index], -zones[index].velocity)):
        here = place[index]
        number_of[index] = np.full(len(ratios[index]), -1)
        open_ = np.ones(most, dtype=bool)
        for partial in np.argsort(-levels[index], kind="stable"):
            ratio, level = ratios[index][partial], levels[index][partial]
            alive = here - seen < APART
            apart = np.abs(np.log(ratio_of / ratio))
            same = np.where(open_ & alive, apart, np.inf)
            unused = np.nonzero(open_ & ~alive)[0]
            if np.min(same) < FARTHEST:
                number = int(np.argmin(same))
            elif len(unused):
                number = int(unused[0])
            else:
                number = int(np.argmin(np.where(open_, apart * (level_of + level), np.inf)))
            open_[number] = False
            number_of[index][partial] = number
            if seen[number] < here or level > level_of[number]:
                ratio_of[number], level_of[number], seen[number] = ratio, level, here

    # The ratio of every number in every zone: its own, else that of its nearest neighbours, the
    # strongest above all.
    table = np.full((len(zones), most), np.nan)
    weight = np.zeros((len(zones), most))
    for index, numbers in enumerate(number_of):
        table[index, numbers] = np.log(ratios[index])
        weight[index, numbers] = levels[index] ** 2 + 1e-12
    used = np.nonzero(np.any(weight > 0.0, axis=0))[0]
    filled = table.copy()
    for index in range(len(zones)):
        apart = np.abs(place - place[index])
        for number in used[np.isnan(table[index, used])]:
            known = weight[:, number] > 0.0
            near = known & (apart == np.min(apart[known]))
            filled[index, number] = np.average(table[near, number], weights=weight[near, number])
    # From the lowest to the highest, as `brightness` counts them.
    order = used[np.argsort(np.median(filled[:, used], axis=0), kind="stable")]

    for index, zone in enumerate(zones):
        own = np.full(most, -1)
        own[number_of[index]] = np.arange(len(number_of[index]))
        own = own[order]

        def renumbered(values, silent=0.0):
            values = np.asarray(values, dtype=np.float64)
            out = np.full(values.shape[:-1] + (len(own),), silent)
            out[..., own >= 0] = values[..., own[own >= 0]]
            return out

        zone.harmonics = renumbered(zone.harmonics)
        zone.ratios = np.exp(filled[index, order])
        zone.inharmonicity = 0.0
        if zone.balance is not None:
            zone.balance = renumbered(zone.balance)
            zone.phase = renumbered(zone.phase, np.nan)
        if zone.head_phase is not None and len(zone.head_phase):
            zone.head_phase = renumbered(zone.head_phase)
    # A silent partial still counts in the blend of the phases: it has those of the nearest zone.
    wide = [zone for zone in zones if zone.phase is not None]
    phases = [zone.phase.copy() for zone in wide]
    for zone in wide:
        for other in np.argsort([abs(other.root_note - zone.root_note) for other in wide], kind="stable"):
            zone.phase = np.where(np.isnan(zone.phase), phases[other], zone.phase)
        zone.phase = np.nan_to_num(zone.phase)
    return True
