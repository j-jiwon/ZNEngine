"""Makes Resources/Worlds/street_corner.json and .meshes: a street corner as a model on a wooden base, for SnowScene.

    python Tools/make_street_corner.py

Metres, y up, x to the right and z away from who looks. The road is at y = 0, the corner of the pavement at (2, -2).
"""
import json, math, os, random, struct, zlib

HALF = 8.0        # of the base
PAVEMENT = 0.15   # its height
FRONT, SIDE = 1.8, -2.6   # the walls of the house towards the two roads
ROOF = 4.6
random.seed(7)

objects, meshes = [], []


# --- vectors -------------------------------------------------------------------------------------------------------

def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def times(a, s): return (a[0] * s, a[1] * s, a[2] * s)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def unit(a): return times(a, 1 / math.sqrt(dot(a, a)))


def turned(corners, degrees, at):
    """Around the vertical, then moved. Something that faces -z faces +x more and more."""
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    return [(at[0] + c * x - s * z, at[1] + y, at[2] + s * x + c * z) for x, y, z in corners]


# --- shapes: (corners, triangles), every triangle with its front outside --------------------------------------------

def joined(*parts):
    corners, triangles = [], []
    for own, faces in parts:
        first = len(corners)
        corners += own
        triangles += [tuple(first + i for i in face) for face in faces]
    return corners, triangles


def tube(path, radii, sides=10):
    """Round, along a line of points, closed at both ends."""
    if not isinstance(radii, (list, tuple)):
        radii = [radii] * len(path)
    corners, triangles = [], []
    side = None
    for i, at in enumerate(path):
        along = unit(sub(path[min(i + 1, len(path) - 1)], path[max(i - 1, 0)]))
        if side is None:
            side = unit(cross(along, (0, 0, 1) if abs(along[2]) < 0.9 else (1, 0, 0)))
        side = unit(sub(side, times(along, dot(side, along))))
        other = cross(along, side)
        for k in range(sides):
            angle = 2 * math.pi * k / sides
            corners.append(add(at, add(times(side, radii[i] * math.cos(angle)), times(other, radii[i] * math.sin(angle)))))
    for i in range(len(path) - 1):
        for k in range(sides):
            a, b = i * sides + k, i * sides + (k + 1) % sides
            triangles += [(a, b, b + sides), (a, b + sides, a + sides)]
    last = (len(path) - 1) * sides
    for k in range(1, sides - 1):
        triangles += [(0, k + 1, k), (last, last + k, last + k + 1)]
    return corners, triangles


def lathe(at, profile, sides=16):
    """Round around the vertical: (radius, height) from the bottom to the top."""
    return tube([add(at, (0, y, 0)) for _, y in profile], [max(r, 1e-3) for r, _ in profile], sides)


def slab(outline, bottom, top):
    """Upright, on a convex outline of (x, z)."""
    n = len(outline)
    if sum(outline[i][0] * outline[(i + 1) % n][1] - outline[(i + 1) % n][0] * outline[i][1] for i in range(n)) < 0:
        outline = outline[::-1]
    corners = [(x, bottom, z) for x, z in outline] + [(x, top, z) for x, z in outline]
    triangles = []
    for i in range(n):
        k = (i + 1) % n
        triangles += [(i, n + k, k), (i, n + i, n + k)]
    for i in range(1, n - 1):
        triangles += [(0, i, i + 1), (n, n + i + 1, n + i)]
    return corners, triangles


def block(low, high):
    return slab([(low[0], low[2]), (high[0], low[2]), (high[0], high[2]), (low[0], high[2])], low[1], high[1])


def ring(middle, radius, thick, axis, sides=8, around=28):
    a = unit(cross(axis, (0, 1, 0) if abs(axis[1]) < 0.9 else (1, 0, 0)))
    b = cross(axis, a)
    corners, triangles = [], []
    for i in range(around):
        t = 2 * math.pi * i / around
        out = add(times(a, math.cos(t)), times(b, math.sin(t)))
        for k in range(sides):
            u = 2 * math.pi * k / sides
            corners.append(add(middle, add(times(out, radius + thick * math.cos(u)), times(axis, thick * math.sin(u)))))
    for i in range(around):
        for k in range(sides):
            p, q = i * sides + k, i * sides + (k + 1) % sides
            r, s = (p + sides) % (around * sides), (q + sides) % (around * sides)
            triangles += [(p, r, s), (p, s, q)]
    return corners, triangles


