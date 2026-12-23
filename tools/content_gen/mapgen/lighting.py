"""Lighting recipes: worldspawn keys, sun and sky, and fixture strengths that
meet the pre-alpha visibility rules (PREALPHA_PLAN §6, PROJECT_PLAN §14.3).

Targets, measured on the compiled map by tools/ci/map_report.py:

* light floor: no more than 1% of the playable-floor luxels below 22%
  brightness (luxel byte 28.2; 128 = full bright),
* brightness band: mean luxel 85-150 over all lit faces,
* no pitch-dark corner and no blown-out area (luxels at 255),
* Nexus A warm, Nexus B cool.

Three recipes, found by compiling test rooms with ericw-tools v0.18.1 through
``grimc bridge`` (light -extra4 -bounce; the numbers are in
tools/content_gen/mapgen/README.md, "Lighting recipe"):

* :data:`GOLDEN_HOUR` -- an outdoor day map with a low warm sun (Ashford),
* :data:`OVERCAST` -- a bright overcast outdoor map (Mirewood, Frostmere's quay),
* :data:`INDOOR` -- a map lit by its fixtures (Vel'Thar, Emberforge, Frostmere).

ericw facts the values rest on: a luxel byte is about half the light value
(``_minlight 64`` -> byte 32 = 25%); the bridge's WAD has no pixels, so ericw
bounces light off white surfaces, which ``_bouncescale`` halves; the sky dome
(``light_environment._ambient`` -> ``_sunlight2``) lights only faces that see
sky, so roofed parts of an outdoor map need fixtures or fill lights too.
Only keys in content/defs/entities.gdf are used (worldspawn ``_minlight``,
``_minlight_color``, ``_bouncescale``, ``_dirt``; ``light_environment``).
"""

from __future__ import annotations

from dataclasses import dataclass, field
from typing import Sequence

from .mapfile import MapFile, point_entity

#: Light colours (0-255) of the fixtures. A is warm, B is cool (§14.3).
WARM = (255, 170, 96)
TORCH = (255, 150, 60)
CANDLE = (255, 190, 120)
NEUTRAL = (255, 240, 220)
COOL = (150, 180, 255)
ARCANE = (170, 110, 255)
EMBER = (255, 110, 40)
SITE_COLOURS = {"A": WARM, "B": COOL}

#: Light styles (content/defs/lightstyles.gdf).
STYLE_TORCH = 1
STYLE_PULSE = 2
STYLE_CANDLE = 4
STYLE_LANTERN = 8


#: info_map_params round time of the shipped maps, seconds (PREALPHA_PLAN §4.2).
ROUND_TIME = 100


@dataclass(frozen=True)
class Fixture:
    """A light's strength: ericw ``light`` value and ``wait`` (fade scale:
    smaller reaches farther; about value / wait units of reach)."""

    value: int
    wait: float


@dataclass(frozen=True)
class Recipe:
    """Everything a map's lighting needs besides its fixtures' positions."""

    name: str
    minlight: int
    minlight_color: tuple[int, int, int] = (255, 255, 255)
    bouncescale: float = 0.5
    dirt: int = 0
    #: light_environment keys (None: no sun or sky dome).
    sun: dict | None = None
    #: Neutral fill light for rooms (see :func:`fill_lights`).
    fill: Fixture = Fixture(200, 0.5)
    fill_spacing: float = 384
    #: Fixture strengths used by mapgen.prefabs.lights.
    fixtures: dict[str, Fixture] = field(default_factory=dict)
    #: Fog of info_map_params (colour, start, end).
    fog: tuple[tuple[int, int, int], int, int] = ((48, 52, 72), 1536, 6000)

    def fixture(self, kind: str) -> Fixture:
        return self.fixtures.get(kind, DEFAULT_FIXTURES[kind])


DEFAULT_FIXTURES: dict[str, Fixture] = {
    "torch": Fixture(230, 0.6),
    "brazier": Fixture(220, 0.55),
    "lantern": Fixture(200, 0.6),
    "arcane": Fixture(220, 0.5),
    "candles": Fixture(160, 0.8),
    "forge": Fixture(240, 0.5),
    "lava": Fixture(200, 0.6),
    "pad": Fixture(160, 0.8),
    "chandelier": Fixture(220, 0.55),
    "site": Fixture(170, 0.7),
}

