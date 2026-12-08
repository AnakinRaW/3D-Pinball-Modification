#!/usr/bin/env python3
"""Writes the separator's servo as a flat drawing into src/ui/machine/station/servo-drawing.ts.

    python tools/arcade/scripts/servo-drawing.py <servo.glb>

The GLB holds the SER0049 and its horn, exported in meters from
hardware/cad/drain/servo-mount-pushrod.step of the branch cad-models. The drawing shows the servo
and its horn. The script looks at them
along the servo's shaft, fills each body's outline on a raster and traces it back into SVG paths,
so the drawing shows what the CAD model shows from the front. The GLB holds every round face as a
ring of flat facets, so wherever a traced outline runs along one of the model's cylinders, the
script draws the cylinder's exact arc instead. The horn lies level, as it stands at the servo's
start.
"""
import datetime
import json
import math
import pathlib
import struct
import sys

import contourpy
import numpy as np
from PIL import Image, ImageDraw

HERE = pathlib.Path(__file__).resolve().parent
TARGET = HERE.parent / "src" / "ui" / "machine" / "station" / "servo-drawing.ts"

# the bodies drawn, back to front, by the node names of the GLB
BODIES = [("servo", "SER0049"), ("horn", "Horn")]
SHAFT_MM = (6.25, 6.0)  # the horn's hub in the view, x to the right and y up
PX_PER_MM = 40  # the raster the outlines are traced on
TOLERANCE_MM = 0.05  # how far a straight stretch of a traced outline may stray from its line
ON_RING_MM = 0.005  # how far a corner of the mesh may lie off a cylinder and still lie on it
JUNCTION_NEAR_MM = 0.8  # how far the corner an arc ends on may lie from the traced junction
SKIP_MM = 0.15  # the part of a line nearest an arc, which the raster rounds
NEAR_CORNER_MM = 0.1  # how far a corner of a traced stretch may lie from the model's corner it moves to
ON_CIRCLE_MM = 0.12  # how far a traced point may lie inside a cylinder and still count as on it
SHORTEST_ARC_MM = 0.4  # a shorter run along a cylinder stays a line
MARGIN_MM = 1.0

# The cylinders whose axes run along the shaft, as center x, center y and radius in millimeters,
# y up. They are the STEP file's cylinders by SolidCraft's body_topology: the STEP's x is the
# view's x and its z the view's y.
CIRCLES = {
    "servo": [(13.9, 6.0, 1.1), (-13.9, 6.0, 1.1), (6.25, 6.0, 5.23), (-0.85, 6.0, 2.875), (6.25, 6.0, 2.35), (6.25, 6.0, 0.95)],
    "horn": [(6.25, 6.0, 3.55), (20.59, 6.0, 1.85), (11.25, 6.0, 0.5), (13.25, 6.0, 0.5), (15.25, 6.0, 0.5), (17.25, 6.0, 0.5), (19.25, 6.0, 0.5), (21.25, 6.0, 0.5)],
}
# the bosses on the servo's face around the shaft, drawn as one outline over the servo's body
TOP = [(6.25, 6.0, 5.23), (-0.85, 6.0, 2.875)]

COMPONENTS = {5126: ("f", 4, np.float32), 5125: ("I", 4, np.uint32), 5123: ("H", 2, np.uint16), 5121: ("B", 1, np.uint8)}
WIDTHS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def read_glb(path):
    data = path.read_bytes()
    chunks, at = [], 12
    while at < len(data):
        size, _ = struct.unpack_from("<II", data, at)
        chunks.append(data[at + 8 : at + 8 + size])
        at += 8 + size
    return json.loads(chunks[0]), chunks[1]


def accessor(gltf, binary, index):
    a = gltf["accessors"][index]
    view = gltf["bufferViews"][a["bufferView"]]
    code, size, dtype = COMPONENTS[a["componentType"]]
    width = WIDTHS[a["type"]]
    start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = view.get("byteStride", size * width)
    return np.array([struct.unpack_from("<" + code * width, binary, start + i * stride) for i in range(a["count"])], dtype=dtype)