# Letters of straight strokes, 0.6 wide and 1 high.
LETTERS = {
    "A": [[(0, 0), (.3, 1), (.6, 0)], [(.12, .38), (.48, .38)]],
    "C": [[(.6, .85), (.45, 1), (.15, 1), (0, .85), (0, .15), (.15, 0), (.45, 0), (.6, .15)]],
    "D": [[(0, 0), (0, 1), (.38, 1), (.6, .8), (.6, .2), (.38, 0), (0, 0)]],
    "E": [[(.6, 1), (0, 1), (0, 0), (.6, 0)], [(0, .52), (.48, .52)]],
    "F": [[(.6, 1), (0, 1), (0, 0)], [(0, .52), (.48, .52)]],
    "G": [[(.6, .85), (.45, 1), (.15, 1), (0, .85), (0, .15), (.15, 0), (.45, 0), (.6, .15), (.6, .45), (.35, .45)]],
    "I": [[(.3, 0), (.3, 1)]],
    "K": [[(0, 0), (0, 1)], [(.58, 1), (0, .42)], [(.2, .6), (.6, 0)]],
    "N": [[(0, 0), (0, 1), (.6, 0), (.6, 1)]],
    "O": [[(.15, 0), (0, .15), (0, .85), (.15, 1), (.45, 1), (.6, .85), (.6, .15), (.45, 0), (.15, 0)]],
    "P": [[(0, 0), (0, 1), (.45, 1), (.6, .87), (.6, .6), (.45, .47), (0, .47)]],
    "R": [[(0, 0), (0, 1), (.45, 1), (.6, .87), (.6, .6), (.45, .47), (0, .47)], [(.3, .47), (.6, 0)]],
    "S": [[(.6, .87), (.45, 1), (.15, 1), (0, .87), (0, .62), (.15, .5), (.45, .5), (.6, .38), (.6, .13), (.45, 0), (.15, 0), (0, .13)]],
    "T": [[(0, 1), (.6, 1)], [(.3, 1), (.3, 0)]],
    "W": [[(0, 1), (.15, 0), (.3, .7), (.45, 0), (.6, 1)]],
}


def words(text, middle, height, front, bold=0.15, raised=0.012):
    """Raised letters that face -z, on a surface at z = front."""
    pitch = 0.82 * height
    left = middle[0] - 0.5 * (len(text) * pitch - 0.22 * height)
    parts = []
    for i, letter in enumerate(text):
        for line in LETTERS.get(letter, []):
            for (x0, y0), (x1, y1) in zip(line, line[1:]):
                p = (left + i * pitch + x0 * height, middle[1] + (y0 - 0.5) * height)
                q = (left + i * pitch + x1 * height, middle[1] + (y1 - 0.5) * height)
                length = math.hypot(q[0] - p[0], q[1] - p[1])
                ux, uy = (q[0] - p[0]) / length, (q[1] - p[1]) / length
                w = 0.5 * bold * height
                p, q = (p[0] - ux * w, p[1] - uy * w), (q[0] + ux * w, q[1] + uy * w)
                parts.append(plate([(p[0] + uy * w, p[1] - ux * w), (q[0] + uy * w, q[1] - ux * w),
                                    (q[0] - uy * w, q[1] + ux * w), (p[0] - uy * w, p[1] + ux * w)], front - raised, front))
    return joined(*parts)


def plate(outline, near, far):
    """A convex outline of (x, y), standing, from z = near to far."""
    corners, triangles = slab(outline, near, far)
    return [(x, y, z) for x, z, y in corners], [(a, c, b) for a, b, c in triangles]   # y and z changed places


# --- the world -----------------------------------------------------------------------------------------------------

def put(name, look, shape, **more):
    meshes.append((name, shape[0], shape[1]))
    objects.append(dict({"name": name, "shape": {"mesh": name}, "look": look}, **more))


def box(name, look, low, high, **more):
    entry = {"name": name, "shape": {"box": [round(b - a, 4) for a, b in zip(low, high)]},
             "position": [round(0.5 * (a + b), 4) for a, b in zip(low, high)], **more}
    if look:
        entry["look"] = look
    objects.append(entry)


def post(name, look, x, z, bottom, top, radius, **more):
    objects.append({"name": name, "shape": {"cylinder": {"radius": radius, "height": round(top - bottom, 4)}},
                    "position": [x, round(0.5 * (bottom + top), 4), z], "look": look, **more})