GOLDEN_HOUR = Recipe(
    name="golden_hour",
    minlight=64,
    minlight_color=(255, 236, 214),
    sun={"angle": 225, "pitch": -45, "_light": 220, "_color": (255, 206, 150), "_ambient": 400,
         "_ambient_color": (190, 200, 230), "_penumbra": 2},
    fill=Fixture(220, 0.5),
    fog=((150, 120, 96), 2048, 9000),
)

OVERCAST = Recipe(
    name="overcast",
    minlight=72,
    minlight_color=(236, 240, 244),
    sun={"angle": 200, "pitch": -60, "_light": 150, "_color": (230, 236, 240), "_ambient": 340,
         "_ambient_color": (214, 222, 230), "_penumbra": 8},
    fill=Fixture(220, 0.5),
    fog=((150, 156, 150), 1536, 7000),
)

INDOOR = Recipe(
    name="indoor",
    minlight=64,
    minlight_color=(240, 236, 255),
    sun=None,
    fill=Fixture(220, 0.45),
    fill_spacing=384,
    fog=((40, 40, 56), 2048, 8000),
)

RECIPES = {r.name: r for r in (GOLDEN_HOUR, OVERCAST, INDOOR)}


def apply(m: MapFile, recipe: Recipe, sun_origin: Sequence[float] = (0, 0, 0)) -> None:
    """Worldspawn light keys and the ``light_environment`` of ``recipe``
    (place ``sun_origin`` anywhere inside the map)."""
    ws = m.worldspawn
    ws.set("_minlight", recipe.minlight)
    if recipe.minlight_color != (255, 255, 255):
        ws.set("_minlight_color", recipe.minlight_color)
    ws.set("_bouncescale", recipe.bouncescale)
    if recipe.dirt:
        ws.set("_dirt", recipe.dirt)
    if recipe.sun:
        m.add(point_entity("light_environment", sun_origin, **recipe.sun))


def map_params(m: MapFile, recipe: Recipe, origin: Sequence[float], sky: str, roundtime: int = ROUND_TIME,
               palette: str = "") -> None:
    """``info_map_params`` with the pre-alpha round time and the recipe's fog."""
    colour, start, end = recipe.fog
    keys: dict[str, object] = {"roundtime": roundtime, "skyname": sky, "fog_color": colour, "fog_start": start,
                               "fog_end": end}
    if palette:
        keys["palette"] = palette
    m.add(point_entity("info_map_params", origin, **keys))


def light(m: MapFile, pos: Sequence[float], fixture: Fixture, colour: Sequence[int] = NEUTRAL, style: int = 0) -> None:
    keys: dict[str, object] = {"light": fixture.value, "_color": tuple(colour), "wait": fixture.wait}
    if style:
        keys["style"] = style
    m.add(point_entity("light", pos, **keys))


def fill_lights(m: MapFile, mins: Sequence[float], maxs: Sequence[float], recipe: Recipe,
                colour: Sequence[int] = NEUTRAL) -> int:
    """Neutral fill lights for the roofed air box ``mins..maxs``: a grid
    ``recipe.fill_spacing`` apart, 48 under the ceiling but at most 224 above
    the floor (tall rooms), dimmed in low rooms (a 160-high corridor gets 70%)
    so corridors do not glare. Returns the number of lights. Use it in every
    roofed room and in narrow sky shafts (the sky dome barely reaches their
    floor), so no corner falls under the light floor."""
    sp = recipe.fill_spacing
    nx = max(1, int(round((maxs[0] - mins[0]) / sp)))
    ny = max(1, int(round((maxs[1] - mins[1]) / sp)))
    height = maxs[2] - mins[2]
    z = min(maxs[2] - 48, mins[2] + 224)
    scale = min(1.0, max(0.7, height / 288.0))
    fixture = Fixture(int(round(recipe.fill.value * scale)), recipe.fill.wait)
    for i in range(nx):
        for j in range(ny):
            x = mins[0] + (i + 0.5) * (maxs[0] - mins[0]) / nx
            y = mins[1] + (j + 0.5) * (maxs[1] - mins[1]) / ny
            light(m, (round(x), round(y), round(z)), fixture, colour)
    return nx * ny


def site_light(m: MapFile, center: Sequence[float], site: str, recipe: Recipe, height: float = 224) -> None:
    """The site's identity light over its plant area: warm A, cool B (§14.3)."""
    x, y, z = center[0], center[1], center[2] if len(center) > 2 else 0
    light(m, (x, y, z + height), recipe.fixture("site"), SITE_COLOURS[site.upper()])
