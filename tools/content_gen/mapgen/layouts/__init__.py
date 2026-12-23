"""The maps. Each module exposes NAME, TITLE and build() -> MapFile; tools/content_gen/build_maps.py writes them."""

from . import (ashford_gb, ashford_keep, ashford_mvp, emberforge, frostmere_harbor, gb_box, lab_movement,
               mirewood_abbey, spike_d, velthar_spire)

ALL = [gb_box, lab_movement, spike_d, ashford_gb, ashford_mvp,
       ashford_keep, mirewood_abbey, velthar_spire, emberforge, frostmere_harbor]