def base():
    box("table", "table", (-40, -1.5, -40), (40, -1.1, 40))
    for edge in (1, 2):   # to step up from the table, in front and on the right
        out = HALF + 0.35 + 0.35 * edge
        box(f"step_front_{edge}", "base", (-1.6, -1.1, -out), (1.6, -0.22 - 0.29 * edge, -out + 0.35))
        box(f"step_right_{edge}", "base", (out - 0.35, -1.1, -1.6), (out, -0.22 - 0.29 * edge, 1.6))
    box("base", "base", (-HALF - 0.35, -1.1, -HALF - 0.35), (HALF + 0.35, -0.22, HALF + 0.35))
    box("road", "asphalt", (-HALF, -0.22, -HALF), (HALF, 0, HALF))

    def corner(inset):
        r = 2.2 - inset
        x, z = 2 - inset, -2 + inset
        return [(x - r + r * math.sin(a), z + r - r * math.cos(a)) for a in (math.radians(7.5 * i) for i in range(13))]
    put("pavement", "pavement", slab([(-HALF, -1.8)] + corner(0.2) + [(1.8, HALF), (-HALF, HALF)], 0, PAVEMENT))
    outer, inner = [(-HALF, -2)] + corner(0) + [(2, HALF)], [(-HALF, -1.8)] + corner(0.2) + [(1.8, HALF)]
    stones = []
    for i in range(len(outer) - 1):
        steps = max(1, round(math.dist(outer[i], outer[i + 1]) / 1.2))
        for k in range(steps):
            at = lambda line, t: tuple(a + (b - a) * t for a, b in zip(line[i], line[i + 1]))
            t0, t1 = k / steps, (k + 1) / steps
            gap = 0.006 / (math.dist(outer[i], outer[i + 1]) / steps) / steps if steps > 1 else 0
            stones.append(slab([at(outer, t0 + gap), at(outer, t1 - gap), at(inner, t1 - gap), at(inner, t0 + gap)], 0, PAVEMENT + 0.012))
    put("curb", "curb", joined(*stones))

    def paint(name, look, x0, x1, z0, z1):
        box(name, look, (x0, -0.02, z0), (x1, 0.006, z1))
    for i, off in enumerate((-0.14, 0.06)):
        paint("yellow_%d" % i, "yellow_paint", 5 + off, 5.08 + off, 1.4, HALF)
        paint("yellow_%d" % (i + 2), "yellow_paint", -HALF, -1.4, -5.04 + off, -4.96 + off)
    paint("stop_line", "white_paint", 2.25, 4.75, 1.1, 1.45)
    paint("stop_line_front", "white_paint", -1.45, -1.1, -7.75, -5.25)
    for i in range(7):
        paint("crossing_side_%d" % i, "white_paint", 2.35 + 0.8 * i, 2.8 + 0.8 * i, -1.5, 0.6)
        paint("crossing_front_%d" % i, "white_paint", -0.6, 1.4, -7.75 + 0.8 * i, -7.3 + 0.8 * i)
    post("manhole", "iron", 4.1, -4.3, -0.05, 0.008, 0.36)
    put("manhole_rings", "iron", joined(ring((4.1, 0.008, -4.3), 0.33, 0.012, (0, 1, 0)), ring((4.1, 0.008, -4.3), 0.2, 0.012, (0, 1, 0)),
                                        *[block((4.1 - 0.17, 0.0, -4.3 + d - 0.012), (4.1 + 0.17, 0.018, -4.3 + d + 0.012)) for d in (-0.08, 0, 0.08)]))
    box("drain_hole", "black", (-3.4, -0.05, -2.42), (-2.5, 0.004, -2.04))
    put("drain", "iron", joined(block((-3.42, 0, -2.44), (-2.48, 0.012, -2.40)), block((-3.42, 0, -2.06), (-2.48, 0.012, -2.02)),
                                *[block((-3.42 + 0.09 * i, 0, -2.42), (-3.38 + 0.09 * i, 0.012, -2.04)) for i in range(11)]))


def window(name, wall, middle, wide, low, high):
    """In the front wall (it faces -z) or the side wall (it faces +x)."""
    def part(what, look, a0, a1, y0, y1, out0, out1, **more):
        if wall == "front":
            box(name + what, look, (middle + a0, y0, FRONT - out1), (middle + a1, y1, FRONT - out0), **more)
        else:
            box(name + what, look, (SIDE + out0, y0, middle + a0), (SIDE + out1, y1, middle + a1), **more)
    h = 0.5 * wide
    part("_glass", "window_light", -h, h, low, high, 0, 0.012)
    part("_left", "frame", -h - 0.07, -h, low - 0.02, high + 0.05, 0, 0.07)
    part("_right", "frame", h, h + 0.07, low - 0.02, high + 0.05, 0, 0.07)
    part("_top", "frame", -h, h, high, high + 0.05, 0, 0.07)
    part("_middle", "frame", -h, h, 0.5 * (low + high) - 0.025, 0.5 * (low + high) + 0.025, 0, 0.05)
    part("_bar", "frame", -0.018, 0.018, low, high, 0, 0.035)
    part("_sill", "stone", -h - 0.17, h + 0.17, low - 0.14, low - 0.02, 0, 0.2)
    part("_lintel", "stone", -h - 0.17, h + 0.17, high + 0.05, high + 0.28, 0, 0.09)


