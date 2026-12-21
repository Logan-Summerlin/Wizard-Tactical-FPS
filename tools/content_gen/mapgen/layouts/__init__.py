"""Layouts of the committed maps. Each module exposes ``NAME``, ``TITLE`` and
``build() -> MapFile``; tools/content_gen/build_maps.py writes them to
content/maps/<NAME>.map."""

from . import (ashford_gb, ashford_keep, ashford_mvp, emberforge, frostmere_harbor, gb_box, lab_movement,
               mirewood_abbey, velthar_spire)

ALL = [gb_box, lab_movement, ashford_gb, ashford_mvp,
       ashford_keep, mirewood_abbey, velthar_spire, emberforge, frostmere_harbor]
