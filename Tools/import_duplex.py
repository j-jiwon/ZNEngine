"""Turns the Duplex Apartment (IFC, a file format for buildings) into a world file of ZNEngine.

    python Tools/import_duplex.py <folder with the three .ifc files>

Writes Resources/Worlds/duplex.json and duplex.meshes. The .ifc files are not part of this repository:
https://github.com/buildingsmart-community/Community-Sample-Test-Files, "IFC 2.3.0.1 (IFC 2x3)/Duplex Apartment"
  Duplex_A_20110907.ifc, Duplex_Electrical_20121207.ifc, Duplex_Plumbing_20121113.ifc
They are CC BY 4.0, see Docs/THIRD_PARTY_LICENSES.md.

Assimp, which the engine uses anyway, reads the shapes. What a part belongs to (cold water, drain...) is
read from the text of the file here. Needs nothing but Python.
"""
import collections
import ctypes
import json
import math
import os
import re
import struct
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FEET = 0.3048

# File, and what one unit of it is in metres after Assimp has read it.
FILES = [("Duplex_A_20110907.ifc", 1.0), ("Duplex_Plumbing_20121113.ifc", 1.0), ("Duplex_Electrical_20121207.ifc", FEET)]
ROOM_NAMES = {"Room": "Stairs", "Stair": "Stairs"}
IN_ROOMS = {"outlet", "light", "light_switch", "thermostat", "toilet", "washbasin", "sink", "bathtub", "shower"}   # and all machines
MIDDLE = (4.4, 0.0, 8.9)   # of the house, becomes x = z = 0
UPPER_PIPES = 2.65         # height above which pipes belong to the upper floor: they lie under it


# ---- Vectors and matrices -----------------------------------------------------------------------

def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def length(a): return math.sqrt(dot(a, a))
def scaled(a, k): return (a[0] * k, a[1] * k, a[2] * k)
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])


def multiply(a, b):
    return [[sum(a[r][k] * b[k][c] for k in range(4)) for c in range(4)] for r in range(4)]


def axis_and_degrees(m):
    """Of a rotation matrix."""
    angle = math.acos(max(-1.0, min(1.0, (m[0][0] + m[1][1] + m[2][2] - 1.0) / 2.0)))
    if angle < 1e-6:
        return None
    axis = (m[2][1] - m[1][2], m[0][2] - m[2][0], m[1][0] - m[0][1])
    if math.pi - angle < 1e-3:   # half a turn: the difference above vanishes
        k = max(range(3), key=lambda i: m[i][i])
        axis = tuple((m[r][k] + m[k][r]) / 2.0 + (1.0 if r == k else 0.0) for r in range(3))
    size = length(axis)
    return scaled(axis, 1.0 / size), math.degrees(angle)


# ---- Reading ------------------------------------------------------------------------------------

def read_shapes(path):
    """The scene as Assimp sees it, by way of a .glb file."""
    assimp = ctypes.CDLL(os.path.join(ROOT, "Library", "Bin", "x64", "assimp-vc143-mt.dll"))
    assimp.aiImportFile.restype = ctypes.c_void_p
    assimp.aiImportFile.argtypes = [ctypes.c_char_p, ctypes.c_uint]
    assimp.aiExportScene.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_uint]
    assimp.aiGetErrorString.restype = ctypes.c_char_p
    assimp.aiReleaseImport.argtypes = [ctypes.c_void_p]
    scene = assimp.aiImportFile(path.encode(), 0x8 | 0x2)   # triangles, shared corners
    if not scene:
        sys.exit("%s: %s" % (path, assimp.aiGetErrorString().decode()))
    with tempfile.TemporaryDirectory() as folder:
        glb = os.path.join(folder, "scene.glb")
        if assimp.aiExportScene(scene, b"glb2", glb.encode(), 0) != 0:
            sys.exit("%s: cannot convert" % path)
        with open(glb, "rb") as file:
            data = file.read()
    assimp.aiReleaseImport(scene)
    size = struct.unpack_from("<I", data, 12)[0]
    return json.loads(data[20:20 + size]), data[28 + size:]


def read_lines(path):
    with open(path, encoding="latin-1") as file:
        return dict(re.findall(r"^#(\d+)\s*=\s*(IFC.*);\s*$", file.read(), re.M))


def numbers_in(text):
    return [float(v) for v in re.findall(r"-?\d+\.\d*(?:E-?\d+)?", text)]


def read_frames(lines):
    """{id of a part: [(the 4 outer and the 4 inner corners of one end, the same of the other end)]}
    Window frames are a rectangle with a hole, pulled long. Assimp leaves the hole out."""
    def refs(number):
        return re.findall(r"#(\d+)", lines[number])

    def point(number):
        return numbers_in(lines[number])

    def solids(number, seen):
        if number in seen or not lines[number].startswith((
                "IFCPRODUCTDEFINITIONSHAPE", "IFCSHAPEREPRESENTATION", "IFCMAPPEDITEM", "IFCREPRESENTATIONMAP", "IFCEXTRUDEDAREASOLID")):
            return
        seen.add(number)
        if lines[number].startswith("IFCEXTRUDEDAREASOLID"):
            yield number
        for other in refs(number):
            yield from solids(other, seen)

    result = collections.defaultdict(list)
    for number, text in lines.items():
        if not text.startswith("IFCWINDOW("):
            continue
        guid = text.split("'")[1]
        shape = next(r for r in refs(number) if lines[r].startswith("IFCPRODUCTDEFINITIONSHAPE"))
        for solid in solids(shape, set()):
            profile, placement, direction = refs(solid)[:3]
            if not lines[profile].startswith("IFCARBITRARYPROFILEDEFWITHVOIDS"):
                continue
            middle, *axes = refs(placement)
            up, right = [tuple(point(a)) for a in axes] if axes else ((0.0, 0.0, 1.0), (1.0, 0.0, 0.0))
            side, way = cross(up, right), point(direction)
            depth = numbers_in(lines[solid])[-1]

            def place(x, y, z):
                return tuple(point(middle)[i] + right[i] * x + side[i] * y + up[i] * z for i in range(3))
            loops = [[point(p) for p in refs(loop)[:4]] for loop in refs(profile)]
            if len(loops) != 2 or any(len(refs(loop)) != 5 for loop in refs(profile)):
                continue
            outer, inner = loops
            inner = [min(inner, key=lambda p: math.dist(p, corner)) for corner in outer]
            result[guid].append([[place(x + way[0] * t, y + way[1] * t, way[2] * t) for x, y in outer + inner] for t in (0.0, depth)])
    return result


def with_holes(corners, triangles, frames):
    """Takes the filled boxes out and puts the frames in."""
    for ends in frames:
        near, far = [[(x, y, -z) for x, y, z in end] for end in ends]
        box = near[:4] + far[:4]
        on = [any(math.dist(c, b) < 0.001 for b in box) for c in corners]
        left = [t for t in triangles if not all(on[i] for i in t)]
        if len(left) == len(triangles):
            continue   # of another material
        first = len(corners)
        corners = corners + near + far
        quads = []
        for k in range(4):
            n = (k + 1) % 4
            quads += [(k, n, n + 4, k + 4), (k + 8, k + 12, n + 12, n + 8), (k, k + 8, n + 8, n), (k + 4, n + 4, n + 12, k + 12)]
        triangles = left + [tuple(first + i for i in t) for a, b, c, d in quads for t in ((a, b, c), (a, c, d))]
    return corners, triangles


def read_properties(lines):
    """{id of a part: {property: value}}"""
    values, sets, result = {}, {}, collections.defaultdict(dict)
    for number, text in lines.items():
        if text.startswith("IFCPROPERTYSINGLEVALUE("):
            found = re.match(r"IFCPROPERTYSINGLEVALUE\('([^']*)',[^,]*,IFC\w+\('?(.*?)'?\),", text)
            if found:
                values[number] = found.groups()
        elif text.startswith("IFCPROPERTYSET("):
            sets[number] = re.findall(r"#(\d+)", text[text.rindex("("):])
    for text in lines.values():
        if text.startswith("IFCRELDEFINESBYPROPERTIES("):
            parts, own = re.search(r"\(([#\d,]*)\),#(\d+)\)$", text).groups()
            for part in re.findall(r"\d+", parts):
                guid = re.match(r"IFC\w+\('([^']*)'", lines[part])
                for value in sets.get(own, []):
                    if value in values:
                        result[guid.group(1)][values[value][0]] = values[value][1]
    return result