def house():
    box("house", "brick", (-HALF, PAVEMENT, FRONT), (SIDE, ROOF, HALF))
    box("house_foot_front", "stone", (-HALF, PAVEMENT, FRONT - 0.06), (SIDE + 0.06, 0.75, FRONT + 0.1))
    box("house_foot_side", "stone", (SIDE - 0.1, PAVEMENT, FRONT - 0.06), (SIDE + 0.06, 0.75, HALF))
    # The edge of the roof is higher than the roof.
    box("edge_front", "stone", (-HALF, ROOF - 0.12, FRONT - 0.12), (SIDE + 0.12, ROOF + 0.42, FRONT + 0.28))
    box("edge_side", "stone", (SIDE - 0.28, ROOF - 0.12, FRONT + 0.28), (SIDE + 0.12, ROOF + 0.42, HALF))
    box("edge_back", "stone", (-HALF, ROOF, HALF - 0.28), (SIDE - 0.28, ROOF + 0.42, HALF))
    box("edge_left", "stone", (-HALF, ROOF, FRONT + 0.28), (-HALF + 0.28, ROOF + 0.42, HALF - 0.28))
    box("roof", "tar", (-HALF + 0.28, ROOF, FRONT + 0.28), (SIDE - 0.28, ROOF + 0.02, HALF - 0.28))
    box("vent", "steel", (-5.4, ROOF, 5.2), (-4.6, ROOF + 0.7, 6.0))
    post("chimney_pipe", "steel", -6.6, 4.2, ROOF, ROOF + 0.95, 0.09)

    window("window_front", "front", -6.3, 1.5, 1.35, 3.05)
    window("window_side", "side", 3.7, 1.3, 1.35, 3.05)
    window("window_back", "side", 6.4, 1.3, 1.35, 3.05)

    # The door, under a roof of its own.
    box("door", "door", (-4.45, PAVEMENT, FRONT - 0.03), (-3.45, 2.35, FRONT + 0.02))
    box("door_glass", "window_light", (-4.25, 1.45, FRONT - 0.045), (-3.65, 2.1, FRONT - 0.01))
    for side, x in (("left", -4.55), ("right", -3.45)):
        box("door_frame_" + side, "stone", (x, PAVEMENT, FRONT - 0.08), (x + 0.1, 2.45, FRONT + 0.02))
    box("door_frame_top", "stone", (-4.55, 2.35, FRONT - 0.08), (-3.35, 2.5, FRONT + 0.02))
    box("door_step", "stone", (-4.6, PAVEMENT, FRONT - 0.55), (-3.3, 0.28, FRONT))
    post("door_handle", "steel", -3.58, FRONT - 0.06, 1.1, 1.3, 0.018)
    stripes = {"awning_red": [], "awning_white": []}
    for i in range(8):
        x0, x1 = -4.95 + 0.25 * i, -4.70 + 0.25 * i
        near, far = FRONT - 1.15, FRONT
        side = [(near, 2.62), (far, 3.1), (far, 3.13), (near, 2.65)]
        n = [(x0, y, z) for z, y in side] + [(x1, y, z) for z, y in side]
        faces = [(0, 1, 2), (0, 2, 3), (4, 6, 5), (4, 7, 6)] + [t for k in range(4) for t in ((k, 4 + k, 4 + (k + 1) % 4), (k, 4 + (k + 1) % 4, (k + 1) % 4))]
        stripes["awning_red" if i % 2 else "awning_white"] += [outward((n, faces)), block((x0, 2.42, near - 0.02), (x1, 2.65, near))]
    for look, parts in stripes.items():
        put(look, look, joined(*parts))
    put("flower_pot", "clay", lathe((-6.75, 1.33, FRONT - 0.1), [(0.05, 0), (0.075, 0.13), (0.085, 0.13), (0.085, 0.16)], 14), solid=False)
    leaves = []
    for i in range(9):
        a = 2.4 * i
        tip = (-6.75 + 0.13 * math.cos(a), 1.62 + 0.05 * (i % 3), FRONT - 0.1 + 0.08 * math.sin(a))
        leaves.append(tube([(-6.75, 1.47, FRONT - 0.1), tuple(0.5 * (p + q) + d for p, q, d in zip(tip, (-6.75, 1.47, FRONT - 0.1), (0, 0.05, 0))), tip], [0.012, 0.016, 0.002], 4))
    put("flowers", "plant", joined(*leaves), solid=False)


def outward(shape):
    """For a convex shape: every triangle turned so that its front is outside."""
    corners, triangles = shape
    middle = times(tuple(sum(c[i] for c in corners) for i in range(3)), 1 / len(corners))
    right = []
    for a, b, c in triangles:
        normal = cross(sub(corners[b], corners[a]), sub(corners[c], corners[a]))
        right.append((a, b, c) if dot(normal, sub(corners[a], middle)) > 0 else (a, c, b))
    return corners, right


