"""Where to stand and look to see a whole map: a walk through the rooms of a layout, starting at the Covenant's spawn,
with one to four eye-level views in each that together show its floor and walls. Reads the layout and the compiled BSP;
draws nothing."""
from __future__ import annotations

import math
from collections import deque
from dataclasses import dataclass, field
from typing import Any, Sequence

import numpy as np

from map_report import EYE, SKY, SOLID, Bsp, Source

MIN_ROOM = 128          # narrower air boxes are doorways, the recess of a hearth, a window
MIN_HEADROOM = 96
CLEAR = 40              # what the camera keeps from walls and cover
ON_TOP = 72             # what is this much higher than most of the floor is a roof or the top of cover, not a stair
STEP = 64               # distance between the places that have to be seen
FIELD = 52.0            # half the horizontal field of view at 16:9 (90 degrees at 4:3), a little less
MAX_VIEWS = 4
ENOUGH, WORTH = 0.93, 0.08      # stop at this share of the room seen, or when one more view adds less than that
NEAR, FAR = 72.0, 1600.0        # what is nearer lies below the picture, what is farther is small


@dataclass
class Stop:
    room: str
    tags: list[str]
    views: list[tuple[tuple[float, float, float], float]] = field(default_factory=list)     # (eye, yaw)


def blocked(bsp: Bsp, points: Any) -> Any:
    return np.isin(bsp.contents(np.asarray(points, dtype=float).reshape(-1, 3)), (SOLID, SKY)).reshape(
        np.shape(points)[:-1])


def standing_places(bsp: Bsp, box: Any, step: float) -> Any:
    """Eyes of players who stand in the box, on a grid: (N, 3). A place is one with a floor under it, headroom and
    CLEAR units of air round the eyes."""
    axes = [np.arange(box.mins[k] + step / 2, box.maxs[k], step) for k in (0, 1)]
    xy = np.stack(np.meshgrid(*axes), -1).reshape(-1, 2)
    heights = np.arange(box.mins[2] - 6, box.maxs[2] - EYE, 8.0)
    column = np.concatenate([np.repeat(xy[:, None], len(heights), axis=1),
                             np.broadcast_to(heights[None, :, None], (len(xy), len(heights), 1))], -1)
    solid = blocked(bsp, column)
    floor = heights[np.argmin(solid, axis=1)]                       # the lowest free height; 6 + 2 above the floor
    eyes = np.column_stack([xy, floor + EYE - 4])[solid[:, 0]]      # no solid at the bottom: a hole or another room
    if not len(eyes):
        return eyes
    eyes = eyes[eyes[:, 2] <= np.median(eyes[:, 2]) + ON_TOP]
    ring = [(CLEAR * math.cos(a), CLEAR * math.sin(a), 0.0) for a in np.linspace(0, 2 * math.pi, 8, endpoint=False)]
    around = eyes[:, None] + np.array([(0, 0, 0), (0, 0, -40), *ring])
    return eyes[~blocked(bsp, around).any(axis=1)]


def sights(bsp: Bsp, box: Any) -> Any:
    """What there is to see in the box: places on the floor and along the walls, at chest height."""
    level = box.mins[2] + 48
    xs, ys = (np.arange(box.mins[k] + STEP / 2, box.maxs[k], STEP) for k in (0, 1))
    points = [(x, y, level) for x in xs for y in ys]
    points += [(x, y, level + 32) for x in xs for y in (box.mins[1] + 6, box.maxs[1] - 6)]
    points += [(x, y, level + 32) for y in ys for x in (box.mins[0] + 6, box.maxs[0] - 6)]
    return np.array(points)[~blocked(bsp, points)]


def sees(bsp: Bsp, eyes: Any, points: Any) -> tuple[Any, Any]:
    """For every eye and point: the yaw from one to the other, and whether nothing stands between them."""
    way = points[None] - eyes[:, None]
    distance = np.linalg.norm(way, axis=-1)
    share = np.linspace(0.0, 0.97, 28)[:, None, None, None]
    free = np.ones(distance.shape, dtype=bool)
    for s in share:
        free &= ~blocked(bsp, eyes[:, None] + way * s)
    return np.degrees(np.arctan2(way[..., 1], way[..., 0])), free & (distance > NEAR) & (distance < FAR)