# ---- What things are ----------------------------------------------------------------------------

SYSTEMS = [("Sanitary", "pipe_drain"), ("Domestic Hot Water", "pipe_hot"), ("Domestic Cold Water", "pipe_cold"), ("Hydronic", "pipe_heating")]


def describe(kind, name, properties, material):
    """The name of a part and its look, or None to leave it out."""
    system = properties.get("System Classification", "")
    if kind == "FlowSegment" or kind == "FlowFitting":
        if "PVC" in name or "RoofDrain" in name or "Storm" in properties.get("System Name", ""):
            look = "pipe_rain"
        else:
            look = next((look for text, look in SYSTEMS if text in system), "pipe_other")
        return look[5:] + ("_pipe" if kind == "FlowSegment" else "_joint"), look
    if material.startswith("Glass-Frosted"):
        return "light", "lamp"
    for text, own, look in [
            ("Receptacle", "outlet", "outlet"), ("LightingSwitches", "light_switch", "switch"), ("Panelboard", "breaker_panel", "panel"),
            ("PendantLight", "light_fitting", "device"), ("SconceLight", "light_fitting", "device"), ("SmokeDetector", "smoke_detector", "device"),
            ("Thermostat", "thermostat", "device"), ("Telephone", "telephone", "device"), ("FireAlarm", "fire_alarm", "device"),
            ("Refrigerator", "fridge", "appliance"), ("Range", "stove", "appliance"), ("Microwave", "microwave", "appliance"),
            ("CentrifugalFan", "roof_fan", "machine"), ("InlinePump", "pump", "machine"), ("Boiler", "boiler", "machine"),
            ("Faucet", "faucet", "chrome"), ("BallValve", "valve", "chrome"), ("Backflow", "valve", "chrome"),
            ("WaterCloset", "toilet", "ceramic"), ("Lavatory", "washbasin", "ceramic"), ("BathTub", "bathtub", "ceramic"),
            ("ShowerStall", "shower", "shower"), ("Sink-Island", "sink", "steel")]:
        if text in name:
            return own, look
    if material.startswith("Glass"):
        if "Table" in name:   # as high as the wood around and below it, so it would only flicker
            return None
        return kind.lower() + "_glass", "glass"
    if kind.startswith("Wall"):
        return "wall", "brick" if "Exterior" in name or "Foundation" in name else "wall"
    for own, look in [("Covering", "ceiling"), ("Footing", "concrete"), ("Beam", "beam"), ("Railing", "beam"),
                      ("Stair", "stairs"), ("Door", "door"), ("Window", "window")]:
        if kind.startswith(own):
            return own.lower(), look
    if kind == "Member":
        return "stair_side", "stairs"
    if kind == "Slab":
        return ("roof", "roof") if "Roof" in name else ("floor", "floor")
    for text, own, look in [("Cabinet", "cabinet", "cabinet"), ("CounterTop", "counter", "counter"), ("Bed", "bed", "cloth"),
                            ("Sofa", "sofa", "cloth"), ("Table", "table", "table")]:
        if text in name:
            return own, look
    return None


# ---- Shapes -------------------------------------------------------------------------------------

def simplified(corners, triangles, cell):
    """Corners in the same cell become one. For taps with 17000 triangles."""
    cells, kept, where = {}, [], []
    for corner in corners:
        key = tuple(round(v / cell) for v in corner)
        if key not in cells:
            cells[key] = len(kept)
            kept.append(corner)
        where.append(cells[key])
    result, seen = [], set()
    for a, b, c in triangles:
        a, b, c = where[a], where[b], where[c]
        if a != b and b != c and a != c and tuple(sorted((a, b, c))) not in seen:
            seen.add(tuple(sorted((a, b, c))))
            result.append((a, b, c))
    return kept, result


def crossings(origin, way, corners, triangles):
    """How many of the triangles a ray goes through."""
    count = 0
    for a, b, c in triangles:
        a, b, c = corners[a], corners[b], corners[c]
        ab, ac = sub(b, a), sub(c, a)
        p = cross(way, ac)
        size = dot(ab, p)
        if abs(size) < 1e-12:
            continue
        s = sub(origin, a)
        u = dot(s, p) / size
        q = cross(s, ab)
        v = dot(way, q) / size
        if u >= 0 and v >= 0 and u + v <= 1 and dot(ac, q) / size > 1e-5:
            count += 1
    return count


def along(a, b, c, d):
    """Whether the lines a-b and c-d lie on each other for some length."""
    way = sub(b, a)
    size = length(way)
    way = scaled(way, 1.0 / size)
    if any(length(cross(sub(p, a), way)) > 0.0005 for p in (c, d)):
        return False
    ends = sorted((dot(sub(c, a), way), dot(sub(d, a), way)))
    return min(size, ends[1]) - max(0.0, ends[0]) > 0.001


def facing_out(corners, triangles):
    """Counterclockwise seen from outside, which not all of the file is."""
    triangles = list(triangles)
    edges = collections.defaultdict(list)
    for t, triangle in enumerate(triangles):
        for k in range(3):
            edges[tuple(sorted((triangle[k], triangle[(k + 1) % 3])))].append(t)

    def grown(only_pairs):
        """Groups of triangles that touch along an edge. By pairs: turned to agree with their neighbour."""
        left = set(range(len(triangles)))
        while left:
            group = [left.pop()]
            for t in group:
                for k in range(3):
                    a, b = triangles[t][k], triangles[t][(k + 1) % 3]
                    others = edges[tuple(sorted((a, b)))]
                    if only_pairs and len(others) != 2:
                        continue
                    for other in others:
                        if other in left:
                            left.remove(other)
                            group.append(other)
                            x, y, z = triangles[other]
                            if only_pairs and (a, b) in ((x, y), (y, z), (z, x)):
                                triangles[other] = (x, z, y)
            yield group

    # The sides of a hole in a wall may share no edge with the wall: one of them has it in pieces.
    bodies = {t: body for body in grown(False) for t in body}
    open_edges = []
    for edge, own in edges.items():
        if len(own) == 1:
            a, b = (corners[c] for c in edge)
            open_edges.append((edge, own[0], [min(p) - 0.0005 for p in zip(a, b)], [max(p) + 0.0005 for p in zip(a, b)]))
    open_edges.sort(key=lambda e: e[2][0])
    for i, (one, t, low, high) in enumerate(open_edges):
        for other, u, low2, high2 in open_edges[i + 1:]:
            if low2[0] > high[0]:
                break
            if bodies[t] is not bodies[u] and low2[1] <= high[1] and low[1] <= high2[1] and low2[2] <= high[2] and low[2] <= high2[2] \
                    and along(*(corners[c] for c in one + other)):
                joined = bodies[t] + bodies[u]
                for x in joined:
                    bodies[x] = joined
    for patch in list(grown(True)):
        whole = [triangles[t] for t in bodies[patch[0]]]
        closed = all(len(edges[tuple(sorted((triangles[t][k], triangles[t][(k + 1) % 3])))]) == 2 for t in patch for k in range(3))
        if closed:
            base = corners[triangles[patch[0]][0]]
            turned = sum(dot(sub(corners[a], base), cross(sub(corners[b], base), sub(corners[c], base))) for a, b, c in (triangles[t] for t in patch)) < 0
        else:
            def normal(t):
                a, b, c = (corners[i] for i in triangles[t])
                return cross(sub(b, a), sub(c, a))
            votes = 0.0   # an open shape can fool one of them
            for t in sorted(patch, key=lambda t: -length(normal(t)))[:9]:
                way = normal(t)
                size = length(way)
                if size < 1e-10:
                    continue
                way = scaled(way, 1.0 / size)
                a, b, c = (corners[i] for i in triangles[t])
                middle = add(add(scaled(a, 0.31), scaled(b, 0.36)), scaled(c, 0.33))
                votes += size * (crossings(middle, way, corners, whole) % 2 - crossings(middle, scaled(way, -1.0), corners, whole) % 2)
            turned = votes > 0
        if turned:
            for t in patch:
                a, b, c = triangles[t]
                triangles[t] = (a, c, b)
    return triangles