def pole():
    x, z = -1.0, -0.9
    foot = [(x + 0.62 * math.cos(math.radians(a)), z + 0.62 * math.sin(math.radians(a))) for a in (25, 65, 115, 155, 205, 245, 295, 335)]
    corners, triangles = slab(foot, PAVEMENT, 0.75)
    n = len(foot)
    corners = [(x + (c[0] - x) * (0.88 if i >= n else 1), c[1], z + (c[2] - z) * (0.88 if i >= n else 1)) for i, c in enumerate(corners)]
    put("pole_foot", "stone", (corners, triangles))
    put("pole", "pole_wood", tube([(x, 0.7, z), (x + 0.02, 4.5, z), (x, 8.7, z)], [0.17, 0.15, 0.12], 14))
    arms, insulators, braces = [], [], []
    for y, half in ((8.15, 1.25), (7.25, 1.25)):
        arms.append(block((x - half, y - 0.07, z - 0.24), (x + half, y + 0.07, z - 0.12)))
        for d in (-1.1, -0.65, 0.65, 1.1):
            insulators.append(lathe((x + d, y + 0.07, z - 0.18), [(0.018, 0), (0.018, 0.08), (0.055, 0.09), (0.055, 0.13), (0.03, 0.15), (0.05, 0.17), (0.05, 0.2), (0.02, 0.23)], 10))
        for s in (-1, 1):
            braces.append(tube([(x + s * 0.75, y - 0.06, z - 0.22), (x + s * 0.1, y - 0.62, z - 0.14)], 0.018, 6))
    put("pole_arms", "pole_wood", joined(*arms))
    put("insulators", "porcelain", joined(*insulators), solid=False)
    for i, side in enumerate((-1, 1)):
        at = (x + side * 0.46, 5.75, z)
        post("transformer_%d" % i, "steel", at[0], at[2], 5.75, 6.5, 0.25)
        braces += [block((min(x, at[0]), y, z - 0.04), (max(x, at[0]), y + 0.05, z + 0.04)) for y in (5.9, 6.3)]
        braces += [lathe(at, [(0.262, h), (0.262, h + 0.04)], 20) for h in (0.08, 0.66)]
        put("transformer_lid_%d" % i, "steel", lathe(at, [(0.265, 0.75), (0.265, 0.79), (0.12, 0.86)], 20))
        put("transformer_tops_%d" % i, "porcelain", joined(*[lathe(add(at, (dx, 0.82, 0)), [(0.03, 0), (0.045, 0.04), (0.03, 0.08), (0.045, 0.12), (0.015, 0.2)], 8) for dx in (-0.11, 0.11)]), solid=False)
    braces.append(tube([(x + 0.13, 0.75, z - 0.16), (x + 0.13, 4.6, z - 0.14), (x + 0.08, 4.8, z - 0.1)], 0.03, 8))
    put("pole_iron", "steel", joined(*braces), solid=False)
    box("box_large", "steel", (x - 0.42, 1.35, z - 0.42), (x - 0.02, 2.0, z - 0.17))
    box("box_small", "steel", (x + 0.0, 1.5, z - 0.40), (x + 0.3, 1.95, z - 0.17))
    put("box_label", "sign_red", joined(block((x - 0.34, 1.72, z - 0.426), (x - 0.1, 1.86, z - 0.42)), block((x + 0.07, 1.74, z - 0.406), (x + 0.23, 1.84, z - 0.40))), solid=False)


def street_lamp():
    # Its light is at LAMP in SnowScene.cpp.
    foot, head = (1.35, 1.5), (2.75, 6.75, 0.1)
    post("lamp_foot", "steel", foot[0], foot[1], PAVEMENT, 0.75, 0.12)
    curve = [(foot[0], 0.7, foot[1]), (foot[0], 5.2, foot[1])]
    for i in range(1, 9):
        a = math.radians(90 * i / 8)
        t = 1 - math.cos(a)
        curve.append((foot[0] + (head[0] - foot[0]) * 0.86 * t, 5.2 + 1.55 * math.sin(a), foot[1] + (head[2] - foot[1]) * 0.86 * t))
    put("lamp_pole", "steel", tube(curve, [0.075, 0.06] + [0.05 - 0.002 * i for i in range(8)], 12))
    ahead = unit((head[0] - foot[0], 0, head[2] - foot[1]))
    along = [add(head, times(ahead, d)) for d in (-0.42, -0.25, 0.0, 0.25, 0.42)]
    corners, triangles = tube(along, [0.05, 0.13, 0.18, 0.16, 0.05], 14)
    corners = [(x, head[1] + max(y - head[1], -0.03) * 0.75, z) for x, y, z in corners]
    put("lamp_head", "steel", (corners, triangles))
    corners, triangles = tube([add(head, times(ahead, d)) for d in (-0.24, -0.12, 0.1, 0.26)], [0.05, 0.12, 0.13, 0.05], 14)
    put("lamp_glass", "lamp_light", ([(x, head[1] - 0.022 + min(y - head[1], 0.0) * 0.35, z) for x, y, z in corners], triangles), solid=False)


