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
            ("ShowerStall", "shower", "ceramic"), ("Sink-Island", "sink", "steel")]:
        if text in name:
            return own, look
    if material.startswith("Glass"):
        return ("table" if "Table" in name else kind.lower()) + "_glass", "glass"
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
# Litres a second at 3 bar, of the cold and of the hot side.
TAPS = {"washbasin": 0.10, "sink": 0.15, "shower": 0.15, "bathtub": 0.25}
CISTERN = {"liters": 6.0, "fill": 0.15}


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
        return water[0] == water[1] or parts[b]["look"] == "chrome" or (parts[a]["look"] == "pipe_drain" and parts[b]["look"] == "ceramic")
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
    result, ends = [], {}
    for faucet in faucets:
        fixture = under(faucet)
        low, high = parts[faucet]["low"], parts[faucet]["high"]
        for pipe in near[faucet]:
            water = parts[pipe]["look"][5:]
            name = fixture + "_" + water
            ends[pipe, faucet] = name
            result.append({"name": name, "tap": {"control": name, "flow": TAPS[kind[fixture]]}, "from": name + "_tap", "to": fixture,
                           "position": [round((low[0] + high[0]) / 2, 4), round(high[1], 4), round((low[2] + high[2]) / 2, 4)]})
            ends[pipe, faucet] = name + "_tap"
    for fixture in fixtures:
        for pipe in near[fixture]:
            drain = parts[pipe]["look"] == "pipe_drain"
            ends[pipe, fixture] = fixture if drain else fixture + "_cistern"
            if not drain:
                x, y, z = middle_of(fixture)
                result.append({"name": fixture, "cistern": dict(CISTERN, control=fixture), "from": fixture + "_cistern", "to": fixture,
                               "position": [round(x, 4), round(parts[fixture]["high"][1], 4), round(z, 4)]})
    street = {}
    for name, part in parts.items():
        if "ends" in part and part["look"] in ("pipe_cold", "pipe_drain") and min(e[0] for e in part["ends"]) < OUTSIDE:
            number = sum(1 for n in street if parts[n]["look"] == part["look"]) + 1
            street[name] = ("main_%d" if part["look"] == "pipe_cold" else "sewer_%d") % number
            if part["look"] == "pipe_cold":
                result.append({"name": street[name], "main": {"bar": STREET_BAR}, "to": street[name] + "_street"})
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
            return ends[beside, stop] if stop in stops else stop
        points = [corner(start)] if start and start not in stops else []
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
        if end and end not in stops:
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
    return result


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    objects, meshes, mesh_names, counts = [], [], {}, collections.Counter()
    water, water_names, links = {}, {}, []   # of the plumbing file: what is known of its parts, by name, and their names by id
    placed = set()   # machines are in more than one file
    for file_name, unit in FILES:
        path = os.path.join(sys.argv[1], file_name)
        scene, data = read_shapes(path)
        lines = read_lines(path)
        properties, frames = read_properties(lines), read_frames(lines)
        if file_name.startswith("Duplex_Plumbing"):
            links = read_links(lines)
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
                    continue
                placed.add(where)
                corners, triangles = [], []
                for index in indices:
                    primitive = scene["meshes"][node["mesh"]]["primitives"][index]
                    first = len(corners)
                    corners += [(x * size, y * size, -z * size) for x, y, z in numbers(primitive["attributes"]["POSITION"], "f", 3)]
                    component = scene["accessors"][primitive["indices"]]["componentType"]
                    flat = [v[0] + first for v in numbers(primitive["indices"], {5121: "B", 5123: "H", 5125: "I"}[component], 1)]
                    triangles += [(flat[k], flat[k + 2], flat[k + 1]) for k in range(0, len(flat), 3)]   # and so do the triangles

                counts[own] += 1
                entry = {"name": "%s_%d" % (own, counts[own])}
                pipe = as_pipe(corners, triangles) if own.endswith("_pipe") else None
                if file_name.startswith("Duplex_Plumbing") and look != "pipe_rain":
                    turned = [add(position, tuple(dot(turn[r], c) for r in range(3))) for c in corners]
                    about = {"look": look, "low": [min(c[i] for c in turned) for i in range(3)], "high": [max(c[i] for c in turned) for i in range(3)]}
                    if pipe:
                        about["radius"] = round(pipe[2], 4)
                        about["ends"] = [add(position, tuple(dot(turn[r], add(pipe[0], scaled(pipe[1], half))) for r in range(3)))
                                         for half in (-pipe[3] / 2, pipe[3] / 2)]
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
                objects.append(entry)

    pipes = plumbing(water, [(water_names[a], water_names[b]) for a, b in links if a in water_names and b in water_names])
    out = os.path.join(ROOT, "Resources", "Worlds", "duplex")
    with open(out + ".json", "w", encoding="utf-8", newline="\n") as file:
        file.write('{\n  "meshes": "duplex.meshes",\n  "objects": [\n')
        file.write(",\n".join("    " + json.dumps(entry) for entry in objects))
        file.write('\n  ],\n  "plumbing": [\n')
        file.write(",\n".join("    " + json.dumps(part) for part in pipes))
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
    print("looks:", dict(collections.Counter(o["look"] for o in objects)))
    print("groups:", dict(collections.Counter(o["group"] for o in objects)))


main()