def as_pipe(corners, triangles):
    """(middle, direction, radius, length) if this is a straight round pipe. Its two ends are flat, so more
    triangles face along the pipe than any other way."""
    ways = collections.Counter()
    for a, b, c in triangles:
        n = cross(sub(corners[b], corners[a]), sub(corners[c], corners[a]))
        size = length(n)
        if size > 1e-12:
            n = scaled(n, 1.0 / size)
            if (round(n[0], 2), round(n[1], 2), round(n[2], 2)) < (0, 0, 0):
                n = scaled(n, -1.0)
            ways[tuple(round(v, 3) + 0.0 for v in n)] += 1
    if not ways:
        return None
    way = ways.most_common(1)[0][0]
    way = scaled(way, 1.0 / length(way))
    along = [dot(corner, way) for corner in corners]
    low, high = min(along), max(along)
    ends = [[c for c, t in zip(corners, along) if abs(t - end) < 1e-4] for end in (low, high)]
    if len(ends[0]) + len(ends[1]) != len(corners) or min(map(len, ends)) < 8:
        return None
    middles = []
    for end in ends:
        end = list({tuple(round(v, 5) for v in c) for c in end})
        middles.append(scaled((sum(c[0] for c in end), sum(c[1] for c in end), sum(c[2] for c in end)), 1.0 / len(end)))
    radii = [length(sub(c, m)) for end, m in zip(ends, middles) for c in end]
    if max(radii) > 1.05 * min(radii) or length(cross(sub(middles[1], middles[0]), way)) > 0.002:
        return None
    return scaled(add(middles[0], middles[1]), 0.5), way, max(radii), high - low


# ---- Water --------------------------------------------------------------------------------------

# The file leaves the boilers unconnected. The pipes that end beside each: where cold water goes in, and hot out.
BOILERS = {"boiler_1": ("heating_pipe_2", "heating_pipe_3"), "boiler_2": ("valve_5", "heating_pipe_1")}
GAP = 0.025             # m. Pipes that end this close to something are connected to it: some elbows are missing
OUTSIDE = -4.4          # pipes that end beyond this x go to the street
STREET_BAR = 3.0
STREET_DEGREES = 12
# The boilers heat the water while it runs through them (see MACHINES), with the pump beside them: 28 kW is a
# common size. The file gives no temperature.
HEATER = {"watts": 28000, "degrees": 50, "liters": 2.0, "radius": 0.0127, "bends": 10}
# Litres a second at 3 bar, of the cold and of the hot side.
TAPS = {"washbasin": 0.10, "sink": 0.15, "shower": 0.15, "bathtub": 0.25}
CISTERN = {"liters": 4.5, "fill": 0.15}
# Of basins, m: radius of the hole at the bottom, and how far below the rim the one is that keeps them from running over.
BASINS = {"washbasin": (0.016, 0.03), "sink": (0.02, 0.04), "bathtub": (0.02, 0.06)}
TRAP = 0.09             # m of water that stands in a toilet
RING_STEPS = 32         # corners of a cut through a basin


# What is below is in the engine's axes: y is up.