def views_of(bsp: Bsp, box: Any) -> list[tuple[tuple[float, float, float], float]]:
    """The fewest views that show the box: each next one adds the most of what the others do not show."""
    eyes = standing_places(bsp, box, max(32.0, min(np.subtract(box.maxs, box.mins)[:2]) / 7))
    points = sights(bsp, box)
    if not len(eyes) or not len(points):
        return []
    yaw_to, free = sees(bsp, eyes, points)
    distance = np.linalg.norm(points[None] - eyes[:, None], axis=-1)
    yaws = np.arange(0.0, 360.0, 15.0)
    turn = np.abs((yaw_to[:, None] - yaws[None, :, None] + 180.0) % 360.0 - 180.0)
    seen = (turn < FIELD) & free[:, None]                           # eye, yaw, point
    left, views = np.ones(len(points), dtype=bool), []
    while len(views) < MAX_VIEWS and left.mean() > 1 - ENOUGH:
        gain = (seen & left).sum(axis=2) / len(points)
        # Of equals, the one that looks far and along the room: nobody judges a wall in front of their nose.
        depth = (seen * np.cos(np.radians(turn)) * distance[:, None]).sum(axis=2)
        eye, yaw = np.unravel_index((gain + 0.2 * depth / max(depth.max(), 1.0)).argmax(), gain.shape)
        if gain[eye, yaw] < WORTH and views:
            break
        views.append((tuple(round(float(v)) for v in eyes[eye]), float(yaws[yaw])))
        left &= ~seen[eye, yaw]
    return views


def is_overhead(box: Any, air: Sequence[Any]) -> bool:
    """True for the open sky above a yard and the shaft above a room: most of its bottom is open."""
    def shared(b: Any) -> float:
        return math.prod(max(0.0, min(box.maxs[k], b.maxs[k]) - max(box.mins[k], b.mins[k])) for k in (0, 1))

    area = math.prod(box.maxs[k] - box.mins[k] for k in (0, 1))
    return sum(shared(b) for b in air if b.maxs[2] == box.mins[2]) > area / 2


def is_room(box: Any, air: Sequence[Any]) -> bool:
    size = np.subtract(box.maxs, box.mins)
    return min(size[:2]) >= MIN_ROOM and size[2] >= MIN_HEADROOM and not (box.sky and is_overhead(box, air))


def neighbours(air: Sequence[Any]) -> dict[str, set[str]]:
    """The boxes that open into each box: they overlap or share a face."""
    near: dict[str, set[str]] = {a.name: set() for a in air}
    for i, a in enumerate(air):
        for b in air[i + 1:]:
            overlap = np.minimum(a.maxs, b.maxs) - np.maximum(a.mins, b.mins)
            if (overlap >= 0).all() and (overlap > 0).sum() >= 2:
                near[a.name].add(b.name)
                near[b.name].add(a.name)
    return near


def walk(air: Sequence[Any], rooms: set[str], start: str) -> list[str]:
    """All of `rooms`, from `start` on: the next is always the nearest one not yet visited, by the way there."""
    near, at = neighbours(air), {a.name: (np.add(a.mins, a.maxs) / 2)[:2] for a in air}
    order, left = [start], rooms - {start}
    while left:
        # Fewest rooms between, then the shortest way.
        depth, queue = {order[-1]: 0}, deque([order[-1]])
        while queue:
            here = queue.popleft()
            for name in sorted(near[here] - depth.keys()):
                depth[name] = depth[here] + 1
                queue.append(name)
        here = at[order[-1]]
        nearest = min(left, key=lambda n: (depth.get(n, 999), float(np.hypot(*(at[n] - here))), n))
        order.append(nearest)
        left.discard(nearest)
    return order


def tags_of(src: Source, box: Any) -> list[str]:
    def inside(p: Sequence[float]) -> bool:
        return all(box.mins[k] <= p[k] <= box.maxs[k] for k in range(3))

    tags = [f"{side} spawn" for side, name in (("Covenant", "info_player_covenant"), ("Wardens", "info_player_warden"))
            if any(inside(e.origin) for e in src.ents[name])]
    for name, (mins, maxs) in sorted(src.sites().items()):
        if inside([(a + b) / 2 for a, b in zip(mins, maxs)]):
            tags.append(f"Nexus {name}")
    return tags


def tour(src: Source, bsp: Bsp) -> list[Stop]:
    """The stops of the walk through a map, in order; the first view of each is the one nearest to where one comes
    from."""
    boxes = {a.name: a for a in src.air}
    stops = {a.name: Stop(a.name, tags_of(src, a), views_of(bsp, a)) for a in src.air if is_room(a, src.air)}
    stops = {name: s for name, s in stops.items() if s.views}       # not a shaft above a room
    start = next((n for n, s in stops.items() if "Covenant spawn" in s.tags), next(iter(stops)))
    out = [stops[name] for name in walk(src.air, set(stops), start)]
    came_from = np.add(boxes[start].mins, boxes[start].maxs) / 2
    for stop in out:
        stop.views.sort(key=lambda v: float(np.hypot(*(np.array(v[0]) - came_from)[:2])))
        came_from = np.array(stop.views[-1][0])
    return out