def signs():
    x, z, turn = 1.35, -1.1, 32
    post("sign_post", "steel", x, z, PAVEMENT, 3.35, 0.03)

    def sign(name, look, shape, degrees=turn):
        put(name, look, (turned(shape[0], degrees, (x, 0, z)), shape[1]), solid=False)
    def octagon(radius): return [(radius * math.cos(math.radians(22.5 + 45 * i)), 2.42 + radius * math.sin(math.radians(22.5 + 45 * i))) for i in range(8)]
    sign("stop_edge", "sign_white", plate(octagon(0.40), -0.052, -0.036))
    sign("stop", "sign_red", plate(octagon(0.37), -0.058, -0.052))
    sign("stop_words", "sign_white", words("STOP", (0, 2.42), 0.19, -0.058))
    rectangle = lambda w, y0, y1: [(-w, y0), (w, y0), (w, y1), (-w, y1)]
    sign("no_parking", "sign_white", plate(rectangle(0.21, 1.35, 1.9), -0.05, -0.036))
    sign("no_parking_words", "sign_red", joined(words("NO", (0, 1.77), 0.12, -0.05, raised=0.006), words("PARKING", (0, 1.60), 0.062, -0.05, raised=0.006),
                                                plate(rectangle(0.13, 1.44, 1.465), -0.056, -0.05)))
    sign("street_front", "sign_green", plate(rectangle(0.52, 2.98, 3.17), -0.045, -0.03), 12)
    sign("street_front_words", "sign_white", words("PINE ST", (0, 3.075), 0.105, -0.045, raised=0.006), 12)
    sign("street_side", "sign_green", plate(rectangle(0.52, 3.2, 3.39), -0.045, -0.03), 58)
    sign("street_side_words", "sign_white", words("SNOW RD", (0, 3.295), 0.105, -0.045, raised=0.006), 58)

    # A board on two legs, in front of the crossing.
    x, z = 0.35, 2.7
    lean = lambda shape: ([(a, b - 0.0, c + 0.22 * (b - PAVEMENT)) for a, b, c in shape[0]], shape[1])
    def board(name, look, shape): put(name, look, (turned(lean(shape)[0], 40, (x, 0, z)), shape[1]), solid=False)
    board("board", "sign_dark", plate([(-0.33, PAVEMENT), (0.33, PAVEMENT), (0.33, 1.2), (-0.33, 1.2)], -0.25, -0.225))
    board("board_words", "sign_white", joined(words("CAFE", (0, 0.95), 0.15, -0.25, raised=0.006), words("OPEN", (0, 0.68), 0.15, -0.25, raised=0.006),
                                              plate([(-0.2, 0.42), (0.2, 0.42), (0.2, 0.45), (-0.2, 0.45)], -0.256, -0.25)))
    back = plate([(-0.33, PAVEMENT), (0.33, PAVEMENT), (0.33, 1.2), (-0.33, 1.2)], 0.225, 0.25)
    put("board_back", "sign_dark", (turned([(a, b, c - 0.22 * (b - PAVEMENT)) for a, b, c in back[0]], 40, (x, 0, z)), back[1]))


def small_things():
    x, z = 0.15, -1.3
    put("hydrant", "hydrant_red", joined(
        lathe((x, PAVEMENT, z), [(0.17, 0), (0.17, 0.05), (0.12, 0.06), (0.12, 0.5), (0.155, 0.51), (0.155, 0.56), (0.13, 0.57), (0.12, 0.66), (0.07, 0.75), (0.035, 0.77), (0.035, 0.83)], 18),
        tube([(x - 0.22, PAVEMENT + 0.4, z), (x + 0.22, PAVEMENT + 0.4, z)], 0.055, 12), tube([(x - 0.25, PAVEMENT + 0.4, z), (x - 0.21, PAVEMENT + 0.4, z)], 0.07, 8),
        tube([(x + 0.21, PAVEMENT + 0.4, z), (x + 0.25, PAVEMENT + 0.4, z)], 0.07, 8), tube([(x, PAVEMENT + 0.36, z - 0.21), (x, PAVEMENT + 0.36, z)], 0.075, 12)))
    for i, (px, pz) in enumerate(((-3.9, -1.65), (0.75, -1.72))):
        post("bollard_%d" % i, "rust", px, pz, PAVEMENT, 1.0, 0.065)
        put("bollard_top_%d" % i, "rust", lathe((px, 1.0, pz), [(0.075, -0.05), (0.075, 0), (0.04, 0.035)], 14))

    # The bin, open, with a bag in it.
    x, z, h = -2.75, -1.15, 0.36
    walls = [[(x - h, z - h), (x + h, z - h), (x + h, z - h + 0.03), (x - h, z - h + 0.03)], [(x - h, z + h - 0.03), (x + h, z + h - 0.03), (x + h, z + h), (x - h, z + h)],
             [(x - h, z - h), (x - h + 0.03, z - h), (x - h + 0.03, z + h), (x - h, z + h)], [(x + h - 0.03, z - h), (x + h, z - h), (x + h, z + h), (x + h - 0.03, z + h)]]
    put("bin", "bin", joined(*[slab(w, PAVEMENT, 1.05) for w in walls], block((x - h, PAVEMENT, z - h), (x + h, 0.3, z + h)),
                             *[block((x - h - 0.02, y, z - h - 0.02), (x + h + 0.02, y + 0.05, z - h)) for y in (0.35, 1.0)],
                             *[block((x + h, y, z - h - 0.02), (x + h + 0.02, y + 0.05, z + h + 0.02)) for y in (0.35, 1.0)]))
    bag = []
    for px, py, pz, r in ((x - 0.08, 0.95, z + 0.05, 0.25), (x + 0.15, 0.9, z - 0.12, 0.2)):
        bag.append(lathe((px, py, pz), [(r * math.cos(math.radians(a)) * (1 + 0.07 * math.sin(a)), r * 0.85 * math.sin(math.radians(a))) for a in range(-80, 81, 20)] + [(0.03, r * 0.92), (0.06, r * 1.15)], 11))
    put("bags", "bag", joined(*bag))
    corners, triangles = block((-0.32, 0, -0.24), (0.32, 0.38, 0.24))
    put("carton", "carton", (turned(corners, 24, (-5.25, PAVEMENT, 0.95)), triangles))
    corners, triangles = block((-0.325, 0.1, -0.03), (0.325, 0.385, 0.03))
    put("carton_tape", "carton_tape", (turned(corners, 24, (-5.25, PAVEMENT, 0.95)), triangles), solid=False)