def local_matrix(node):
    if "matrix" in node:
        return np.array(node["matrix"], dtype=float).reshape(4, 4).T
    m = np.eye(4)
    if "scale" in node:
        m = np.diag([*node["scale"], 1.0]) @ m
    if "rotation" in node:
        x, y, z, w = node["rotation"]
        r = np.eye(4)
        r[:3, :3] = [
            [1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
            [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
            [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)],
        ]
        m = r @ m
    if "translation" in node:
        t = np.eye(4)
        t[:3, 3] = node["translation"]
        m = t @ m
    return m


def triangles(gltf, binary):
    """Gets every body's triangles in the scene's frame, in millimeters, by the body's node name."""
    found = {}

    def walk(index, parent):
        node = gltf["nodes"][index]
        m = parent @ local_matrix(node)
        for primitive in gltf["meshes"][node["mesh"]]["primitives"] if "mesh" in node else []:
            points = accessor(gltf, binary, primitive["attributes"]["POSITION"]).astype(float)
            corners = accessor(gltf, binary, primitive["indices"]).reshape(-1) if "indices" in primitive else np.arange(len(points))
            world = (m @ np.c_[points, np.ones(len(points))].T).T[:, :3] * 1000
            found.setdefault(node.get("name", ""), []).append(world[corners].reshape(-1, 3, 3))
        for child in node.get("children", []):
            walk(child, m)

    for root in gltf["scenes"][gltf.get("scene", 0)]["nodes"]:
        walk(root, np.eye(4))
    return {name: np.concatenate(parts) for name, parts in found.items()}


def thin(points, tolerance):
    """Drops the points of a traced line that stay within the tolerance of the line between their neighbors."""
    if len(points) < 3:
        return points
    first, last = points[0], points[-1]
    span = last - first
    length = np.hypot(*span)
    offsets = points - first
    distances = np.abs(span[0] * offsets[:, 1] - span[1] * offsets[:, 0]) / length if length else np.hypot(offsets[:, 0], offsets[:, 1])
    worst = int(np.argmax(distances))
    if distances[worst] <= tolerance:
        return np.array([first, last])
    return np.concatenate([thin(points[: worst + 1], tolerance)[:-1], thin(points[worst:], tolerance)])


def to_corners(points, corners):
    """Moves each traced corner onto the nearest corner of the model's mesh, which lies where the
    model puts it, off the raster's half pixel. A corner with none near stays."""
    out = points.copy()
    for i, p in enumerate(points):
        d = np.hypot(corners[:, 0] - p[0], corners[:, 1] - p[1])
        j = int(np.argmin(d))
        if d[j] <= NEAR_CORNER_MM:
            out[i] = corners[j]
    return out


def num(v):
    return f"{v:.3f}".rstrip("0").rstrip(".") if abs(v) >= 0.0005 else "0"


def svg_circles(circles):
    """Turns circles in the view's frame with y up into the drawing's frame with y down."""
    return [(x, -y, r) for x, y, r in circles]


def full_circle(c):
    x, y, r = c
    return f"M{num(x + r)} {num(y)}A{num(r)} {num(r)} 0 1 0 {num(x - r)} {num(y)}A{num(r)} {num(r)} 0 1 0 {num(x + r)} {num(y)}Z"


def on_circle(points, circles):
    """Gets for each point the circle it lies on, or -1: on or just inside it, as a ring of facets lies."""
    best = np.full(len(points), -1)
    gap = np.full(len(points), np.inf)
    for i, (x, y, r) in enumerate(circles):
        d = np.abs(np.hypot(points[:, 0] - x, points[:, 1] - y) - r)
        hit = (d <= ON_CIRCLE_MM) & (d < gap)
        best[hit] = i
        gap[hit] = d[hit]
    return best


def key(p):
    return (round(float(p[0]), 3), round(float(p[1]), 3))


def loop_path(points, circles, corners, edges):
    """Draws a closed traced loop as lines and the exact arcs of the cylinders it runs along."""
    labels = on_circle(points, circles)
    for i in range(len(circles)):
        if np.mean(labels == i) > 0.9:
            return full_circle(circles[i])
    # runs of points on one circle, long enough to be an arc; the rest are lines
    n = len(points)
    runs = []
    start = 0
    while start < n:
        end = start
        while end + 1 < n and labels[end + 1] == labels[start]:
            end += 1
        runs.append([labels[start], start, end])
        start = end + 1
    if len(runs) > 1 and runs[0][0] == runs[-1][0]:
        runs[0][1] = runs[-1][1] - n
        runs.pop()
    for run in runs:
        c, a, b = run
        if c >= 0:
            idx = np.arange(a, b + 1) % n
            if np.hypot(*np.diff(points[idx], axis=0).T).sum() < SHORTEST_ARC_MM:
                run[0] = -1
    # join neighbouring line runs
    merged = []
    for run in runs:
        if merged and merged[-1][0] == -1 and run[0] == -1:
            merged[-1][2] = run[2]
        else:
            merged.append(run)
    if len(merged) > 1 and merged[0][0] == -1 and merged[-1][0] == -1:
        merged[0][1] = merged[-1][1] - (n if merged[-1][1] >= 0 else 0)
        merged.pop()
    if all(r[0] == -1 for r in merged):
        closed = to_corners(thin(np.vstack([points, points[:1]]), TOLERANCE_MM), corners)
        return "M" + "L".join(f"{num(x)} {num(y)}" for x, y in closed[:-1]) + "Z"

    def on_ring(p, c):
        x, y, r = circles[c]
        a = math.atan2(p[1] - y, p[0] - x)
        return np.array([x + r * math.cos(a), y + r * math.sin(a)])

    def ring_near(c, near):
        # the corners of the model's mesh on a circle near a traced junction
        x, y, r = circles[c]
        ring = corners[np.abs(np.hypot(corners[:, 0] - x, corners[:, 1] - y) - r) <= ON_RING_MM]
        return ring[np.hypot(ring[:, 0] - near[0], ring[:, 1] - near[1]) <= JUNCTION_NEAR_MM]

    def joined(a, b):
        return (key(a), key(b)) in edges

    def misfit(a, b, pts):
        # how far traced points stray from the segment between two corners, squared on average
        if not len(pts):
            return 0.0
        span = b - a
        length = np.hypot(*span)
        if length == 0:
            return np.inf
        off = pts - a
        return float(np.mean(((span[0] * off[:, 1] - span[1] * off[:, 0]) / length) ** 2))

    def line_ends(k):
        # A line run between two arcs runs from a corner of the mesh on the circle before it to one
        # on the circle after it, through the corners of the mesh between them. The corners on the
        # circles are those its traced points fit best; a circle without corners near ends the line
        # beside the traced junction.
        c_before, _, a_before = merged[k - 1]
        c_after, b_after, _ = merged[(k + 1) % count]
        _, a, b = merged[k]
        idx = np.arange(a, b + 1) % n
        pts = points[idx]
        along = np.concatenate([[0], np.cumsum(np.hypot(*np.diff(pts, axis=0).T))])
        inner = pts[(along >= SKIP_MM) & (along <= along[-1] - SKIP_MM)]
        middle = to_corners(thin(pts, TOLERANCE_MM), corners)[1:-1]
        starts = ring_near(c_before, points[a_before % n]) if c_before >= 0 else np.empty((0, 2))
        ends = ring_near(c_after, points[b_after % n]) if c_after >= 0 else np.empty((0, 2))
        if not len(starts):
            starts = np.array([on_ring(points[a_before % n], c_before)])
        if not len(ends):
            ends = np.array([on_ring(points[b_after % n], c_after)])
        # a pair of corners the mesh joins with an edge beats any other, whatever the raster says
        def rank(s, e, stretch):
            return (not joined(s, e), misfit(s, e, stretch))

        keep = (along >= SKIP_MM) & (along <= along[-1] - SKIP_MM)
        if len(middle):
            first, last = middle[0], middle[-1]
            to_first = int(np.argmin(np.hypot(*(pts - first).T)))
            to_last = int(np.argmin(np.hypot(*(pts - last).T)))
            head = pts[: to_first + 1][keep[: to_first + 1]]
            tail = pts[to_last:][keep[to_last:]]
            start = min(starts, key=lambda s: rank(s, first, head))
            end = min(ends, key=lambda e: rank(last, e, tail))
        else:
            start, end = min(((s, e) for s in starts for e in ends), key=lambda se: rank(se[0], se[1], inner))
        return start, middle, end

    # start the path at the first arc
    first = next(i for i, r in enumerate(merged) if r[0] >= 0)
    merged = merged[first:] + merged[:first]
    count = len(merged)
    lines = {k: line_ends(k) for k, run in enumerate(merged) if run[0] < 0}
    d = ""
    for k, (c, a, b) in enumerate(merged):
        if c >= 0:
            idx = np.arange(a, b + 1) % n
            before, after = (k - 1) % count, (k + 1) % count
            p0 = lines[before][2] if before in lines else on_ring(points[a % n], c)
            p1 = lines[after][0] if after in lines else on_ring(points[b % n], c)
            x, y, r = circles[c]
            angles = np.unwrap(np.arctan2(points[idx, 1] - y, points[idx, 0] - x))
            swept = angles[-1] - angles[0]
            d += f"M{num(p0[0])} {num(p0[1])}" if k == 0 else f"L{num(p0[0])} {num(p0[1])}"
            d += f"A{num(r)} {num(r)} 0 {1 if abs(swept) > math.pi else 0} {1 if swept > 0 else 0} {num(p1[0])} {num(p1[1])}"
        else:
            for x, y in lines[k][1]:
                d += f"L{num(x)} {num(y)}"
    return d + "Z"


def outline(faces, box, circles):
    """Traces the outline of the triangles seen along the shaft, as SVG path data with y pointing down."""
    corners = np.unique(np.round(np.c_[faces[:, :, 0].reshape(-1), -faces[:, :, 1].reshape(-1)], 4), axis=0)
    # every edge of the mesh seen along the shaft, both ways round, by its corners
    edges = set()
    for triangle in faces:
        ends = [key((x, -y)) for x, y, _ in triangle]
        for i in range(3):
            edges.add((ends[i], ends[i - 1]))
            edges.add((ends[i - 1], ends[i]))
    x0, y0, x1, y1 = box
    width, height = int((x1 - x0) * PX_PER_MM) + 1, int((y1 - y0) * PX_PER_MM) + 1
    image = Image.new("L", (width, height), 0)
    pen = ImageDraw.Draw(image)
    for triangle in faces:
        pen.polygon([((x - x0) * PX_PER_MM, (y1 - y) * PX_PER_MM) for x, y, _ in triangle], fill=255)
    mask = np.pad(np.asarray(image, dtype=float) / 255, 1)
    paths = []
    for line in contourpy.contour_generator(z=mask).lines(0.5):
        if len(line) < 4:
            continue
        mm = np.c_[(line[:, 0] - 1) / PX_PER_MM + x0, (line[:, 1] - 1) / PX_PER_MM - y1]
        paths.append(loop_path(mm[:-1], circles, corners, edges))
    return "".join(paths)


def union_outline(big, small):
    """Draws the outline of two overlapping circles as one shape: each circle's arc outside the other."""
    (x1, y1, r1), (x2, y2, r2) = big, small
    dx, dy = x2 - x1, y2 - y1
    dist = math.hypot(dx, dy)
    along = (r1 * r1 - r2 * r2 + dist * dist) / (2 * dist)
    half = math.sqrt(r1 * r1 - along * along)
    mx, my = x1 + along * dx / dist, y1 + along * dy / dist
    p = (mx + half * dy / dist, my - half * dx / dist)
    q = (mx - half * dy / dist, my + half * dx / dist)
    return (
        f"M{num(p[0])} {num(p[1])}A{num(r1)} {num(r1)} 0 1 0 {num(q[0])} {num(q[1])}"
        f"A{num(r2)} {num(r2)} 0 1 0 {num(p[0])} {num(p[1])}Z"
    )


def main():
    if len(sys.argv) != 2:
        sys.exit("usage: servo-drawing.py <servo.glb>")
    gltf, binary = read_glb(pathlib.Path(sys.argv[1]))
    faces = triangles(gltf, binary)
    drawn = {key: faces[name] for key, name in BODIES}
    every = np.concatenate([f.reshape(-1, 3) for f in drawn.values()])
    box = (every[:, 0].min() - MARGIN_MM, every[:, 1].min() - MARGIN_MM, every[:, 0].max() + MARGIN_MM, every[:, 1].max() + MARGIN_MM)
    horn = drawn["horn"].reshape(-1, 3)
    reach = float(np.hypot(horn[:, 0] - SHAFT_MM[0], horn[:, 1] - SHAFT_MM[1]).max())
    paths = {key: outline(f, box, svg_circles(CIRCLES[key])) for key, f in drawn.items()}
    paths["top"] = union_outline(*svg_circles(TOP))
    stamp = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    lines = [
        f"// Written by tools/arcade/scripts/servo-drawing.py from the servo's CAD model on {stamp}.",
        "// Edits are lost at the next run.",
        "",
        "// the box the bodies take in millimeters, y pointing down: left, top, right, bottom",
        f"export const BOX: [number, number, number, number] = [{box[0]:.2f}, {-box[3]:.2f}, {box[2]:.2f}, {-box[1]:.2f}];",
        "// the shaft the horn turns about, and how far the horn reaches from it",
        f"export const SHAFT = {{ x: {SHAFT_MM[0]:.2f}, y: {-SHAFT_MM[1]:.2f} }};",
        f"export const HORN_REACH = {reach:.2f};",
    ]
    for key, d in paths.items():
        lines.append(f'export const {key.upper()} = "{d}";')
    content = "\n".join(lines) + "\n"
    old = TARGET.read_text(encoding="utf-8") if TARGET.exists() else ""
    if old.split("\n", 2)[2:] != content.split("\n", 2)[2:]:
        TARGET.write_text(content, encoding="utf-8", newline="\n")
        print(f"wrote {TARGET.name}")
    else:
        print(f"{TARGET.name} is current")


if __name__ == "__main__":
    main()
