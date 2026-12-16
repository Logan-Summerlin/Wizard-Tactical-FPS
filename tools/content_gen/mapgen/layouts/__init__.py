"""Layouts of the committed maps. Each module exposes ``NAME``, ``TITLE`` and
``build() -> MapFile``; tools/content_gen/build_maps.py writes them to
content/maps/<NAME>.map."""

from . import ashford_gb, ashford_keep, gb_box, lab_movement

ALL = [gb_box, lab_movement, ashford_gb, ashford_keep]