def bicycle():
    """Against the side wall, along z."""
    x = SIDE + 0.34
    lean = 0.16
    at = lambda z, y: (x - lean * y, PAVEMENT + y, z)
    r = 0.34
    back, front, pedals, seat, neck = at(4.75, r), at(5.8, r), at(5.18, 0.3), at(5.03, 0.88), at(5.62, 0.8)
    axis = unit((1, lean, 0))
    put("bicycle_tires", "rubber", joined(ring(back, r - 0.02, 0.02, axis), ring(front, r - 0.02, 0.02, axis)), solid=False)
    spokes = []
    for middle in (back, front):
        for i in range(12):
            a = math.pi * i / 6
            out = add(times((0, 0, 1), math.cos(a)), times(unit((-lean, 1, 0)), math.sin(a)))
            spokes.append(tube([middle, add(middle, times(out, r - 0.03))], 0.003, 4))
        spokes.append(tube([add(middle, times(axis, -0.05)), add(middle, times(axis, 0.05))], 0.02, 8))
    put("bicycle_spokes", "steel", joined(*spokes), solid=False)
    pipes = [(back, pedals), (back, seat), (pedals, seat), (seat, neck), (pedals, neck), (front, neck), (neck, at(5.6, 0.95))]
    handle = at(5.6, 0.95)
    put("bicycle", "bicycle", joined(*[tube([a, b], 0.016, 8) for a, b in pipes], tube([seat, add(seat, (-0.01, 0.06, -0.01))], 0.014, 8),
                                     tube([add(handle, times(axis, d)) if abs(d) < 0.2 else add(handle, add(times(axis, d), (0, 0.02, -0.1))) for d in (-0.26, -0.15, 0.15, 0.26)], 0.013, 8),
                                     ring(pedals, 0.08, 0.008, axis, 6, 18)), solid=False)
    put("bicycle_seat", "rubber", tube([add(seat, (-0.015, 0.08, -0.13)), add(seat, (-0.015, 0.085, -0.03)), add(seat, (-0.015, 0.08, 0.14))], [0.05, 0.055, 0.015], 10), solid=False)


def tree():
    x, z = -6.25, -0.35
    put("bed_edge", "stone", joined(*[block(a, b) for a, b in (((x - 0.95, PAVEMENT, z - 0.85), (x + 0.95, 0.27, z - 0.75)), ((x - 0.95, PAVEMENT, z + 0.75), (x + 0.95, 0.27, z + 0.85)),
                                                              ((x - 0.95, PAVEMENT, z - 0.75), (x - 0.85, 0.27, z + 0.75)), ((x + 0.85, PAVEMENT, z - 0.75), (x + 0.95, 0.27, z + 0.75)))]))
    box("bed", "soil", (x - 0.85, PAVEMENT, z - 0.75), (x + 0.85, 0.24, z + 0.75))
    branches, leaves = [], []

    def grow(start, way, length, radius, depth):
        path, at = [start], start
        for i in range(3):
            way = unit(add(way, (random.uniform(-0.16, 0.16), random.uniform(-0.02, 0.12), random.uniform(-0.16, 0.16))))
            at = add(at, times(way, length / 3))
            path.append(at)
        branches.append(tube(path, [radius, radius * 0.86, radius * 0.74, radius * (0.62 if depth else 0.25)], 9 if depth > 3 else 6 if depth > 1 else 4))
        if depth == 0:
            if random.random() < 0.10:
                leaves.append(at)
            return
        count = 3 if depth > 2 or random.random() < 0.5 else 2
        first = random.uniform(0, 6.28)
        for i in range(count):
            angle = first + 6.28 * i / count + random.uniform(-0.5, 0.5)
            side = unit(cross(way, (math.cos(angle), 0.01, math.sin(angle))))
            grow(at, unit(add(times(way, 1.0), times(side, random.uniform(0.55, 0.95)))), length * random.uniform(0.66, 0.84), radius * 0.62, depth - 1)
    grow((x, 0.2, z), (0.04, 1, -0.03), 1.75, 0.105, 5)
    put("tree", "bark", joined(*branches), solid=False)
    box("tree_trunk", None, (x - 0.12, 0.2, z - 0.12), (x + 0.12, 2, z + 0.12))
    # The last leaves, and some on the ground.
    for i in range(70):
        a, d = random.uniform(0, 6.28), 2.4 * math.sqrt(random.random())
        px, pz = x + 0.5 + d * math.cos(a), z + 0.4 * d * math.sin(a)
        inside = abs(px - x) < 0.95 and abs(pz - z) < 0.85
        if px > -7.9 and pz > -1.7:
            leaves.append((px, (0.25 if inside else PAVEMENT) + 0.012, pz))
    flat = []
    for at in leaves:
        a, s, low = random.uniform(0, 6.28), random.uniform(0.035, 0.06), at[1] < 0.5
        u = (math.cos(a) * s, random.uniform(-0.1, 0.1) * s if low else -0.7 * s, math.sin(a) * s)
        v = (-math.sin(a) * s * 0.55, 0.004, math.cos(a) * s * 0.55)
        n = times(unit(cross(u, v)), 0.002)
        corners = [add(at, u), add(at, v), sub(at, u), sub(at, v), add(at, n), sub(at, n)]
        flat.append(outward((corners, [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4), (0, 1, 5), (1, 2, 5), (2, 3, 5), (3, 0, 5)])))
    put("leaves", "dry_leaf", joined(*flat), solid=False)


