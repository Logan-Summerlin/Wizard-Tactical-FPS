"""Quaternion and vector helpers. Quaternions are (x, y, z, w) like glTF; a rotation of v is q * v * q^-1 (active,
right-handed)."""

import math

import numpy as np

IDENTITY = np.array([0.0, 0.0, 0.0, 1.0])


def axis_angle(axis, degrees: float) -> np.ndarray:
    a = np.asarray(axis, np.float64)
    a = a / np.linalg.norm(a)
    h = math.radians(degrees) * 0.5
    s = math.sin(h)
    return np.array([a[0] * s, a[1] * s, a[2] * s, math.cos(h)])


def rx(deg):
    return axis_angle((1, 0, 0), deg)


def ry(deg):
    return axis_angle((0, 1, 0), deg)


def rz(deg):
    return axis_angle((0, 0, 1), deg)


def mul(a, b) -> np.ndarray:
    """Hamilton product a*b (apply b first, then a)."""
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return np.array([
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    ])


def chain(*qs) -> np.ndarray:
    """chain(q1, q2, q3) = q1*q2*q3: q3 is applied first."""
    out = IDENTITY.copy()
    for q in qs:
        out = mul(out, q)
    return normalize(out)


def conj(q) -> np.ndarray:
    return np.array([-q[0], -q[1], -q[2], q[3]])


def normalize(q) -> np.ndarray:
    """A quaternion or a vector at unit length."""
    v = np.asarray(q, np.float64)
    return v / np.linalg.norm(v)


def turn(axis0, side0, axis, side) -> np.ndarray:
    """The rotation that takes direction axis0 to `axis` and turns side0 (across it) toward `side`."""
    axis = normalize(axis)
    first = between(axis0, axis)
    now = rotate(first, side0)
    want = np.asarray(side, np.float64) - axis * float(np.dot(side, axis))
    roll = math.degrees(math.atan2(float(np.dot(np.cross(now, want), axis)), float(np.dot(now, want))))
    return chain(axis_angle(axis, roll), first)


def rotate(q, v) -> np.ndarray:
    qv = np.array([v[0], v[1], v[2], 0.0])
    return mul(mul(q, qv), conj(q))[:3]


def to_matrix(q) -> np.ndarray:
    x, y, z, w = q
    return np.array([
        [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
        [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
        [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
    ])


def slerp(a, b, t: float) -> np.ndarray:
    a = normalize(a)
    b = normalize(b)
    d = float(np.dot(a, b))
    if d < 0:
        b = -b
        d = -d
    if d > 0.9995:
        return normalize(a + (b - a) * t)
    th = math.acos(min(1.0, d))
    s = math.sin(th)
    return (a * math.sin((1 - t) * th) + b * math.sin(t * th)) / s


def angle_deg(a, b) -> float:
    d = abs(float(np.dot(normalize(a), normalize(b))))
    return math.degrees(2 * math.acos(min(1.0, d)))


def between(u, v) -> np.ndarray:
    """Shortest rotation taking direction u to direction v."""
    u = np.asarray(u, np.float64) / np.linalg.norm(u)
    v = np.asarray(v, np.float64) / np.linalg.norm(v)
    c = np.cross(u, v)
    d = float(np.dot(u, v))
    if d < -0.999999:
        ortho = np.cross(u, (1, 0, 0))
        if np.linalg.norm(ortho) < 1e-6:
            ortho = np.cross(u, (0, 1, 0))
        return axis_angle(ortho, 180.0)
    q = np.array([c[0], c[1], c[2], 1.0 + d])
    return normalize(q)


def ease(t: float) -> float:
    t = min(1.0, max(0.0, t))
    return t * t * (3 - 2 * t)


def from_matrix(m) -> np.ndarray:
    """The unit quaternion of a 3x3 rotation matrix (columns = the rotated axes)."""
    m = np.asarray(m, np.float64)
    tr = m[0, 0] + m[1, 1] + m[2, 2]
    if tr > 0.0:
        s = math.sqrt(tr + 1.0) * 2.0
        q = (m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, 0.25 * s
    elif m[0, 0] > m[1, 1] and m[0, 0] > m[2, 2]:
        s = math.sqrt(1.0 + m[0, 0] - m[1, 1] - m[2, 2]) * 2.0
        q = 0.25 * s, (m[0, 1] + m[1, 0]) / s, (m[0, 2] + m[2, 0]) / s, (m[2, 1] - m[1, 2]) / s
    elif m[1, 1] > m[2, 2]:
        s = math.sqrt(1.0 + m[1, 1] - m[0, 0] - m[2, 2]) * 2.0
        q = (m[0, 1] + m[1, 0]) / s, 0.25 * s, (m[1, 2] + m[2, 1]) / s, (m[0, 2] - m[2, 0]) / s
    else:
        s = math.sqrt(1.0 + m[2, 2] - m[0, 0] - m[1, 1]) * 2.0
        q = (m[0, 2] + m[2, 0]) / s, (m[1, 2] + m[2, 1]) / s, 0.25 * s, (m[1, 0] - m[0, 1]) / s
    return normalize(np.array(q))