def heights_at(x, z, corners, triangles):
    """Where a vertical line goes through the triangles."""
    found = []
    for a, b, c in triangles:
        a, b, c = corners[a], corners[b], corners[c]
        size = (b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2])
        if abs(size) < 1e-12:
            continue
        u = ((x - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (z - a[2])) / size
        v = ((b[0] - a[0]) * (z - a[2]) - (x - a[0]) * (b[2] - a[2])) / size
        if u >= 0 and v >= 0 and u + v <= 1:
            found.append(a[1] + u * (b[1] - a[1]) + v * (c[1] - a[1]))
    return found


def distance_to(origin, way, corners, triangles):
    """How far a level ray goes before it hits something."""
    nearest = None
    for a, b, c in triangles:
        a, b, c = corners[a], corners[b], corners[c]
        if min(a[1], b[1], c[1]) > origin[1] or max(a[1], b[1], c[1]) < origin[1]:
            continue
        ab, ac = sub(b, a), sub(c, a)
        p = cross(way, ac)
        size = dot(ab, p)
        if abs(size) < 1e-12:
            continue
        s = sub(origin, a)
        u = dot(s, p) / size
        q = cross(s, ab)
        v = dot(way, q) / size
        far = dot(ac, q) / size
        if u >= -1e-6 and v >= -1e-6 and u + v <= 1 + 1e-6 and far > 1e-4 and (nearest is None or far < nearest):
            nearest = far
    return nearest


def basin_of(corners, triangles, rim=None):
    """(deepest point, rings) of what can hold water, see PipePart::Ring."""
    low, high = ([f(c[i] for c in corners) for i in range(3)] for f in (min, max))
    rim = rim or high[1]
    cells = []
    for i in range(24):
        for k in range(24):
            x, z = low[0] + (i + 0.5) * (high[0] - low[0]) / 24, low[2] + (k + 0.5) * (high[2] - low[2]) / 24
            found = heights_at(x, z, corners, triangles)
            if found and 0.03 < rim - max(found) < (0.45 if rim == high[1] else 0.22):
                cells.append((max(found), x, z))
    bottom = min(cells)[0]
    deepest = [c for c in cells if c[0] < bottom + 0.004]
    x, z = (sum(c[i] for c in deepest) / len(deepest) for i in (1, 2))
    bottom = max(heights_at(x, z, corners, triangles))
    rings = []
    for part in (0.03, 0.08, 0.16, 0.28, 0.42, 0.56, 0.7, 0.84, 0.96):
        height = part * (rim - bottom)
        radii = [distance_to((x, bottom + height, z), (math.cos(t), 0.0, math.sin(t)), corners, triangles)
                 for t in (2 * math.pi * k / RING_STEPS for k in range(RING_STEPS))]
        if None in radii:
            sys.exit("a basin is not closed all around, %.3f m above its deepest point" % height)
        rings.append({"height": round(height, 4), "radii": [round(r, 3) for r in radii]})
    return (x, bottom, z), rings


def bodies_of(corners, triangles):
    """The triangles of each part that hangs together."""
    parent = {}
    def top(p):
        while parent.setdefault(p, p) != p:
            p = parent[p]
        return p
    at = [tuple(round(v, 4) for v in c) for c in corners]
    for a, b, c in triangles:
        parent[top(at[a])] = top(at[b])
        parent[top(at[b])] = top(at[c])
    bodies = collections.defaultdict(list)
    for triangle in triangles:
        bodies[top(at[triangle[0]])].append(triangle)
    return list(bodies.values())


def opened_toilet(corners, triangles):
    """The toilets of the file are solid and have their lid down. Without the lid, and with a bowl. Also the height of its rim."""
    def spread(body, i):
        values = [corners[c][i] for t in body for c in t]
        return min(values), max(values)
    bodies = bodies_of(corners, triangles)
    lids = [b for b in bodies if spread(b, 1)[1] - spread(b, 1)[0] < 0.04]
    if len(bodies) != 2 or len(lids) != 1:
        sys.exit("a toilet is not made of a body and a lid")
    x, z = (sum(spread(lids[0], i)) / 2 for i in (0, 2))
    half_x, half_z = (0.36 * (spread(lids[0], i)[1] - spread(lids[0], i)[0]) for i in (0, 2))
    solid = next(b for b in bodies if b is not lids[0])
    rim = spread(lids[0], 1)[0]
    lid_x, lid_z = spread(lids[0], 0), spread(lids[0], 2)

    # The flat top gives way to a rim around the bowl.
    at = [tuple(round(v, 4) for v in c) for c in corners]
    top = [t for t in solid if all(abs(corners[c][1] - rim) < 0.002 for c in t)
           and lid_x[0] - 0.05 < sum(corners[c][0] for c in t) / 3 < lid_x[1] + 0.05 and lid_z[0] - 0.05 < sum(corners[c][2] for c in t) / 3 < lid_z[1] + 0.05]
    edges = collections.Counter(tuple(sorted((at[t[k]], at[t[(k + 1) % 3]]))) for t in top for k in range(3))
    outline = {p for edge, count in edges.items() if count == 1 for p in edge}
    # The sides below have more corners than the flat top had.
    reach = [max(abs(p[i]) for p in [(q[0] - x, q[2] - z) for q in outline]) + 0.001 for i in (0, 1)]
    edges = collections.Counter(tuple(sorted((at[t[k]], at[t[(k + 1) % 3]]))) for t in solid if t not in top for k in range(3))
    outline |= {p for edge, count in edges.items() if count == 1 and all(abs(q[1] - rim) < 0.002 for q in edge)
                for p in edge if abs(p[0] - x) < reach[0] and abs(p[2] - z) < reach[1]}
    outline = sorted(outline, key=lambda p: math.atan2(p[2] - z, p[0] - x))
    if len(outline) < 8:
        sys.exit("a toilet has no flat top under its lid")
    corners = list(corners)
    flat = set(top)
    kept = [t for t in solid if t not in flat]
    def ring(points):
        first = len(corners)
        corners.extend(points)
        return [(math.atan2(p[2] - z, p[0] - x), first + i) for i, p in enumerate(points)]
    rings = [ring(outline)]
    for size, depth in ((1.0, 0.0), (0.97, 0.02), (0.9, 0.06), (0.76, 0.11), (0.55, 0.16), (0.3, 0.19), (0.12, 0.2)):
        turns = [2 * math.pi * k / 40 - math.pi + 0.01 for k in range(40)]
        rings.append(ring([(x + size * half_x * math.cos(t), rim - depth, z + size * half_z * math.sin(t)) for t in turns]))
    faces = []
    for outer, inner in zip(rings, rings[1:]):
        outer, inner = sorted(outer), sorted(inner)
        i = k = 0
        while i < len(outer) or k < len(inner):   # around both at once
            a, b = outer[i % len(outer)], inner[k % len(inner)]
            c, d = outer[(i + 1) % len(outer)], inner[(k + 1) % len(inner)]
            ahead = c[0] + (2 * math.pi if i + 1 >= len(outer) else 0), d[0] + (2 * math.pi if k + 1 >= len(inner) else 0)
            if k >= len(inner) or (i < len(outer) and ahead[0] < ahead[1]):
                faces.append((a[1], b[1], c[1]))
                i += 1
            else:
                faces.append((a[1], b[1], d[1]))
                k += 1
    last = [i for _, i in sorted(rings[-1])]
    faces += [(last[0], last[k], last[k + 1]) for k in range(1, len(last) - 1)]
    for a, b, c in faces:   # all of it is seen from above
        up = cross(sub(corners[b], corners[a]), sub(corners[c], corners[a]))[1]
        kept.append((a, b, c) if up >= 0 else (a, c, b))
    return corners, kept, rim


def spout_of(corners, over, shower):
    """Where water leaves a faucet: its end that is nearest to the middle of the basin."""
    low, high = ([f(c[i] for c in corners) for i in range(3)] for f in (min, max))
    base = ((low[0] + high[0]) / 2, (low[2] + high[2]) / 2)
    way = (over[0] - base[0], over[1] - base[1])
    way = (math.copysign(1.0, way[0]), 0.0) if abs(way[0]) > abs(way[1]) else (0.0, math.copysign(1.0, way[1]))
    reach = [c[0] * way[0] + c[2] * way[1] for c in corners]
    farthest = max(reach) - (0.11 if shower else 0.02)
    tip = [c for c, r in zip(corners, reach) if r > farthest]
    x, z = ((min(c[i] for c in tip) + max(c[i] for c in tip)) / 2 for i in (0, 2))
    return x, (sum(c[1] for c in tip) / len(tip) - 0.02 if shower else min(c[1] for c in tip)), z


def read_links(lines):
    """Pairs of parts that are connected, by their ids."""
    owner = {}
    for text in lines.values():
        if text.startswith("IFCRELCONNECTSPORTTOELEMENT("):
            port, part = re.findall(r"#(\d+)", text)[-2:]
            owner[port] = lines[part].split("'")[1]
    return [tuple(owner[port] for port in re.findall(r"#(\d+)", text)[-2:])
            for text in lines.values() if text.startswith("IFCRELCONNECTSPORTS(")]


def crossing(lines):
    """The point closest to all of these lines (a point and a direction each). None if they are parallel."""
    m = [[0.0] * 4 for _ in range(3)]
    for point, way in lines:
        for r in range(3):
            row = [(r == c) - way[r] * way[c] for c in range(3)]
            for c in range(3):
                m[r][c] += row[c]
            m[r][3] += dot(row, point)
    for i in range(3):
        best = max(range(i, 3), key=lambda r: abs(m[r][i]))
        m[i], m[best] = m[best], m[i]
        if abs(m[i][i]) < 0.01:
            return None
        for r in range(3):
            if r != i:
                k = m[r][i] / m[i][i]
                m[r] = [a - k * b for a, b in zip(m[r], m[i])]
    return tuple(m[i][3] / m[i][i] for i in range(3))


def plumbing(parts, links):
    """The water pipes for the world file. `parts`: {name: {look, low, high, and of pipes ends, radius}}.
    Everything between two branches, or two changes of width, becomes one pipe."""
    near = {name: [] for name in parts}
    def join(a, b):
        if b not in near[a]:
            near[a].append(b)
            near[b].append(a)
    for a, b in links:
        join(a, b)

    def gap(point, name):
        return math.dist(point, [min(max(v, low), high) for v, low, high in zip(point, parts[name]["low"], parts[name]["high"])])
    def fits(a, b):
        water = [{"pipe_heating": "pipe_hot"}.get(parts[n]["look"], parts[n]["look"]) for n in (a, b)]
        return water[0] == water[1] or parts[b]["look"] == "chrome" or (parts[a]["look"] == "pipe_drain" and parts[b]["look"] in ("ceramic", "shower"))
    for a in parts:
        if "ends" in parts[a] and len(near[a]) < 2:
            free = list(parts[a]["ends"])
            for b in near[a]:
                free.remove(min(free, key=lambda end: gap(end, b)))
            for end in free:
                distance, b = min((gap(end, b), b) for b in parts if b != a and b not in near[a] and fits(a, b))
                if distance < GAP:
                    join(a, b)
    for boiler, (cold, hot) in BOILERS.items():
        join(cold, boiler)
        join(boiler, hot)

    def middle_of(name):
        return tuple((low + high) / 2 for low, high in zip(parts[name]["low"], parts[name]["high"]))
    def corner(name):
        """Where the pipes that meet in a joint would meet."""
        lines = [(parts[n]["ends"][0], scaled(sub(parts[n]["ends"][1], parts[n]["ends"][0]), 1.0 / math.dist(*parts[n]["ends"])))
                 for n in near[name] if "ends" in parts[n]]
        found = crossing(lines) if len(lines) > 1 else None
        middle = middle_of(name)
        if found and math.dist(found, middle) < 0.08:
            return found
        if not lines:
            return middle
        point, way = lines[0]
        return add(point, scaled(way, dot(sub(middle, point), way)))

    kind = {name: name.rsplit("_", 1)[0] for name in parts}
    fixtures = [n for n in parts if kind[n] in TAPS or kind[n] == "toilet"]
    faucets = [n for n in parts if kind[n] == "faucet"]
    def under(faucet):
        spot = middle_of(faucet)
        return min(fixtures, key=lambda n: (kind[n] == "toilet", gap(spot, n)))

    # Where pipes end: at taps, fixtures and the street.
    result, ends, basins = [], {}, {}
    for fixture in fixtures:
        if kind[fixture] == "shower":
            continue
        toilet = kind[fixture] == "toilet"
        corners, triangles = parts[fixture]["corners"], parts[fixture]["triangles"]
        basins[fixture] = deepest, rings = basin_of(corners, triangles, parts[fixture].get("rim"))
        about = {"trap": TRAP} if toilet else {"control": fixture + "_plug", "outlet": BASINS[kind[fixture]][0],
                                               "overflow": round((rings[-1]["height"] / 0.96) - BASINS[kind[fixture]][1], 4)}
        result.append({"name": fixture + "_basin", "basin": dict(about, rings=rings), "from": fixture + "_basin", "to": fixture,
                       "position": [round(v, 4) for v in deepest]})
    for faucet in faucets:
        fixture = under(faucet)
        for pipe in near[faucet]:
            water = parts[pipe]["look"][5:]
            name = fixture + "_" + water
            ends[pipe, faucet] = name
            tap = {"control": name, "flow": TAPS[kind[fixture]]}
            middle = middle_of(fixture)
            if kind[fixture] == "shower":   # onto the middle of its floor
                floor = [h for h in heights_at(middle[0], middle[2], parts[fixture]["corners"], parts[fixture]["triangles"]) if h < 0.5 * middle[1]]
                tap["spray"] = [round(middle[0], 4), round(max(floor), 4), round(middle[2], 4)]
            else:
                middle = basins[fixture][0]
            spout = spout_of(parts[faucet]["corners"], (middle[0], middle[2]), kind[fixture] == "shower")
            result.append({"name": name, "tap": tap, "from": name + "_tap", "to": fixture + "_basin" if fixture in basins else fixture,
                           "position": [round(v, 4) for v in spout]})
            ends[pipe, faucet] = name + "_tap"
    for fixture in fixtures:
        for pipe in near[fixture]:
            drain = parts[pipe]["look"] == "pipe_drain"
            ends[pipe, fixture] = fixture if drain else fixture + "_cistern"
            if not drain:
                x, y, z = middle_of(fixture)
                result.append({"name": fixture, "cistern": dict(CISTERN, control=fixture), "from": fixture + "_cistern", "to": fixture + "_basin",
                               "position": [round(x, 4), round(parts[fixture]["high"][1], 4), round(z, 4)]})
    street = {}
    for name, part in parts.items():
        if "ends" in part and part["look"] in ("pipe_cold", "pipe_drain") and min(e[0] for e in part["ends"]) < OUTSIDE:
            number = sum(1 for n in street if parts[n]["look"] == part["look"]) + 1
            street[name] = ("main_%d" if part["look"] == "pipe_cold" else "sewer_%d") % number
            if part["look"] == "pipe_cold":
                result.append({"name": street[name], "main": {"bar": STREET_BAR, "degrees": STREET_DEGREES}, "to": street[name] + "_street"})
            else:
                result.append({"name": street[name], "sewer": {}, "from": street[name] + "_street"})

    # What leads nowhere carries no water: the vents of the drains, for one.
    stops = set(faucets) | set(fixtures)
    alive = {n: set(near[n]) for n in parts if n not in stops}
    while True:
        dead = [n for n in alive if len(alive[n]) + (n in street) < 2]
        if not dead:
            break
        for n in dead:
            for other in alive.pop(n):
                if other in alive:
                    alive[other].discard(n)

    def width(n):
        return parts[n].get("radius")
    def branches(n):
        if n in street or "ends" in parts[n]:
            return False
        widths = {width(o) for o in alive[n] if width(o)}
        return len(alive[n]) > 2 or len(widths) > 1 or n in BOILERS

    def follow(start, first):
        """The parts from a stop up to the next one."""
        way, last = [first], start
        while way[-1] not in stops and not branches(way[-1]):
            onward = [n for n in alive[way[-1]] if n != last]
            if not onward:
                return way, None   # the street
            last = way[-1]
            if onward[0] in way or len(onward) > 1:
                sys.exit("%s: cannot follow the water from here: %s" % (last, onward))
            way.append(onward[0])
        return way[:-1], way[-1]

    done, counts = set(), collections.Counter()
    starts = [(None, n) for n in street] + [(s, n) for s in [*faucets, *fixtures, *filter(branches, alive)] for n in sorted(near[s]) if n in alive]
    for start, first in starts:
        if first in done and not (branches(first) and start is not None):
            continue
        way, end = follow(start, first)
        if way and way[0] in done or not way and tuple(sorted((start, end))) in done:
            continue
        done.update(way or [tuple(sorted((start, end)))])
        def point_name(stop, beside):
            if stop is None:
                return street[beside] + "_street"
            if stop in BOILERS:
                return stop + ("_cold" if beside == BOILERS[stop][0] else "_hot")
            return ends[beside, stop] if stop in stops else stop
        points = [corner(start)] if start and start not in stops and start not in BOILERS else []
        for n in way:
            if "ends" in parts[n]:
                pair = list(parts[n]["ends"])
                if points:
                    pair.sort(key=lambda e: math.dist(e, points[-1]))
                elif start is None:
                    pair.sort(key=lambda e: e[0])
                else:
                    pair.sort(key=lambda e: gap(e, start))
                points += pair
            elif "joint" in n:
                points.append(corner(n))
        if end and end not in stops and end not in BOILERS:
            points.append(corner(end))
        points = [p for i, p in enumerate(points) if i == 0 or math.dist(p, points[i - 1]) > 0.0005]
        looks = [parts[n]["look"] for n in way or [end]]
        look = next((look for look in ("pipe_drain", "pipe_cold", "pipe_hot") if look in looks), "pipe_hot")
        radius = next((width(n) for n in way if width(n)), None) or next(width(o) for n in (start, end) if n in alive for o in alive[n] if width(o))
        number = {"pipe_drain": "waste", "pipe_hot": "hot", "pipe_cold": "cold"}[look]
        counts[number] += 1
        a, b = point_name(start, first), point_name(end, way[-1] if way else start)
        result.append({"name": "%s_%d" % (number, counts[number]),
                       "drain" if look == "pipe_drain" else "pipe": {"radius": round(radius, 4), "bends": sum(1 for n in way if "joint" in n)},
                       "from": a, "to": b, "path": [[round(v, 4) for v in p] for p in points], "look": look, "objects": way})
    for boiler in BOILERS:
        path = [next(p["path"][0 if p["from"] == side else -1] for p in result if "path" in p and side in (p["from"], p["to"]))
                for side in (boiler + "_cold", boiler + "_hot")]
        result.append({"name": boiler, "heater": dict(HEATER, control=boiler + "_off", runs=[boiler, boiler.replace("boiler", "pump")]),
                       "from": boiler + "_cold", "to": boiler + "_hot", "path": path})
    return result


# ---- Rooms --------------------------------------------------------------------------------------

def read_rooms(lines):
    """[(name, height of the floor, corners of the floor as x and z)], where the engine has them."""
    def refs(number):
        return re.findall(r"#(\d+)", lines[number])

    def points(number):
        if lines[number].startswith("IFCCARTESIANPOINT"):
            yield numbers_in(lines[number])
            return
        for other in refs(number):
            yield from points(other)

    def moved_by(placement):
        """Storeys and rooms are moved, but never turned."""
        total = (0.0, 0.0, 0.0)
        for other in refs(placement):
            if lines[other].startswith("IFCLOCALPLACEMENT"):
                total = add(total, moved_by(other))
            elif len(refs(other)) > 1:
                sys.exit("room placed in a way that is not understood")
            else:
                total = add(total, next(points(other)))
        return total

    rooms = []
    for number, text in lines.items():
        if not text.startswith("IFCSPACE("):
            continue
        _, placement, shape = refs(number)
        name = text.split("'")[-2].capitalize()
        body = refs(refs(shape)[0])[-1]
        if lines[body].startswith("IFCEXTRUDEDAREASOLID"):
            profile, place, _ = refs(body)
            middle, *axes = refs(place)
            up, right = [tuple(numbers_in(lines[a])) for a in axes] if axes else ((0.0, 0.0, 1.0), (1.0, 0.0, 0.0))
            side, middle, depth = cross(up, right), numbers_in(lines[middle]), numbers_in(lines[body])[-1]
            if lines[profile].startswith("IFCRECTANGLEPROFILEDEF"):
                (x, y), (a, b) = next(points(refs(profile)[0])), [v / 2 for v in numbers_in(lines[profile])[-2:]]
                flat = [(x - a, y - b), (x + a, y - b), (x + a, y + b), (x - a, y + b)]
                if numbers_in(lines[refs(refs(profile)[0])[-1]])[0] == 0.0:   # turned by 90 degrees
                    flat = [(x - b, y - a), (x + b, y - a), (x + b, y + a), (x - b, y + a)]
            else:
                flat = list(points(refs(profile)[0]))
            corners = [tuple(middle[i] + right[i] * p[0] + side[i] * p[1] + up[i] * d for i in range(3)) for d in (0.0, depth) for p in flat]
            if abs(up[2]) > 0.9:
                corners = corners[:len(flat)]
            else:   # stairs: seen from the side
                (x0, x1), (y0, y1), (z0, _) = ((min(c[i] for c in corners), max(c[i] for c in corners)) for i in range(3))
                corners = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)]
        else:   # its surface: the largest face at the bottom
            loops = [[(*p, 0.0)[:3] for p in points(loop)] for faces in refs(body) for face in refs(faces) for loop in refs(face)]
            low = min(p[2] for loop in loops for p in loop)
            corners = max((loop for loop in loops if all(p[2] - low < 0.01 for p in loop)), key=len)
        corners = [add(c, moved_by(placement)) for c in corners]
        rooms.append((ROOM_NAMES.get(name, name), min(c[2] for c in corners), [(c[0] - MIDDLE[0], MIDDLE[2] + c[1]) for c in corners]))
    return rooms