def around():
    # Nobody falls off, and nobody walks through the car, which the scene adds.
    for name, low, high in (("end_front", (-HALF, 0, -HALF - 0.2), (HALF, 3, -HALF)), ("end_back", (-HALF, 0, HALF), (HALF, 3, HALF + 0.2)),
                            ("end_left", (-HALF - 0.2, 0, -HALF), (-HALF, 3, HALF)), ("end_right", (HALF, 0, -HALF), (HALF + 0.2, 3, HALF)),
                            ("car_body", (-5.8, 0.15, -7.25), (-1.7, 0.85, -5.65)), ("car_top", (-5.0, 0.85, -7.1), (-3.1, 1.4, -5.8))):
        box(name, None, low, high)
    objects.append({"name": "person", "shape": {"cylinder": {"radius": 0.25, "height": 1.7}}, "position": [-0.9, PAVEMENT + 0.86, 1.0], "walk": {}})


def mirror():
    # A tall mirror that stands on the road for no reason. What is seen in it is up to the scene, which knows its place.
    at, turn = (1.5, 0, -4.9), math.radians(-12)
    place = lambda x, y, z: (at[0] + x * math.cos(turn) + z * math.sin(turn), y, at[2] + z * math.cos(turn) - x * math.sin(turn))
    def part(low, high):   # x: to the side, z: to the front
        corners, triangles = block(low, high)
        return [place(*corner) for corner in corners], triangles
    wide, low, high, bar = 0.40, 0.20, 2.05, 0.07   # half the glass, its lower and upper edge, the frame
    put("mirror_glass", "mirror_glass", part((-wide, low, -0.01), (wide, high, 0)))
    put("mirror_frame", "mirror_frame", joined(part((-wide - bar, low - bar, -0.04), (-wide, high + bar, 0.025)), part((wide, low - bar, -0.04), (wide + bar, high + bar, 0.025)),
                                               part((-wide, high, -0.04), (wide, high + bar, 0.025)), part((-wide, low - bar, -0.04), (wide, low, 0.025))))
    put("mirror_back", "pole_wood", joined(part((-wide, low, -0.035), (wide, high, -0.012)),
                                           *[tube([place(x, 0, 0.10), place(x, 0.13, -0.02)], 0.022, 8) for x in (-wide, wide)],
                                           *[tube([place(x, 0, -0.55), place(x * 0.8, 1.5, -0.045)], 0.022, 8) for x in (-wide, wide)]))


def night_sky(path):
    """What surrounds it, as a panorama: dark blue, a little lighter low above the ground."""
    wide, high = 512, 256
    rows = b""
    for y in range(high):
        up = math.sin(math.radians(90 - 180 * (y + 0.5) / high))
        glow = math.exp(-abs(up) * 3.2) * (1 if up > 0 else 0.55)
        color = (7 + 17 * glow, 11 + 23 * glow, 26 + 36 * glow)
        rows += b"\0" + bytes(int(c + random.random()) for _ in range(wide) for c in color)   # noise instead of bands
    def chunk(kind, data): return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    with open(path, "wb") as file:
        file.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", wide, high, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b""))


for part in (base, house, pole, street_lamp, signs, small_things, bicycle, tree, around, mirror):
    part()

folder = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Resources", "Worlds")
with open(os.path.join(folder, "street_corner.json"), "w", encoding="utf-8", newline="\n") as file:
    file.write('{\n  "gravity": [0, -9.81, 0],\n  "meshes": "street_corner.meshes",\n  "objects": [\n    ')
    file.write(",\n    ".join(json.dumps(entry) for entry in objects) + "\n  ]\n}\n")
with open(os.path.join(folder, "street_corner.meshes"), "wb") as file:   # the format is in WorldFile.cpp
    file.write(b"ZNMESHES" + struct.pack("<I", len(meshes)))
    for name, corners, triangles in meshes:
        file.write(struct.pack("<I", len(name)) + name.encode() + struct.pack("<II", len(corners), len(triangles)))
        file.write(b"".join(struct.pack("<3f", *corner) for corner in corners) + b"".join(struct.pack("<3I", *triangle) for triangle in triangles))

night_sky(os.path.join(folder, "..", "Textures", "night_blue.png"))

# A closed shape whose fronts are outside has a volume above 0.
for name, corners, triangles in meshes:
    volume = sum(dot(corners[a], cross(corners[b], corners[c])) for a, b, c in triangles) / 6
    if volume <= 0:
        print("inside out:", name, volume)
print("%d objects, %d meshes with %d triangles" % (len(objects), len(meshes), sum(len(t) for _, _, t in meshes)))