def room_of(position, rooms):
    """What stands in a wall belongs to the room that is nearest."""
    x, y, z = position
    def away(corners):
        inside, nearest = False, math.inf
        for (ax, az), (bx, bz) in zip(corners, corners[1:] + corners[:1]):
            if (az > z) != (bz > z) and x < ax + (z - az) / (bz - az) * (bx - ax):
                inside = not inside
            long = (bx - ax) ** 2 + (bz - az) ** 2
            t = max(0.0, min(1.0, ((x - ax) * (bx - ax) + (z - az) * (bz - az)) / long)) if long else 0.0
            nearest = min(nearest, math.hypot(x - ax - t * (bx - ax), z - az - t * (bz - az)))
        return 0.0 if inside else nearest
    far, name = min((away(corners), name) for name, floor, corners in rooms if floor - 0.3 < y < floor + 2.9)
    return name if far < 0.4 else None


# ---- Electricity --------------------------------------------------------------------------------

# The file says which breaker (circuit number) every outlet, light and switch is on, but draws no wires.
# Those are laid here: along the ceilings, and down to each device.
FAMILIES = {"Unit B": 1, "Unit A": 2}   # numbered like main_1 and main_2 of the water
VOLTS = 120             # of each of the two legs that come from the street; 240 between them
STREET_OHMS = 0.02
MAIN_AMPS = 100         # the file's "Mains"
CIRCUIT_AMPS = 20
PLUGGED_IN = 1500       # W, what is put into an outlet: a heater or a kettle
LAMP_WATTS = {"Pendant": 150, "Sconce": 100}   # from the names of the fittings
# Machines with a breaker of their own: W and A, for 240 V. Pump and fan as in the file, which means 208 V in three phases.
# The boilers are 147 kW there, more than the house could get, so they are taken for gas boilers. The file
# has no circuit for the stoves.
MACHINES = {"boiler": (100, 30), "pump": (540, 30), "roof_fan": (480, 30), "stove": (5000, 40)}
PLUGGED = {"fridge": 150, "microwave": 1200}   # W, at the outlet behind them. Not on a circuit in the file
OHMS = {20: 0.0052, 30: 0.0033, 40: 0.0021, 100: 0.0008}   # per m of copper, by what the wire is made for
CEILINGS = {"level_1": 2.61, "level_2": 5.74}  # wires lie above these
WIRE, SERVICE = 0.011, 0.02                    # m, how thick they are shown (radius)


def tube(path, radius, sides=8):
    """Corners and triangles of a pipe along a path, seen from outside."""
    ways = [scaled(sub(b, a), 1.0 / math.dist(a, b)) for a, b in zip(path, path[1:])]
    side = cross(ways[0], (0, 1, 0) if abs(ways[0][1]) < 0.9 else (1, 0, 0))
    side = scaled(side, 1.0 / length(side))
    up = cross(ways[0], side)
    ring = [add(scaled(side, radius * math.cos(t)), scaled(up, radius * math.sin(t))) for t in (2 * math.pi * k / sides for k in range(sides))]
    corners = [add(path[0], r) for r in ring]
    for i in range(1, len(path)):
        # Slid along the piece onto the plane that halves the bend.
        way = ways[i - 1]
        across = add(way, ways[i]) if i < len(ways) else way
        ring = [sub(r, scaled(way, dot(r, across) / dot(way, across))) for r in ring]
        corners += [add(path[i], r) for r in ring]
        if i < len(ways):   # square to the next piece again
            ring = [sub(r, scaled(ways[i], dot(r, ways[i]))) for r in ring]
            ring = [scaled(r, radius / length(r)) for r in ring]
    triangles = []
    for i in range(len(path) - 1):
        for k in range(sides):
            a, b = i * sides + k, i * sides + (k + 1) % sides
            triangles += [(a, b, b + sides), (a, b + sides, a + sides)]
    last = (len(path) - 1) * sides
    for k in range(1, sides - 1):
        triangles += [(0, k + 1, k), (last, last + k, last + k + 1)]
    return corners, facing_out(corners, triangles)


def electricity(devices):
    """(circuit, wires) for the world file. `devices`: {name: {kind, at, group, family, circuit, watts}}.
    Wires are {name, path, radius, group}."""
    circuit, wires = [], []

    def between(name, kind, values, start, end):
        circuit.append({"name": name, kind: values, "from": start, "to": end})
    def wire(name, path, amps, start, end, group):
        """Both the way there and back: twice the resistance."""
        points, path = path, []
        for p in points:
            if path and math.dist(p, path[-1]) < 0.004:
                continue
            if len(path) > 1 and length(cross(sub(path[-1], path[-2]), sub(p, path[-1]))) < 1e-7:   # straight on
                path.pop()
            path.append(p)
        far = sum(math.dist(a, b) for a, b in zip(path, path[1:]))
        between(name, "wire", {"ohms": round(2 * OHMS[amps] * far, 5), "amps": amps}, start, end)
        wires.append({"name": name, "path": path, "radius": SERVICE if amps == MAIN_AMPS else WIRE, "group": group})

    # What stands at an outlet uses the one behind it.
    outlets = [n for n, d in devices.items() if d["kind"] == "outlet"]
    for name, device in devices.items():
        if device["kind"] in PLUGGED or "family" not in device:
            device["outlet"] = min(outlets, key=lambda n: math.dist(devices[n]["at"], device["at"]))
            device["family"] = devices[device["outlet"]]["family"]

    for family in sorted(FAMILIES.values()):
        own = {n: d for n, d in devices.items() if d["family"] == family}
        neutral = "neutral_%d" % family
        panel = next(d["at"] for d in own.values() if d["kind"] == "breaker_panel")
        out = math.copysign(1.0, panel[2])
        for leg, side in (("a", -0.05), ("b", 0.05)):
            street, meter, bus = ("%s_%d_%s" % (n, family, leg) for n in ("street", "meter", "bus"))
            ends = (neutral, street) if leg == "a" else (street, neutral)   # the legs push in turn: 240 V between them
            between("power_%d_%s" % (family, leg), "source", {"volts": VOLTS, "ohms": STREET_OHMS}, *ends)
            x, y, z = panel[0] + side, panel[1] - 0.6, panel[2]
            wire("service_%d_%s" % (family, leg), [(x, 0.25, z + out * 3.0), (x, 0.25, z), (x, y, z)], MAIN_AMPS, street, meter, "level_1")
            between("main_breaker_%d_%s" % (family, leg), "breaker", {"control": "main_breaker_%d_off" % family, "amps": MAIN_AMPS}, meter, bus)

        numbers = sorted({d["circuit"] for d in own.values() if "circuit" in d})
        machines = [n for kind in MACHINES for n, d in own.items() if d["kind"] == kind]
        rows = numbers + machines
        for row, number in enumerate(rows):
            start = add(panel, ((row - (len(rows) - 1) / 2) * 0.032, 0.6, 0))
            over = 0.026 * (row % 6)   # above the wires of the others
            def top(device, shift=0.0):
                x, _, z = device["at"]
                return (x + shift, CEILINGS[device["group"]] + over, z + shift)
            root = (start[0], CEILINGS["level_1"] + over, start[2])
            def across(a, b):
                """From one spot above a ceiling to another: up or down first, then along the walls."""
                level = (a[0], b[1], a[2])
                return [a, level, (a[0], b[1], b[2]), b]

            if number in machines:
                watts, amps = MACHINES[own[number]["kind"]]
                off = number + "_breaker_off"
                between(number + "_breaker", "breaker", {"control": off, "amps": amps}, "bus_%d_a" % family, number + "_feed")
                between(number + "_breaker_b", "breaker", {"control": off, "amps": amps}, "bus_%d_b" % family, number + "_back")
                wire(number + "_wire", [start, *across(root, top(own[number])), own[number]["at"]], amps, number + "_feed", number + "_in", own[number]["group"])
                between(number + "_switch", "switch", {"control": number}, number + "_in", number + "_on")
                between(number, "load", {"volts": 2 * VOLTS, "watts": watts}, number + "_on", number + "_back")
                continue

            label = "%d_%d" % (family, number)
            leg = "ab"[(number - 1) // 2 % 2]   # as breakers sit in a panel: two on one leg, two on the other
            between("breaker_" + label, "breaker", {"control": "breaker_%s_off" % label, "amps": CIRCUIT_AMPS}, "bus_%d_%s" % (family, leg), "circuit_" + label)
            waiting = [n for n, d in own.items() if d.get("circuit") == number and d["kind"] in ("outlet", "light_switch")]
            light = next((n for n, d in own.items() if d.get("circuit") == number and d["kind"] == "light"), None)   # one, if any

            # From the panel to the nearest one, and always on from the nearest that has it already.
            tops, comes_from, leads_to = {None: root}, {}, collections.defaultdict(list)
            while waiting:
                _, a, b = min((sum(abs(p - q) for p, q in zip(tops[a], top(own[b]))), a or "", b) for a in tops for b in waiting)
                a = a or None
                waiting.remove(b)
                # One above the other in the same wall: next to each other up here.
                close = sum(1 for t in tops.values() if math.dist(t, top(own[b])) < 0.03)
                tops[b] = add(top(own[b]), (0.03 * close, 0, 0))
                comes_from[b] = a
                leads_to[a].append(b)
            count = 0
            def lay(path, start_point, end_point, group):
                nonlocal count
                count += 1
                wire("wire_%s_%d" % (label, count), path, CIRCUIT_AMPS, start_point, end_point, group)
            for index, (name, before) in enumerate(comes_from.items()):
                device = own[name]
                shift = (index % 5 - 2) * 0.024   # not inside the others of this circuit
                a, b = tops[before], tops[name]
                path = [a, *(add(p, (shift, 0, shift)) for p in across(a, b)), b]
                if before is None:
                    path = [start, *path]
                from_point = "circuit_" + label if before is None else before + ("_box" if leads_to[before] else "_in")
                if leads_to[name]:
                    lay(path, from_point, name + "_box", device["group"])
                    lay([b, device["at"]], name + "_box", name + "_in", device["group"])
                else:
                    lay([*path, device["at"]], from_point, name + "_in", device["group"])
                if device["kind"] == "outlet":
                    between(name + "_plug", "switch", {"control": name}, name + "_in", name + "_on")
                    between(name, "load", {"volts": VOLTS, "watts": PLUGGED_IN}, name + "_on", neutral)
                    for other, d in own.items():
                        if d.get("outlet") == name and d["kind"] in PLUGGED:
                            between(other + "_plug", "switch", {"control": other}, name + "_in", other + "_on")
                            between(other, "load", {"volts": VOLTS, "watts": PLUGGED[d["kind"]]}, other + "_on", neutral)
                else:
                    between(name, "switch", {"control": light}, name + "_in", name + "_out")
                    aside = add(device["at"], (0.024, 0, 0.024))
                    above = top(own[light])
                    lay([aside, *across(top(device, 0.024), above), own[light]["at"]], name + "_out", light + "_in", own[light]["group"])
                    between(light, "load", {"volts": VOLTS, "watts": own[light]["watts"]}, light + "_in", neutral)
    return circuit, wires


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    objects, meshes, mesh_names, counts = [], [], {}, collections.Counter()
    devices = {}   # that use electricity: what is known of them, by name
    water, water_names, links = {}, {}, []   # of the plumbing file: what is known of its parts, by name, and their names by id
    placed = set()   # machines are in more than one file
    for file_name, unit in FILES:
        path = os.path.join(sys.argv[1], file_name)
        scene, data = read_shapes(path)
        lines = read_lines(path)
        properties, frames = read_properties(lines), read_frames(lines)
        if file_name.startswith("Duplex_Plumbing"):
            links = read_links(lines)
        if file_name.startswith("Duplex_A"):
            rooms = read_rooms(lines)
        nodes = scene["nodes"]
        parents = {child: i for i, node in enumerate(nodes) for child in node.get("children", [])}

        def placement(i):
            m = nodes[i].get("matrix", [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1])
            m = [[m[c * 4 + r] for c in range(4)] for r in range(4)]
            return multiply(placement(parents[i]), m) if i in parents else m

        def numbers(index, form, width):
            accessor = scene["accessors"][index]
            view = scene["bufferViews"][accessor["bufferView"]]
            start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
            step = view.get("byteStride", struct.calcsize(form) * width)
            return [struct.unpack_from("<%d%s" % (width, form), data, start + step * k) for k in range(accessor["count"])]

        for i, node in enumerate(nodes):
            if "mesh" not in node:
                continue
            part = i
            while not nodes[part]["name"].startswith("Ifc") or nodes[part]["name"].startswith("IfcMapped"):
                part = parents[part]
            kind, name, guid = re.match(r"Ifc([A-Za-z]+)_(.*)_(.{22})(?:_\d+)?$", nodes[part]["name"]).groups()
            storey = part
            while not nodes[storey]["name"].startswith("IfcBuildingStorey"):
                storey = parents[storey]
            storey = nodes[storey]["name"].split("_")[1]
            group = {"Level1": "level_1", "Level2": "level_2", "Roof": "roof"}.get(storey, "ground")

            m = placement(i)
            size = length((m[0][0], m[1][0], m[2][0]))   # units, the same in all directions
            turn = [[m[r][c] / size for c in range(3)] for r in range(3)]
            size *= unit
            at = [m[r][3] * unit for r in range(3)]
            # The engine is left-handed: z turns around. For the turn that is before and after.
            position = (at[0] - MIDDLE[0], at[1] - MIDDLE[1], MIDDLE[2] - at[2])
            turn = [[turn[r][c] * (-1 if (r == 2) != (c == 2) else 1) for c in range(3)] for r in range(3)]

            by_look = {}
            for index, primitive in enumerate(scene["meshes"][node["mesh"]]["primitives"]):
                material = scene["materials"][primitive["material"]]["name"]
                description = describe(kind, name, properties.get(guid, {}), material)
                if description:
                    by_look.setdefault(description, []).append(index)
            for (own, look), indices in by_look.items():
                where = (own, tuple(round(v, 1) for v in position), look)
                if look == "machine" and file_name.startswith("Duplex_E") and any(p[0] == own and length(sub(p[1], position)) < 0.3 for p in placed):
                    # What the electrical file adds: whose it is.
                    twin = min((p for p in placed if p[0] == own), key=lambda p: length(sub(p[1], position)))[3]
                    devices[twin]["family"] = FAMILIES[properties[guid]["Panel"][:6]]
                    continue
                corners, triangles = [], []
                for index in indices:
                    primitive = scene["meshes"][node["mesh"]]["primitives"][index]
                    first = len(corners)
                    corners += [(x * size, y * size, -z * size) for x, y, z in numbers(primitive["attributes"]["POSITION"], "f", 3)]
                    component = scene["accessors"][primitive["indices"]]["componentType"]
                    flat = [v[0] + first for v in numbers(primitive["indices"], {5121: "B", 5123: "H", 5125: "I"}[component], 1)]
                    triangles += [(flat[k], flat[k + 2], flat[k + 1]) for k in range(0, len(flat), 3)]   # and so do the triangles

                if own == "toilet":
                    corners, triangles, rim = opened_toilet([tuple(dot(turn[r], c) for r in range(3)) for c in corners], triangles)
                    corners = [tuple(sum(turn[r][k] * c[r] for r in range(3)) for k in range(3)) for c in corners]   # back again

                counts[own] += 1
                entry = {"name": "%s_%d" % (own, counts[own])}
                placed.add((*where, entry["name"]))
                if own in ("outlet", "light_switch", "light", "breaker_panel") or own in MACHINES or own in PLUGGED:
                    turned = [add(position, tuple(dot(turn[r], c) for r in range(3))) for c in corners]
                    device = {"kind": own, "at": tuple((min(c[i] for c in turned) + max(c[i] for c in turned)) / 2 for i in range(3)),
                              "group": "level_1" if group == "level_1" else "level_2"}
                    about = properties.get(guid, {})
                    unit_name = (about.get("Panel Name") or name if own == "breaker_panel" else about.get("Panel", ""))[:6]
                    if unit_name in FAMILIES:
                        device["family"] = FAMILIES[unit_name]
                    if own in ("outlet", "light_switch", "light"):
                        device["circuit"] = int(about["Circuit Number"])
                    if own == "light":
                        device["watts"] = next(watts for text, watts in LAMP_WATTS.items() if text in name)
                    if own == "breaker_panel":
                        entry["name"] = "breaker_panel_%d" % device["family"]
                    devices[entry["name"]] = device
                pipe = as_pipe(corners, triangles) if own.endswith("_pipe") else None
                if file_name.startswith("Duplex_Plumbing") and look != "pipe_rain":
                    turned = [add(position, tuple(dot(turn[r], c) for r in range(3))) for c in corners]
                    about = {"look": look, "low": [min(c[i] for c in turned) for i in range(3)], "high": [max(c[i] for c in turned) for i in range(3)],
                             "corners": turned, "triangles": triangles}
                    if pipe:
                        about["radius"] = round(pipe[2], 4)
                        about["ends"] = [add(position, tuple(dot(turn[r], add(pipe[0], scaled(pipe[1], half))) for r in range(3)))
                                         for half in (-pipe[3] / 2, pipe[3] / 2)]
                    if own == "toilet":
                        about["rim"] = position[1] + rim
                    water[entry["name"]] = about
                    water_names[guid] = entry["name"]
                rotation = axis_and_degrees(turn)
                if pipe:
                    middle, way, radius, long = pipe
                    position = add(position, tuple(dot(turn[r], middle) for r in range(3)))
                    way = tuple(dot(turn[r], way) for r in range(3))
                    if way[1] < 0:
                        way = scaled(way, -1.0)
                    axis = cross((0, 1, 0), way)
                    rotation = (scaled(axis, 1.0 / length(axis)), math.degrees(math.acos(min(1.0, way[1])))) if length(axis) > 1e-4 else None
                    entry["shape"] = {"cylinder": {"radius": round(radius, 4), "height": round(long, 4)}}
                    counts["= round pipes"] += 1
                else:
                    key = (file_name, node["mesh"], tuple(indices))
                    if key not in mesh_names:
                        if look == "window":
                            corners, triangles = with_holes(corners, triangles, frames.get(guid, []))
                        corners, triangles = simplified(corners, triangles, 0.006 if len(triangles) > 1500 else 0.0002)
                        triangles = facing_out(corners, triangles)
                        same = (tuple(tuple(round(v, 4) for v in c) for c in corners), tuple(triangles))
                        if same not in mesh_names:
                            mesh_names[same] = "%s_%d" % (own, len(meshes))
                            meshes.append((mesh_names[same], corners, triangles))
                        mesh_names[key] = mesh_names[same]
                    entry["shape"] = {"mesh": mesh_names[key]}
                    counts["= triangles shown"] += len(triangles)
                entry["position"] = [round(v, 4) + 0.0 for v in position]
                if rotation:
                    entry["rotation"] = {"axis": [round(v, 5) + 0.0 for v in rotation[0]], "degrees": round(rotation[1], 3)}
                entry["look"] = look
                entry["group"] = group
                if look.startswith("pipe"):   # the file puts joints and the pipes between them on different storeys
                    entry["group"] = "level_2" if position[1] > UPPER_PIPES else "level_1"
                if own in IN_ROOMS or own in MACHINES or own in PLUGGED:
                    room = room_of(entry["position"], rooms)
                    if room:
                        entry["room"] = room
                if look == "door":
                    entry["solid"] = False   # they cannot open, so people walk through them
                objects.append(entry)
    # Not in the file: whoever looks around in the house, in a living room.
    objects.append({"name": "person", "shape": {"cylinder": {"radius": 0.2, "height": 1.7}}, "position": [0.2, 0.9, 7.2], "walk": {}})

    pipes = plumbing(water, [(water_names[a], water_names[b]) for a, b in links if a in water_names and b in water_names])
    circuit, wires = electricity(devices)
    for wire in wires:
        start = wire["path"][0]
        corners, triangles = tube([sub(p, start) for p in wire["path"]], wire["radius"])
        meshes.append((wire["name"], corners, triangles))
        objects.append({"name": wire["name"], "shape": {"mesh": wire["name"]}, "position": [round(v, 4) + 0.0 for v in start],
                        "look": "cable", "group": wire["group"]})
    out = os.path.join(ROOT, "Resources", "Worlds", "duplex")
    with open(out + ".json", "w", encoding="utf-8", newline="\n") as file:
        file.write('{\n  "meshes": "duplex.meshes",\n  "objects": [\n')
        file.write(",\n".join("    " + json.dumps(entry) for entry in objects))
        file.write('\n  ],\n  "plumbing": [\n')
        file.write(",\n".join("    " + json.dumps(part) for part in pipes))
        file.write('\n  ],\n  "circuit": [\n')
        file.write(",\n".join("    " + json.dumps(part) for part in circuit))
        file.write("\n  ]\n}\n")
    # "ZNMESHES", how many, then for each: length of the name, name, corners, triangles, x y z of every corner,
    # three corner numbers of every triangle. All numbers have 4 bytes, little-endian.
    with open(out + ".meshes", "wb") as file:
        file.write(b"ZNMESHES" + struct.pack("<I", len(meshes)))
        for name, corners, triangles in meshes:
            file.write(struct.pack("<I", len(name)) + name.encode() + struct.pack("<II", len(corners), len(triangles)))
            for corner in corners:
                file.write(struct.pack("<3f", *corner))
            for triangle in triangles:
                file.write(struct.pack("<3I", *triangle))
    for name, count in sorted(counts.items()):
        print("%6d %s" % (count, name))
    print("%6d objects, %d meshes with %d triangles" % (len(objects), len(meshes), sum(len(t) for _, _, t in meshes)))
    print("looks:", dict(collections.Counter(o.get("look", "none") for o in objects)))
    print("groups:", dict(collections.Counter(o.get("group", "none") for o in objects)))


main()
