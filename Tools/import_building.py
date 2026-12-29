"""Turns the drawings of a building (IFC, a file format for buildings) into a world file of ZNEngine.

    python Tools/import_building.py <name> <folder with the .ifc files>

Reads Tools/buildings/<name>.json, writes Resources/Worlds/<name>.json and <name>.meshes, and what it
understood, did not know and had to assume into <folder>/<name>_report.md.

The drawings give the shapes, rooms, storeys, units, what is connected to what, the breaker of every device
and which panel feeds which. The settings only say what drawings do not: see DEFAULTS. Everything in them
that is not set for a building is in the report.

Assimp, which the engine uses anyway, reads the shapes. What a part belongs to (cold water, drain...) is
read from the text of the file here. Needs nothing but Python.
"""
import collections
import functools
import ctypes
import json
import math
import os
import re
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

DEFAULTS = {
    "files": None,            # all in the folder
    "middle": None,           # what becomes x = z = 0. None: of the walls
    "room_names": {},         # better ones
    "room_numbers": False,    # whether rooms are called by their number as well
    "ceilings": {},           # {storey: height that wires lie above}. Others: above the ceilings of that storey
    "person": None,           # where whoever looks around starts. None: in the largest room
    "leave_out": [],          # parts whose name has one of these in it
    "water": {
        "street": {"bar": 3.0, "degrees": 12, "beyond_x": None},   # pipes that end beyond this x lead to the street.
                                                                   # None: the widest open end, and drains that end in the ground
        "heater": {"watts": None, "degrees": 50, "liters": None, "radius": 0.0127, "bends": 10},   # None: as in the drawings
        "heaters": {},        # {name: {cold, hot: the pipes that end beside it, runs: machines it needs}}. Others: the nearest open ends
        # Litres a second at 3 bar, of the cold and of the hot side.
        "taps": {"washbasin": 0.10, "sink": 0.15, "shower": 0.15, "bathtub": 0.25, "fountain": 0.05},
        "cistern": {"liters": 4.5, "fill": 0.15},
        "flush_valve": {"liters": 4.5, "fill": 1.2},   # no tank: as one that is full again at once
        "urinal": {"liters": 2.0, "fill": 0.6},
    },
    "electricity": {
        "panels": {},         # {name in the drawings: shorter one}
        "supply": None,       # "split" (two legs of 120 V, 240 between them) or "wye" (three phases). None: as in the drawings
        "volts": 120,         # of a leg, where the drawings do not say
        "main_amps": None,    # of the main breakers. None: as in the drawings
        "circuit_amps": 20,
        "plugged_in": None,   # W, what is put into an outlet. None: what the drawings reckon with
        "machines": {},       # {kind: [W, A of its breaker]}, over what the drawings say
        "plugged": {},        # {kind: W} at the outlet behind them. For what is not on a circuit in the drawings
    },
    # The pump that pushes the cab up, W; its lamp and doors, W; m/s. For those on no breaker in the drawings: on the largest panel.
    "elevator": {"watts": 15000, "lamp": 200, "speed": 0.5},
}


class Report:
    """What whoever imports a building should look at."""
    def __init__(self):
        self.facts, self.unknown, self.notes = [], collections.Counter(), collections.defaultdict(list)

    def note(self, topic, text):
        if text not in self.notes[topic]:
            self.notes[topic].append(text)

REPORT = Report()


def settings_of(name):
    path = os.path.join(ROOT, "Tools", "buildings", name + ".json")
    with open(path, encoding="utf-8") as file:
        given = json.load(file)

    def merged(defaults, own, where):
        result = dict(defaults)
        for key, value in own.items():
            if key not in defaults and where not in ("water.heaters", "electricity.panels") and not (where == "" and key in ("about", "source")):
                sys.exit("%s: unknown setting '%s%s'" % (path, where and where + ".", key))
            result[key] = merged(defaults[key], value, (where and where + ".") + key) if key in ("water", "electricity", "elevator", "street", "heater", "taps", "cistern", "flush_valve", "urinal") else value
        for key, value in defaults.items():
            if key not in own and where and value not in (None, {}) and not isinstance(value, dict):
                REPORT.note("Assumed, as the settings do not say", "%s.%s = %s" % (where, key, value))
        return result
    result = merged(DEFAULTS, given, "")   # (what is set for elevators is only listed when there is one)
    for part in ("water", "electricity"):   # to list all of their defaults
        if part not in given:
            merged(DEFAULTS[part], {}, part)
    for part in ("street", "heater", "taps", "cistern", "flush_valve", "urinal"):
        if part not in given.get("water", {}):
            merged(DEFAULTS["water"][part], {}, "water." + part)
    return result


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

def convert(source, target):
    """An .ifc file into a .glb file, with Assimp."""
    assimp = ctypes.CDLL(os.path.join(ROOT, "Library", "Bin", "x64", "assimp-vc143-mt.dll"))
    assimp.aiImportFile.restype = ctypes.c_void_p
    assimp.aiImportFile.argtypes = [ctypes.c_char_p, ctypes.c_uint]
    assimp.aiExportScene.argtypes = [ctypes.c_void_p, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_uint]
    assimp.aiGetErrorString.restype = ctypes.c_char_p
    scene = assimp.aiImportFile(source.encode(), 0x8 | 0x2)   # triangles, shared corners
    if not scene:
        sys.exit("%s: %s" % (source, assimp.aiGetErrorString().decode()))
    if assimp.aiExportScene(scene, b"glb2", target.encode(), 0) != 0:
        sys.exit("%s: cannot convert" % source)


def converts(source, target):
    """In a process of its own, as Assimp crashes on some holes in walls. False if it did."""
    done = subprocess.run([sys.executable, "-I", os.path.abspath(__file__), "--convert", source, target], capture_output=True, text=True)
    if done.returncode == 1 and "crash" not in done.stderr and "exception" not in done.stderr:
        sys.exit(done.stderr)
    return done.returncode == 0


def without_bad_holes(path, target):
    """Finds the holes that Assimp cannot cut, and leaves them out. Halves the walls with holes until it has the bad ones."""
    with open(path, encoding="latin-1", newline="") as file:
        text = file.read()
    holes = collections.defaultdict(list)   # {wall: [the lines that cut into it]}
    for line in re.findall(r"^#\d+\s*=\s*IFCRELVOIDSELEMENT\(.*$", text, re.M):
        holes[re.findall(r"#(\d+)", line)[-2]].append(line)
    trial = target + ".part.ifc"

    def works(kept):
        kept = set(kept)
        lines = {line for own in holes.values() for line in own if line not in kept}
        with open(trial, "w", encoding="latin-1", newline="") as file:
            file.write("".join(line for line in text.splitlines(True) if line.rstrip("\r\n") not in lines))
        return converts(trial, target)

    def bad_ones(groups):
        """Of these groups of lines, those that crash even without the others."""
        if works([line for group in groups for line in group]):
            return []
        if len(groups) == 1:
            return groups
        half = len(groups) // 2
        return bad_ones(groups[:half]) + bad_ones(groups[half:])
    if not works([]):
        sys.exit("%s: Assimp cannot read this, even without holes in the walls" % path)
    left_out = []
    for wall in bad_ones([[line.rstrip("\r") for line in own] for own in holes.values()]):
        left_out += [group[0] for group in bad_ones([[line] for line in wall])] or wall
    holes = {wall: [line.rstrip("\r") for line in own] for wall, own in holes.items()}
    if not works([line for own in holes.values() for line in own if line not in left_out]):
        sys.exit("%s: Assimp cannot read this" % path)
    os.remove(trial)
    return len(left_out)


def read_shapes(path):
    """The scene as Assimp sees it, by way of a .glb file. That stays beside the drawings, for the next time."""
    glb, holes = path + ".glb", path + ".glb.holes"
    if not os.path.exists(glb) or os.path.getmtime(glb) < os.path.getmtime(path):
        left_out = 0 if converts(path, glb) else without_bad_holes(path, glb)
        with open(holes, "w") as file:
            file.write(str(left_out))
    with open(holes) as file:
        left_out = int(file.read())
    if left_out:
        REPORT.note("Look at", "%s: %d holes in walls are not cut, Assimp crashes on their shape" % (os.path.basename(path), left_out))
    with open(glb, "rb") as file:
        data = file.read()
    size = struct.unpack_from("<I", data, 12)[0]
    return json.loads(data[20:20 + size]), data[28 + size:]


def unit_of(lines):
    """What one unit is in metres after Assimp has read the file: it knows millimetres, but not feet."""
    for text in lines.values():
        if text.startswith("IFCCONVERSIONBASEDUNIT(") and ".LENGTHUNIT." in text:
            return numbers_in(lines[re.findall(r"#(\d+)", text)[-1]])[0]
    return 1.0


def storeys_of(lines, unit):
    """{name as in the names of parts: (group, height)}, from the bottom up."""
    if any(t.startswith("IFCSIUNIT(") and ".LENGTHUNIT.,.MILLI." in t for t in lines.values()):
        unit = 0.001
    found = []
    for text in lines.values():
        if text.startswith("IFCBUILDINGSTOREY("):
            found.append((numbers_in(text)[-1] * unit, text.split("'")[3]))
    result, floors = {}, 0
    for height, name in sorted(found):
        if height < -0.3:
            group = "ground"
        elif "roof" in name.lower():
            group = "roof"
        else:
            floors += 1
            group = "level_%d" % floors
        result[name.replace(" ", "")] = (group, round(height, 3))
    return result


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


def describe(kind, name, properties, material, leave_out):
    """The name of a part and its look, or None to leave it out. By the names that Revit gives its families."""
    if any(text in name for text in leave_out):
        return None
    system = properties.get("System Name", "") + " " + properties.get("System Classification", "")   # the first is right where they differ
    if kind == "FlowSegment" or kind == "FlowFitting":
        if "PVC" in name or "RoofDrain" in name or "Storm" in properties.get("System Name", ""):
            look = "pipe_rain"
        else:
            look = next((look for text, look in SYSTEMS if text in system), "pipe_other")
        return look[5:] + ("_pipe" if kind == "FlowSegment" else "_joint"), look
    if material.startswith("Glass-Frosted"):
        return "light", "lamp"
    if any(text in name for text in ("TrofferLight", "Downlight", "SurfaceMountedLight", "ExitSign", "LightedSignage", "PendantLight-Linear")):
        shines = "Glass" in material or "LightSource" in material or "Plastic" in material
        own = "sign" if "Sign" in name else "light"
        return (own, "lamp") if shines else (own + "_fitting", "device")
    for text, own, look in [
            ("Receptacle", "outlet", "outlet"), ("LightingSwitches", "light_switch", "switch"), ("Panelboard", "breaker_panel", "panel"),
            ("Switchboard", "breaker_panel", "panel"), ("Elevator", "elevator", "machine"),
            ("PendantLight", "light_fitting", "device"), ("SconceLight", "light_fitting", "device"), ("SmokeDetector", "smoke_detector", "device"),
            ("Thermostat", "thermostat", "device"), ("Telephone", "telephone", "device"), ("FireAlarm", "fire_alarm", "device"),
            ("Refrigerator", "fridge", "appliance"), ("Range", "stove", "appliance"), ("Microwave", "microwave", "appliance"),
            ("CentrifugalFan", "roof_fan", "machine"), ("InlinePump", "pump", "machine"), ("Boiler", "boiler", "machine"),
            ("WaterHeater", "boiler", "machine"), ("Chiller", "chiller", "machine"), ("AirHandlingUnit", "air_handler", "machine"), ("VAVUnit", "air_valve", "device"),
            ("Faucet", "faucet", "chrome"), ("BallValve", "valve", "chrome"), ("Backflow", "valve", "chrome"),
            ("WaterCloset", "toilet", "ceramic"), ("Lavatory", "washbasin", "ceramic"), ("BathTub", "bathtub", "ceramic"),
            ("ShowerStall", "shower", "shower"), ("Sink-", "sink", "steel"), ("Urinal", "urinal", "ceramic"), ("DrinkingFountain", "fountain", "steel"),
            ("ShowerSeat", "shower_seat", "steel"), ("GrabBars", "grab_bar", "steel"), ("TowelDispenser", "towels", "steel"), ("Mirror:", "mirror", "chrome"),
            ("FireExtinguisher", "extinguisher", "device")]:
        if text in name:
            return own, look
    if material.startswith("Glass"):
        if "Table" in name:   # as high as the wood around and below it, so it would only flicker
            return None
        return kind.lower() + "_glass", "glass"
    if kind.startswith("Wall"):
        return "wall", "brick" if ("Exterior" in name or "Foundation" in name) and "Panel" not in name else "wall"
    if "Mullion" in name:
        return "mullion", "beam"
    if kind == "Plate" and "Mtl" in name or "SystemPanel:Solid" in name:
        return "wall_panel", "wall"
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
    REPORT.unknown[kind + ": " + re.sub(r":\d+$", "", name)] += 1
    return kind.lower(), "device"


# ---- Shapes -------------------------------------------------------------------------------------

def without_loose(corners, triangles):
    """Of a wall: without the slanted faces across a hole. Assimp closes a hole that reaches two sides of a wall with one."""
    key = [tuple(round(v * 500) for v in c) for c in corners]
    edges = collections.Counter(frozenset((key[t[k]], key[t[k - 2]])) for t in triangles for k in range(3))
    def beside(point, way):
        """Is there wall, on the face that looks `way`?"""
        for t in triangles:
            a, b, c = (corners[i] for i in t)
            normal = cross(sub(b, a), sub(c, a))
            size = math.hypot(*normal)
            if size < 1e-9 or abs(dot(normal, way)) < 0.999 * size or abs(dot(sub(point, a), way)) > 0.002:
                continue
            sides = [dot(cross(sub(q, p), sub(point, p)), normal) for p, q in ((a, b), (b, c), (c, a))]
            if min(sides) >= 0:
                return True
        return False
    left = []
    for t in triangles:
        loose = False
        for k in range(3):
            a, b, c = corners[t[k]], corners[t[k - 2]], corners[t[k - 1]]
            along = sub(b, a)
            if edges[frozenset((key[t[k]], key[t[k - 2]]))] != 1 or abs(along[1]) < 0.1 or math.hypot(along[0], along[2]) < 0.1:
                continue
            through = min((sub(c, a), sub(c, b)), key=lambda v: math.hypot(*v))
            size = math.hypot(*through)
            if size < 0.02 or abs(dot(through, along)) > 0.01 * size * math.hypot(*along) or abs(through[1]) > 0.01 * size:
                continue
            way = scaled(through, 1 / size)
            aside = cross(way, along)
            aside = scaled(aside, 0.01 / math.hypot(*aside))
            middle = scaled(add(a, b), 0.5)
            loose |= not beside(add(middle, aside), way) and not beside(sub(middle, aside), way)
        if not loose:
            left.append(t)
    return left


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


def moved(corners, turn, position):
    (a, b, c), (d, e, f), (g, h, i) = turn
    px, py, pz = position
    return [(px + (a * x + b * y + c * z), py + (d * x + e * y + f * z), pz + (g * x + h * y + i * z)) for x, y, z in corners]


def crossings(origin, way, corners, triangles):
    """How many of the triangles a ray goes through. Written out, as it runs a hundred million times."""
    count = 0
    ox, oy, oz = origin
    wx, wy, wz = way
    for a, b, c in triangles:
        ax, ay, az = corners[a]
        bx, by, bz = corners[b]
        cx, cy, cz = corners[c]
        bx, by, bz, cx, cy, cz = bx - ax, by - ay, bz - az, cx - ax, cy - ay, cz - az
        px, py, pz = wy * cz - wz * cy, wz * cx - wx * cz, wx * cy - wy * cx
        size = bx * px + by * py + bz * pz
        if -1e-12 < size < 1e-12:
            continue
        sx, sy, sz = ox - ax, oy - ay, oz - az
        u = (sx * px + sy * py + sz * pz) / size
        if u < 0 or u > 1:
            continue
        qx, qy, qz = sy * bz - sz * by, sz * bx - sx * bz, sx * by - sy * bx
        v = (wx * qx + wy * qy + wz * qz) / size
        if v >= 0 and u + v <= 1 and (cx * qx + cy * qy + cz * qz) / size > 1e-5:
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

GAP = 0.025             # m. Pipes that end this close to something are connected to it: some elbows are missing
REACH = 0.6             # m. The same for taps and basins that the drawings leave unconnected
HEATER_REACH = 2.0      # and for heaters
BREAK = 0.35         # m, how far apart two pipes may be that should be one
UNDERGROUND = -0.3      # m, where drains end that lead to a sewer
# Of basins, m: radius of the hole at the bottom, and how far below the rim the one is that keeps them from running over.
BASINS = {"washbasin": (0.016, 0.03), "sink": (0.02, 0.04), "bathtub": (0.02, 0.06)}
TRAP = 0.09             # m of water that stands in a toilet
FLUSHED = ("toilet", "urinal")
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


BASINS_KNOWN = {}

def basin_of(corners, triangles, rim=None):
    """The same for all of the same shape, turned the same way."""
    low = [min(c[i] for c in corners) for i in range(3)]
    key = tuple(tuple(round(c[i] - low[i], 3) for i in range(3)) for c in corners), rim and round(rim - low[1], 3)
    if key not in BASINS_KNOWN:
        BASINS_KNOWN[key] = low, measured_basin(corners, triangles, rim)
    first, found = BASINS_KNOWN[key]
    return found and (tuple(found[0][i] + (low[i] - first[i]) for i in range(3)), found[1])


def measured_basin(corners, triangles, rim=None):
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
    if not cells:
        return None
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
            return None   # not closed all around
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
    """Some toilets are solid and have their lid down. Without the lid, and with a bowl. Also the height of its rim. None for others."""
    def spread(body, i):
        values = [corners[c][i] for t in body for c in t]
        return min(values), max(values)
    bodies = bodies_of(corners, triangles)
    lids = [b for b in bodies if spread(b, 1)[1] - spread(b, 1)[0] < 0.04]
    if len(bodies) != 2 or len(lids) != 1:
        return None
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
        return None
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


def plumbing(parts, links, options):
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
    close = 0
    for a in parts:
        if "ends" in parts[a] and len(near[a]) < 2:
            free = list(parts[a]["ends"])
            for b in near[a]:
                free.remove(min(free, key=lambda end: gap(end, b)))
            for end in free:
                distance, b = min((gap(end, b), b) for b in parts if b != a and b not in near[a] and fits(a, b))
                if distance < GAP:
                    join(a, b)
                    close += 1
    REPORT.note("Assumed", "%d pipes that end within %.0f mm of something are connected to it" % (close, 1000 * GAP))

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
    fixtures = [n for n in parts if kind[n] in options["taps"] or kind[n] in FLUSHED]
    faucets = [n for n in parts if kind[n] == "faucet"]
    def under(faucet):
        spot = middle_of(faucet)
        return min(fixtures, key=lambda n: (kind[n] in FLUSHED, gap(spot, n)))
    fixture_of = {n: under(n) for n in faucets}

    def carries(n, *looks):
        return parts[n]["look"] in ["pipe_" + look for look in looks]
    def apart(a, b):
        return math.hypot(*(max(parts[a]["low"][i] - parts[b]["high"][i], parts[b]["low"][i] - parts[a]["high"][i], 0.0) for i in range(3)))
    def loose(look):
        return [n for n in parts if carries(n, look) and len(near[n]) < 2]

    # Heaters between the pipes that end beside them.
    heaters = {name: dict(own) for name, own in options["heaters"].items()}
    for name in parts:
        if kind[name] == "boiler" and name not in heaters and not options["heaters"]:
            own = {"runs": [name]}
            for look in ("cold", "hot"):
                known = [n for n in near[name] if carries(n, look)]
                found = [(0.0, known[0])] if known else sorted((apart(name, n), n) for n in loose(look))
                if not found or found[0][0] > HEATER_REACH:
                    REPORT.note("Look at", "%s: no pipe with %s water ends beside it, so it heats nothing" % (name, look))
                    break
                own[look] = found[0][1]
                if not known:
                    REPORT.note("Assumed", "%s: its %s water runs through the open end %.1f m away (%s)" % (name, look, *found[0]))
            else:
                heaters[name] = own
    for heater, own in heaters.items():
        for n in [n for n in near[heater] if carries(n, "drain")]:   # only for when it leaks
            near[n].remove(heater)
            near[heater].remove(n)
        join(own["cold"], heater)
        join(heater, own["hot"])
    # Pumps that send unused hot water back stand still here. Water would run through them the wrong way.
    for name in parts:
        looks = {parts[n]["look"] for n in near[name]}
        if (kind[name] == "pump" and looks == {"pipe_hot"}) or (kind[name] == "backflow" and looks == {"pipe_hot", "pipe_cold"}):
            for other in near[name]:
                near[other].remove(name)
            near[name] = []
            REPORT.note("Assumed", "%s is closed: hot water does not circulate" % name)

    # Taps and basins without pipes take the ends of pipes near them.
    lacking = []
    for name in fixtures + faucets:
        has_faucet = name in fixture_of.values()
        needs = ["cold", "hot"] if name in faucets else ["drain"]
        if name in fixtures and not has_faucet and kind[name] != "shower":
            needs += ["cold"] if kind[name] in FLUSHED or kind[name] == "fountain" or "Mop" in parts[name]["name"] else ["cold", "hot"]
        lacking += [(name, look) for look in needs if not any(carries(n, look) for n in near[name])]
    pairs = sorted((apart(name, n), name, look, n) for look in ("cold", "hot", "drain") for n in loose(look) for name, wanted in lacking if wanted == look)
    taken, joined = set(), 0
    for distance, name, look, n in pairs:
        if distance < REACH and n not in taken and (name, look) in lacking:
            join(name, n)
            taken.add(n)
            lacking.remove((name, look))
            joined += 1
    if joined:
        REPORT.note("Assumed", "%d taps and basins that the drawings leave unconnected got the open end of a pipe within %.0f cm" % (joined, 100 * REACH))
    for name, look in lacking:
        REPORT.note("Look at", "%s has no %s pipe" % (parts[name]["called"], look))

    street, beyond = {}, options["street"]["beyond_x"]
    if beyond is not None:
        outside = [n for n, part in parts.items() if "ends" in part and carries(n, "cold", "drain") and min(e[0] for e in part["ends"]) < beyond]
    else:
        open_ends = [n for n in parts if "ends" in parts[n] and len(near[n]) < 2]
        cold = [n for n in open_ends if carries(n, "cold")]
        widest = max((parts[n]["radius"] for n in cold), default=0)
        cold = sorted((n for n in cold if parts[n]["radius"] == widest), key=lambda n: parts[n]["low"][1])[:1]
        drains = [n for n in open_ends if carries(n, "drain") and parts[n]["low"][1] < UNDERGROUND]
        outside = cold + drains
        REPORT.note("Assumed", "water comes from the street through the widest open pipe (%s, %.0f mm)" % (cold[0] if cold else "none", 2000 * widest))
        REPORT.note("Assumed", "%d drains that end in the ground lead to the sewer" % len(drains))

    # Ends that are still open go on to a pipe close by that they are not connected to in any other way.
    def reached_from(name):
        seen, waiting = {name}, [name]
        while waiting:
            for other in near[waiting.pop()]:
                if other not in seen and other not in fixture_of and kind[other] not in ("boiler", *options["taps"], *FLUSHED):
                    seen.add(other)
                    waiting.append(other)
        return seen
    for look in ("cold", "hot"):
        for name in loose(look):
            own = reached_from(name)
            found = min(((apart(name, n), n) for n in parts if n not in own and carries(n, look)), default=(math.inf, None))
            if name not in outside and len(near[name]) == 1 and found[0] < BREAK:
                join(name, found[1])
                REPORT.note("Assumed", "%s goes on in %s, %.0f cm away" % (name, found[1], 100 * found[0]))

    # Pipes that touch another one in the middle, without a joint: that one is cut there.
    pieces = {}   # {piece: the pipe it is of}
    for name in [n for n in parts if "ends" in parts[n] and len(near[n]) > 2]:
        part = parts[name]
        (a, b), long = part["ends"], math.dist(*part["ends"])
        way = scaled(sub(b, a), 1.0 / long)
        def place(other):
            points = parts[other].get("ends") or [middle_of(other)]
            return min((length(sub(sub(p, a), scaled(way, t))), t)
                       for p in points for t in [min(max(dot(sub(p, a), way), 0.0), long)])[1]
        spots = []   # [(how far along, what touches there)]
        for t, other in sorted((place(n), n) for n in near[name]):
            if spots and t - spots[-1][0] < 0.05:
                spots[-1][1].append(other)
            else:
                spots.append((t, [other]))
        for other in near[name]:
            near[other].remove(name)
        near[name] = []
        before, start = None, 0.0
        def piece(t):
            """From the last cut to here."""
            nonlocal before, start
            if t - start > 0.05:
                own = name if name not in pieces else "%s/%d" % (name, len(pieces))
                pieces[own] = name
                ends = [add(a, scaled(way, v)) for v in (start, t)]
                parts[own] = dict(part, ends=ends, low=[min(p) - part["radius"] for p in zip(*ends)], high=[max(p) + part["radius"] for p in zip(*ends)])
                near.setdefault(own, [])
                if before:
                    join(before, own)
                before = own
            start = t
        for t, others in spots:
            piece(t)
            if len(others) == 1 and (t < 0.05 or t > long - 0.05) and not (before is None and len(spots) == 1):
                if before:
                    join(before, others[0])
                    continue
            cut = "%s/joint_%d" % (name, len(pieces))
            pieces[cut] = name
            at = add(a, scaled(way, t))
            parts[cut] = {"look": part["look"], "name": part["name"], "called": part["called"], "low": list(at), "high": list(at)}
            near[cut] = []
            if before:
                join(before, cut)
            for other in others:
                join(cut, other)
            before = cut
        piece(long)

    # Where pipes end: at taps, fixtures and the street.
    result, ends, basins = [], {}, {}
    for fixture in fixtures:
        if kind[fixture] not in BASINS and kind[fixture] != "toilet":
            continue
        toilet = kind[fixture] == "toilet"
        corners, triangles = parts[fixture]["corners"], parts[fixture]["triangles"]
        found = basin_of(corners, triangles, parts[fixture].get("rim"))
        if not found or toilet and found[1][-1]["height"] < TRAP + 0.05:
            REPORT.note("Look at", "%s: its shape holds no water, which runs straight into the drain" % re.sub(r":\d+$", "", parts[fixture]["name"]))
            continue
        basins[fixture] = deepest, rings = found
        about = {"trap": TRAP} if toilet else {"control": fixture + "_plug", "outlet": BASINS[kind[fixture]][0],
                                               "overflow": round((rings[-1]["height"] / 0.96) - BASINS[kind[fixture]][1], 4)}
        result.append({"name": fixture + "_basin", "basin": dict(about, rings=rings), "from": fixture + "_basin", "to": fixture,
                       "position": [round(v, 4) for v in deepest]})
    for faucet in faucets:
        fixture = fixture_of[faucet]
        for pipe in list(near[faucet]):
            water = parts[pipe]["look"][5:]
            name = fixture + "_" + water
            if any(p["name"] == name for p in result):   # two pipes of the same kind: one is enough
                near[faucet].remove(pipe)
                near[pipe].remove(faucet)
                continue
            ends[pipe, faucet] = name + "_tap"
            tap = {"control": name, "flow": options["taps"][kind[fixture]]}
            middle = middle_of(fixture)
            if kind[fixture] == "shower":   # onto the middle of its floor
                floor = [h for h in heights_at(middle[0], middle[2], parts[fixture]["corners"], parts[fixture]["triangles"]) if h < 0.5 * (parts[fixture]["low"][1] + middle[1])]
                tap["spray"] = [round(middle[0], 4), round(max(floor), 4), round(middle[2], 4)]
            elif fixture in basins:
                middle = basins[fixture][0]
            spout = spout_of(parts[faucet]["corners"], (middle[0], middle[2]), kind[fixture] == "shower")
            result.append({"name": name, "tap": tap, "from": name + "_tap", "to": fixture + "_basin" if fixture in basins else fixture,
                           "position": [round(v, 4) for v in spout]})
    for fixture in fixtures:
        for pipe in near[fixture]:
            drain = parts[pipe]["look"] == "pipe_drain"
            flushed = kind[fixture] in FLUSHED
            water = parts[pipe]["look"][5:]
            ends[pipe, fixture] = fixture if drain else fixture + "_cistern" if flushed else "%s_%s_tap" % (fixture, water)
            if drain or any(p["name"] in (fixture, fixture + "_" + water) for p in result):
                continue
            x, y, z = middle_of(fixture)
            to = fixture + "_basin" if fixture in basins else fixture
            if flushed:
                tank = options["urinal" if kind[fixture] == "urinal" else "flush_valve" if "FlushValve" in parts[fixture]["name"] else "cistern"]
                result.append({"name": fixture, "cistern": dict(tank, control=fixture), "from": fixture + "_cistern", "to": to,
                               "position": [round(x, 4), round(parts[fixture]["high"][1], 4), round(z, 4)]})
            else:   # its tap is not in the drawings
                over = basins[fixture][0] if fixture in basins else (x, y, z)
                name = "%s_%s" % (fixture, water)
                result.append({"name": name, "tap": {"control": name, "flow": options["taps"][kind[fixture]]}, "from": name + "_tap", "to": to,
                               "position": [round(over[0], 4), round(parts[fixture]["high"][1] + 0.05, 4), round(over[2], 4)]})
    for name in outside:
        part = parts[name]
        number = sum(1 for n in street if parts[n]["look"] == part["look"]) + 1
        street[name] = ("main_%d" if part["look"] == "pipe_cold" else "sewer_%d") % number
        if part["look"] == "pipe_cold":
            result.append({"name": street[name], "main": {"bar": options["street"]["bar"], "degrees": options["street"]["degrees"]}, "to": street[name] + "_street"})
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
        return len(alive[n]) > 2 or len(widths) > 1 or n in heaters

    def follow(start, first):
        """The parts from a stop up to the next one."""
        way, last = [first], start
        while way[-1] not in stops and not branches(way[-1]):
            onward = [n for n in alive[way[-1]] if n != last]
            if not onward:
                return way, None   # the street
            last = way[-1]
            if onward[0] in way or len(onward) > 1:
                REPORT.note("Look at", "%s: cannot follow the water from here: %s" % (last, onward))
                return way, None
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
            if stop in heaters:
                return stop + ("_cold" if beside == heaters[stop]["cold"] else "_hot")
            return ends[beside, stop] if stop in stops else stop
        points = [corner(start)] if start and start not in stops and start not in heaters else []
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
        if end and end not in stops and end not in heaters:
            points.append(corner(end))
        points = [p for i, p in enumerate(points) if i == 0 or math.dist(p, points[i - 1]) > 0.0005]
        looks = [parts[n]["look"] for n in way or [end]]
        look = next((look for look in ("pipe_drain", "pipe_cold", "pipe_hot") if look in looks), "pipe_hot")
        radius = next((width(n) for n in way if width(n)), None) or next((width(o) for n in (start, end) if n in alive for o in alive[n] if width(o)), None) \
            or min(high - low for low, high in zip(parts[(way or [end])[0]]["low"], parts[(way or [end])[0]]["high"])) / 2   # only joints
        number = {"pipe_drain": "waste", "pipe_hot": "hot", "pipe_cold": "cold"}[look]
        counts[number] += 1
        a, b = point_name(start, first), point_name(end, way[-1] if way else start)
        result.append({"name": "%s_%d" % (number, counts[number]),
                       "drain" if look == "pipe_drain" else "pipe": {"radius": round(radius, 4), "bends": sum(1 for n in way if "joint" in n)},
                       "from": a, "to": b, "path": [[round(v, 4) for v in p] for p in points], "look": look, "objects": list(dict.fromkeys(pieces.get(n, n) for n in way))})
    for heater, own in heaters.items():
        path = [next((p["path"][0 if p["from"] == side else -1] for p in result if "path" in p and side in (p["from"], p["to"])), None)
                for side in (heater + "_cold", heater + "_hot")]
        if None in path:
            REPORT.note("Look at", "%s: no water comes to it" % heater)
            continue
        about = {key: value for key, value in options["heater"].items()}
        for key in ("watts", "liters"):
            if about[key] is None:
                about[key] = parts[heater].get(key) or {"watts": 28000, "liters": 2.0}[key]
        if about["liters"] >= 20:
            about["keeps"] = True   # a tank, always warm
        result.append({"name": heater, "heater": dict(about, control=heater + "_off", runs=own["runs"]),
                       "from": heater + "_cold", "to": heater + "_hot", "path": path})
    return connected(result)


def connected(parts):
    """Only what water can get to, and away from."""
    before = {p["name"]: p for p in parts}
    while True:
        def spread(reached, kinds):
            more = True
            while more:
                more = False
                for p in parts:
                    if kinds & set(p) and (p["from"] in reached) != (p["to"] in reached):
                        reached |= {p["from"], p["to"]}
                        more = True
            return reached
        wet = spread({p["to"] for p in parts if "main" in p}, {"pipe", "heater"})
        away = spread({p["from"] for p in parts if "sewer" in p}, {"drain"})
        basins = {p["from"] for p in parts if "basin" in p and p["to"] in away}
        filled = {p["to"] for p in parts if ("tap" in p or "cistern" in p) and p["from"] in wet}
        def stays(p):
            if "main" in p:
                return True
            if "sewer" in p:
                return any(q.get("to") == p["from"] or q.get("from") == p["from"] for q in parts if "drain" in q)
            if "pipe" in p or "heater" in p:
                return p["from"] in wet
            if "drain" in p:
                return p["from"] in away
            if "basin" in p:
                return p["from"] in basins and p["from"] in filled
            return p["from"] in wet and (p["to"] in away or p["to"] in basins)
        kept = [p for p in parts if stays(p)]
        uses = collections.Counter(point for p in kept for point in (p.get("from"), p.get("to")) if point)
        kept = [p for p in kept if not ({"pipe", "heater", "drain"} & set(p) and 1 in (uses[p["from"]], uses[p["to"]]))]
        if len(kept) == len(parts):
            break
        parts = kept
    names = {p["name"] for p in parts}
    for name, p in before.items():
        if name not in names and ("tap" in p or "cistern" in p):
            REPORT.note("Look at", "%s does not work: %s" % (name, "no water gets to it" if p["from"] not in wet else "its water cannot get away"))
    REPORT.facts.append("Water: %d taps and flushes, %d basins, %d pieces of pipe, %d ways to the sewer, %d heaters" % (
        sum("tap" in p or "cistern" in p for p in parts), sum("basin" in p for p in parts), sum("pipe" in p or "drain" in p for p in parts),
        sum("sewer" in p for p in parts), sum("heater" in p for p in parts)))
    return parts


# ---- Rooms --------------------------------------------------------------------------------------

def read_rooms(lines, middle_of_all, names, numbers):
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
                raise ValueError("turned")
            else:
                total = add(total, next(points(other)))
        return total

    rooms = []
    for number, text in lines.items():
        if not text.startswith("IFCSPACE("):
            continue
        _, placement, shape = re.findall(r"#(\d+)", re.sub(r"'[^']*'", "", text))   # names may have a # as well
        name = text.split("'")[-2].capitalize()
        name = names.get(name, name) + (" " + text.split("'")[3] if numbers else "")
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
        rooms.append((name, min(c[2] for c in corners), [(c[0] - middle_of_all[0], middle_of_all[2] + c[1]) for c in corners]))
    return rooms


def room_of(position, rooms, high):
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
    far, name = min(((away(corners), name) for name, floor, corners in rooms if floor - 0.3 < y < floor + high), default=(1.0, None))
    return name if far < 0.4 else None


# ---- Electricity --------------------------------------------------------------------------------

# Drawings say which breaker (circuit number) of which panel every outlet, light and switch is on, but draw no
# wires. Those are laid here: along the ceilings, and down to each device.
STREET_OHMS = 0.02
OHMS = {20: 0.0052, 30: 0.0033, 40: 0.0021, 60: 0.0013, 100: 0.0008, 150: 0.00041, 225: 0.00021, 400: 0.00008, 800: 0.00004}   # per m of copper, by what the wire is made for
SIZES = [20, 30, 40, 50, 60, 80, 100, 125, 150, 175, 200, 225, 250, 300, 350, 400, 450, 500, 600, 700, 800, 1000, 1200, 1600, 2000]   # of breakers, A
WIRE, SERVICE = 0.011, 0.02                    # m, how thick they are shown (radius)
SAME_ROOM = 12.0                               # m, how far a switch may be from its light in another room
PER_SQUARE_FOOT = 10.7639                      # Revit writes V and VA times this


def electric_data(about):
    """(V, poles, VA) of a device, or None."""
    found = re.search(r"(\d+) V/(\d)-(\d+) VA", about.get("Electrical Data", ""))
    if found:
        return tuple(int(v) for v in found.groups())
    try:
        return tuple(round(float(v) / k) for v, k in ((about["Voltage"], PER_SQUARE_FOOT), (about.get("Number of Poles") or about["Poles"], 1), (about["Apparent Load"], PER_SQUARE_FOOT)))
    except (KeyError, ValueError):
        return None


def breaker_for(amps):
    return next((size for size in SIZES if size >= 1.25 * amps), SIZES[-1])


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


def around_shaft(path, shaft, aside):
    """The same path, but along the outside of an elevator shaft ((x, z), (x, z), height of its top) instead of through it."""
    (x0, z0), (x1, z1), top = shaft
    x0, z0, x1, z1 = x0 - aside, z0 - aside, x1 + aside, z1 + aside
    enters = leaves = None
    for i, (a, b) in enumerate(zip(path, path[1:])):
        if min(a[1], b[1]) > top:
            continue
        low, high = 0.0, 1.0   # the part of this piece that is in it
        for start, end, first, last in ((a[0], b[0], x0, x1), (a[2], b[2], z0, z1)):
            way = end - start
            if abs(way) < 1e-9:
                if not first < start < last:
                    high = -1.0
                continue
            t = sorted(((first - start) / way, (last - start) / way))
            low, high = max(low, t[0]), min(high, t[1])
        if high - low < 1e-9:
            continue
        at = lambda t: add(a, scaled(sub(b, a), t))
        enters = enters or (i, at(low))
        leaves = (i, at(high))
    if not enters:
        return path
    # Along the edge, the shorter way around.
    wide, deep = x1 - x0, z1 - z0
    def edge(p):
        return min((abs(p[2] - z0), p[0] - x0), (abs(p[0] - x1), wide + p[2] - z0), (abs(p[2] - z1), wide + deep + x1 - p[0]), (abs(p[0] - x0), 2 * wide + deep + z1 - p[2]))[1]
    (first, a), (last, b) = enters, leaves
    whole, start, end = 2 * (wide + deep), edge(a), edge(b)
    ahead = (end - start) % whole
    marks = [(0.0, (x0, z0)), (wide, (x1, z0)), (wide + deep, (x1, z1)), (2 * wide + deep, (x0, z1))]
    if ahead <= whole / 2:
        turns = sorted(((m - start) % whole, c) for m, c in marks if (m - start) % whole < ahead)
    else:
        turns = sorted(((start - m) % whole, c) for m, c in marks if (start - m) % whole < whole - ahead)
    return [*path[:first + 1], a, *((x, a[1], z) for _, (x, z) in turns), (b[0], a[1], b[2]), b, *path[last + 1:]]


def electricity(devices, panels, ceilings, options, shafts):
    """(circuit, wires) for the world file. `devices`: {name: {kind, at, group, room, panel, circuits, watts, volts}},
    `panels`: {name: {at, group, parent, volts, amps}}. Wires are {name, path, radius, group}."""
    circuit, wires = [], []
    neutral_of = {}

    def between(name, kind, values, start, end):
        circuit.append({"name": name, kind: values, "from": start, "to": end})
    def wire(name, path, amps, start, end, group, shown=True):
        """Both the way there and back: twice the resistance."""
        for shaft in shafts:
            path = around_shaft(path, shaft, 0.012 * (len(wires) % 12))
        points, path = path, []
        for p in points:
            if path and math.dist(p, path[-1]) < 0.004:
                continue
            if len(path) > 1 and length(cross(sub(path[-1], path[-2]), sub(p, path[-1]))) < 1e-7:   # straight on
                path.pop()
            path.append(p)
        far = sum(math.dist(a, b) for a, b in zip(path, path[1:]))
        ohms = OHMS[min((size for size in OHMS if size >= amps), default=max(OHMS))]
        between(name, "wire", {"ohms": round(2 * ohms * far, 5), "amps": amps}, start, end)
        if shown:
            wires.append({"name": name, "path": path, "radius": SERVICE if amps >= 100 else WIRE, "group": group})
    def ceiling(device):
        return ceilings.get(device["group"], device["at"][1] + 0.3)
    def across(a, b):
        """From one spot above a ceiling to another: up or down first, then along the walls."""
        level = (a[0], b[1], a[2])
        return [a, level, (a[0], b[1], b[2]), b]

    # What stands at an outlet uses the one behind it.
    outlets = [n for n, d in devices.items() if d["kind"] == "outlet"]
    for name, device in list(devices.items()):
        if device["kind"] in options["plugged"] or "panel" not in device and device["kind"] in options["machines"]:
            if not outlets:
                del devices[name]
                continue
            device["outlet"] = min(outlets, key=lambda n: math.dist(devices[n]["at"], device["at"]))
            device["panel"] = devices[device["outlet"]]["panel"]
    waits = [n for n, d in devices.items() if d.get("panel") not in panels or not (d.get("circuits") or d["kind"] in options["plugged"] or d["kind"] in options["machines"])]
    kinds = collections.Counter(devices[n]["kind"] for n in waits)
    for kind, count in sorted(kinds.items()):
        REPORT.note("Look at", "%d x %s: on no breaker in the drawings, so without electricity" % (count, kind))
    for n in waits:
        del devices[n]

    # Panels hang on each other. Those that hang on nothing get their electricity from the street.
    order = []
    def visit(label, above=()):
        parent = panels[label]["parent"]
        if label in order:
            return
        if parent in panels and parent not in above:
            visit(parent, (*above, label))
        order.append(label)
    roots = [l for l in panels if panels[l]["parent"] not in panels]
    fed = {panels[l]["parent"] for l in panels} & set(panels)
    for label in sorted(roots):
        others = [r for r in roots if r in fed and r != label and panels[r]["volts"] == panels[label]["volts"]]
        if label not in fed and others:
            panels[label]["parent"] = max(others, key=lambda r: panels[r]["amps"])
            REPORT.note("Assumed", "panel %s hangs on %s: the drawings do not say" % (label, panels[label]["parent"]))
    for label in sorted(panels):
        visit(label)
    roots = [l for l in order if panels[l]["parent"] not in panels]

    unswitched = lonely = guessed = 0
    for label in order:
        panel, own = panels[label], {n: d for n, d in devices.items() if d["panel"] == label}
        parent = panel["parent"] if panel["parent"] in panels else None
        neutral = neutral_of[label] = neutral_of[parent] if parent else "neutral_" + label
        split = panel["split"]
        legs, volts, main_amps = "ab" if split else "abc", panel["volts"], panel["amps"]
        at = panel["at"]
        out = math.copysign(1.0, at[2])
        for i, leg in enumerate(legs):
            street, meter, bus = ("%s_%s_%s" % (n, label, leg) for n in ("street", "meter", "bus"))
            x, y, z = at[0] + (-0.05 if i == 0 else 0.05 if i == 1 else 0.0), at[1] - 0.6, at[2]
            if parent:
                above = panels[parent]
                a, b = ((p["at"][0] + (i - 1) * 0.05, ceiling(p) + 0.18, p["at"][2]) for p in (above, panel))
                wire("feeder_%s_%s" % (label, leg), [add(above["at"], ((i - 1) * 0.05, 0, 0)), *across(a, b), add(at, ((i - 1) * 0.05, 0, 0))],
                     main_amps, "bus_%s_%s" % (parent, leg), meter, panel["group"])
            else:
                ends = (neutral, street) if leg == "a" or not split else (street, neutral)   # the legs of a split one push in turn: 240 V between them
                between("power_%s_%s" % (label, leg), "source", {"volts": volts, "ohms": min(STREET_OHMS, round(2.0 / main_amps, 5))}, *ends)
                low = panel["floor"] + 0.25
                wire("service_%s_%s" % (label, leg), [(x, low, z + out * 3.0), (x, low, z), (x, y, z)], main_amps, street, meter, panel["group"])
            between("main_breaker_%s_%s" % (label, leg), "breaker", {"control": "main_breaker_%s_off" % label, "amps": main_amps}, meter, bus)

        given = [n for kind in options["machines"] for n, d in own.items() if d["kind"] == kind]
        numbers = sorted({d["circuits"][0] for n, d in own.items() if "circuits" in d and n not in given})
        rows = numbers + given
        for row, number in enumerate(rows):
            start = add(at, ((row - (len(rows) - 1) / 2) * 0.032, 0.6, 0))
            over = 0.026 * (row % 6)   # above the wires of the others
            def top(device, shift=0.0):
                x, _, z = device["at"]
                return (x + shift, ceiling(device) + over, z + shift)
            root = (start[0], ceiling(panel) + over, start[2])

            if number in given:   # between the two legs
                watts, amps = options["machines"][own[number]["kind"]]
                off = number + "_breaker_off"
                between(number + "_breaker", "breaker", {"control": off, "amps": amps}, "bus_%s_a" % label, number + "_feed")
                between(number + "_breaker_b", "breaker", {"control": off, "amps": amps}, "bus_%s_b" % label, number + "_back")
                wire(number + "_wire", [start, *across(root, top(own[number])), own[number]["at"]], amps, number + "_feed", number + "_in", own[number]["group"])
                between(number + "_switch", "switch", {"control": number}, number + "_in", number + "_on")
                between(number, "load", {"volts": 2 * volts, "watts": watts}, number + "_on", number + "_back")
                continue

            name_of_circuit = "%s_%d" % (label, number)
            leg_of = lambda n: legs[(n - 1) // 2 % len(legs)]   # as breakers sit in a panel: two on one leg, two on the next
            members = {n: d for n, d in own.items() if d.get("circuits", [None])[0] == number and n not in given}

            # A machine on more than one leg: the same on each of them. (Their sum is right, but between two
            # legs of three phases a little less current would do.)
            machines = [n for n, d in members.items() if d["kind"] not in ("outlet", "light", "sign", "light_switch")]
            for name in machines:
                device = members.pop(name)
                circuits = device["circuits"] if len(device["circuits"]) == device["poles"] else [number + 2 * k for k in range(device["poles"])]
                amps = breaker_for(device["watts"] / len(circuits) / volts)
                off = "breaker_%s_off" % name_of_circuit
                for k, n in enumerate(circuits):
                    tail = "" if k == 0 else "_" + legs[k]
                    between("breaker_" + name_of_circuit + tail, "breaker", {"control": off, "amps": amps}, "bus_%s_%s" % (label, leg_of(n)), name + "_feed" + tail)
                    wire(name + "_wire" + tail, [start, *across(root, top(device)), device["at"]], amps, name + "_feed" + tail, name + "_in" + tail, device["group"], shown=k == 0)
                    between(name + "_switch" + tail, "switch", {"control": name}, name + "_in" + tail, name + "_on" + tail)
                    between(name + tail, "load", {"volts": volts, "watts": round(device["watts"] / len(circuits))}, name + "_on" + tail, neutral)
            if not members:
                continue
            between("breaker_" + name_of_circuit, "breaker", {"control": "breaker_%s_off" % name_of_circuit, "amps": options["circuit_amps"]},
                    "bus_%s_%s" % (label, leg_of(number)), "circuit_" + name_of_circuit)

            # Which switch works which light is not in the drawings: the nearest one in the same room, on the same breaker.
            switches = [n for n, d in members.items() if d["kind"] == "light_switch"]
            lights = collections.defaultdict(list)
            waiting = [n for n, d in members.items() if d["kind"] == "outlet"]
            for n, d in members.items():
                if d["kind"] in ("light", "sign"):
                    near = [s for s in switches if members[s]["room"] == d["room"] and d["room"]] \
                        or [s for s in switches if members[s]["group"] == d["group"] and math.dist(members[s]["at"], d["at"]) < SAME_ROOM]
                    if near:
                        lights[min(near, key=lambda s: math.dist(members[s]["at"], d["at"]))].append(n)
                        guessed += len(switches) > 1
                    else:
                        waiting.append(n)
                        unswitched += 1
            waiting += [s for s in switches if lights[s]]
            lonely += sum(1 for s in switches if not lights[s])
            waiting = [n for n in members if n in set(waiting)]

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
                wire("wire_%s_%d" % (name_of_circuit, count), path, options["circuit_amps"], start_point, end_point, group)
            for index, (name, before) in enumerate(comes_from.items()):
                device = own[name]
                shift = (index % 5 - 2) * 0.024   # not inside the others of this circuit
                a, b = tops[before], tops[name]
                path = [a, *(add(p, (shift, 0, shift)) for p in across(a, b)), b]
                if before is None:
                    path = [start, *path]
                from_point = "circuit_" + name_of_circuit if before is None else before + ("_box" if leads_to[before] else "_in")
                if leads_to[name]:
                    lay(path, from_point, name + "_box", device["group"])
                    lay([b, device["at"]], name + "_box", name + "_in", device["group"])
                else:
                    lay([*path, device["at"]], from_point, name + "_in", device["group"])
                if device["kind"] == "outlet":
                    between(name + "_plug", "switch", {"control": name}, name + "_in", name + "_on")
                    between(name, "load", {"volts": volts, "watts": options["plugged_in"] or device["watts"] or 180}, name + "_on", neutral)
                    for other, d in own.items():
                        if d.get("outlet") == name and d["kind"] in options["plugged"]:
                            between(other + "_plug", "switch", {"control": other}, name + "_in", other + "_on")
                            between(other, "load", {"volts": volts, "watts": options["plugged"][d["kind"]]}, other + "_on", neutral)
                elif device["kind"] == "light_switch":
                    group = list(lights[name])
                    light = min(group, key=lambda n: math.dist(own[n]["at"], device["at"]))
                    between(name, "switch", {"control": light if len(group) == 1 else name + "_lights"}, name + "_in", name + "_out")
                    aside = add(device["at"], (0.024, 0, 0.024))
                    above = top(own[light])
                    lay([aside, *across(top(device, 0.024), above), own[light]["at"]], name + "_out", light + "_in", own[light]["group"])
                    between(light, "load", {"volts": volts, "watts": own[light]["watts"]}, light + "_in", neutral)
                    done = [light]
                    while len(done) < len(group):   # on to the next one
                        _, a, b = min((math.dist(own[a]["at"], own[b]["at"]), a, b) for a in done for b in group if b not in done)
                        done.append(b)
                        lay([own[a]["at"], *across(top(own[a]), top(own[b])), own[b]["at"]], a + "_in", b + "_in", own[b]["group"])
                        between(b, "load", {"volts": volts, "watts": own[b]["watts"]}, b + "_in", neutral)
                else:   # a light that nothing turns off
                    between(name, "load", {"volts": volts, "watts": device["watts"]}, name + "_in", neutral)
    if guessed:
        REPORT.note("Assumed", "%d lights are worked by the nearest switch in their room that is on the same breaker" % guessed)
    if unswitched:
        REPORT.note("Look at", "%d lights have no switch near them on their breaker, so they are always on" % unswitched)
    if lonely:
        REPORT.note("Look at", "%d switches have no light near them on their breaker, and do nothing" % lonely)

    # A panel, or one leg of it, that nothing hangs on.
    empty = set()
    while True:
        uses = collections.Counter(point for p in circuit for point in (p["from"], p["to"]))
        loose = {p["name"] for p in circuit if 1 in (uses[p["from"]], uses[p["to"]])}
        if not loose:
            break
        empty |= loose
        circuit = [p for p in circuit if p["name"] not in loose]
    wires = [w for w in wires if w["name"] not in empty]
    for label in order:
        if not any(p["name"].startswith("main_breaker_%s_" % label) for p in circuit):
            REPORT.note("Look at", "panel %s: nothing hangs on it" % label)
    used = collections.Counter(next(k for k in p if k not in ("name", "from", "to")) for p in circuit)
    if circuit:
        REPORT.facts.append("Electricity: %d panels, of which %d on the street; %d loads, %d switches, %d breakers, %d wires with %.0f m" % (
            len(panels), len(roots), used["load"], used["switch"], used["breaker"], len(wires), sum(math.dist(a, b) for w in wires for a, b in zip(w["path"], w["path"][1:]))))
    return circuit, wires


def files_in(folder, names):
    """[(name, "building" / "water" / "electricity", lines)]. Machines are in more than one file: this order decides which one shows them."""
    found = []
    for name in names or sorted(n for n in os.listdir(folder) if n.lower().endswith(".ifc")):
        lines = read_lines(os.path.join(folder, name))
        kinds = {text[:text.index("(")] for text in lines.values()}
        if kinds & {"IFCWALL", "IFCWALLSTANDARDCASE"}:
            role = "building"
        elif "IFCRELCONNECTSPORTS" in kinds:
            role = "water"
        else:
            role = "electricity"
        found.append((name, role, lines))
    order = ["building", "water", "electricity"]
    for role in order:
        if role not in [r for _, r, _ in found]:
            REPORT.note("Look at", "no drawing of the %s" % role)
    return found if names else sorted(found, key=lambda f: order.index(f[1]))


def flat_size(corners):
    return abs(sum(ax * bz - bx * az for (ax, az), (bx, bz) in zip(corners, corners[1:] + corners[:1]))) / 2


def plate(outline, top, thick=0.1):
    """A flat piece of floor. `outline` has x and z, in either direction."""
    around = [p for p, before in zip(outline, outline[-1:] + outline[:-1]) if math.dist(p, before) > 1e-3]
    if len(around) < 3:
        return [], []
    turn = lambda a, b, c: (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
    if sum(ax * bz - bx * az for (ax, az), (bx, bz) in zip(around, around[1:] + around[:1])) < 0.0:
        around.reverse()
    left, flat = list(range(len(around))), []   # cut off one corner after the other
    while len(left) > 3:
        for i in range(len(left)):
            a, b, c = left[i - 1], left[i], left[(i + 1) % len(left)]
            wide = turn(around[a], around[b], around[c])
            if wide < -1e-9 or wide > 1e-9 and any(all(turn(around[u], around[v], around[n]) >= -1e-9 for u, v in ((a, b), (b, c), (c, a)))
                                                   for n in left if n not in (a, b, c)):
                continue
            if wide > 1e-9:
                flat.append((a, b, c))
            del left[i]
            break
        else:
            return [], []
    flat.append(tuple(left))
    n = len(around)
    corners = [(x, y, z) for y in (top, top - thick) for x, z in around]
    sides = [t for i in range(n) for t in ((i, (i + 1) % n, n + i), ((i + 1) % n, n + (i + 1) % n, n + i))]
    return corners, facing_out(corners, flat + [(n + c, n + b, n + a) for a, b, c in flat] + sides)


def block(low, high):
    """(position, corners, triangles) of a box, its origin in the middle."""
    middle = [(a + b) / 2 for a, b in zip(low, high)]
    half = [(b - a) / 2 for a, b in zip(low, high)]
    corners = [tuple(h * (1 if i >> k & 1 else -1) for k, h in enumerate(half)) for i in range(8)]
    faces = [(0, 1, 3, 2), (4, 5, 7, 6), (0, 1, 5, 4), (2, 3, 7, 6), (0, 2, 6, 4), (1, 3, 7, 5)]
    return tuple(middle), corners, facing_out(corners, [t for a, b, c, d in faces for t in ((a, b, c), (a, c, d))])


def elevator_of(name, corners, triangles, floors, walls, rooms):
    """What the drawings show as one piece, taken apart so that it can move: (entry for the world file, objects, ways to
    the electricity). The objects are {name, look, group, at, corners, triangles} or, for the piston, a cylinder.
    None when it does not look like a cab with a door between rails."""
    bodies = []
    for triangles_of in bodies_of(corners, triangles):
        used = sorted({i for t in triangles_of for i in t})
        bodies.append(([min(corners[i][k] for i in used) for k in range(3)], [max(corners[i][k] for i in used) for k in range(3)], triangles_of))
    size = lambda b: [h - l for l, h in zip(b[0], b[1])]
    cabs = [b for b in bodies if min(size(b)[0], size(b)[2]) > 0.8 and 1.9 < size(b)[1] < 3.5]
    if len(cabs) != 1:
        return None
    cab = cabs[0]
    middle = [(l + h) / 2 for l, h in zip(cab[0], cab[1])]
    levels = sorted(set(round(y, 4) for y in heights_at(middle[0] + 0.011, middle[2] + 0.007, corners, cab[2])))   # below and above its floor, below and above its ceiling
    panels = [b for b in bodies if b is not cab and size(b)[1] > 1.8 and min(size(b)[0], size(b)[2]) < 0.12 and max(size(b)[0], size(b)[2]) > 0.6]
    if len(levels) < 3 or len(panels) != 1:
        return None
    floor, ceiling = levels[1], levels[2]
    door = panels[0]
    pistons = [b for b in bodies if b is not cab and b is not door and b[1][1] < floor + 0.01 and size(b)[1] > 1.0]
    rails = [b for b in bodies if b not in (cab, door) and b not in pistons and size(b)[1] > 1.5 * size(cab)[1]]
    shoes = [b for b in bodies if b not in (cab, door) and b not in pistons and b not in rails]
    low, high = min(b[0][1] for b in rails or [cab]), max(b[1][1] for b in rails or [cab])
    stops = sorted((height, group) for group, height in floors.items() if low - 0.3 < height and height + cab[1][1] - floor < high + 0.3)
    if len(stops) < 2:
        return None

    # `a` runs along the door, `d` through it, `out` is where it leads.
    d = 0 if size(door)[0] < size(door)[2] else 2
    a = 2 - d
    out = 1 if door[0][d] + door[1][d] > 2 * middle[d] else -1
    start, end = door[0][a], door[1][a]
    near, far = sorted((door[0][d], door[1][d]), key=lambda v: v * out)
    between = (start + end) / 2
    tall = door[1][1] - door[0][1]
    lowest, objects = stops[0][0], []
    down = floor - lowest   # the drawings show it anywhere

    def boxed(own, look, group, along, up, deep):
        low, high = [0.0] * 3, [0.0] * 3
        low[a], high[a] = along
        low[1], high[1] = up
        low[d], high[d] = sorted(deep)
        at, own_corners, own_triangles = block(low, high)
        objects.append({"name": name + own, "look": look, "group": group, "at": at, "corners": own_corners, "triangles": own_triangles})
        return name + own
    def piece(own, look, group, parts, shift):
        """As in the drawings."""
        at = (middle[0], parts[0][0][1], middle[2])
        flat = [t for b in parts for t in b[2]]
        used = {i: k for k, i in enumerate(sorted({i for t in flat for i in t}))}
        own_corners, own_triangles = simplified([sub(corners[i], at) for i in used], [tuple(used[i] for i in t) for t in flat], 0.0002)
        objects.append({"name": name + own, "look": look, "group": group, "at": sub(at, (0, shift, 0)), "corners": own_corners, "triangles": facing_out(own_corners, own_triangles)})
        return name + own
    def slides(way):
        slide = [0.0, 0.0, 0.0]
        slide[a] = round(way * (end - start) / 2, 4)
        return slide

    group = stops[0][1]
    in_cab = [piece("", "steel", group, [cab, *shoes], down)]
    pit = min([b[0][1] for b in pistons] + [lowest - 1.0])
    if pistons:   # long enough to reach the last storey: it comes out of a hole that is as deep
        radius = (pistons[0][1][0] - pistons[0][0][0]) / 2
        top = lowest - (floor - levels[0])
        long = stops[-1][0] - pit
        objects.append({"name": name + "_piston", "look": "chrome", "group": group, "radius": round(radius, 4), "height": round(long, 4),
                        "at": ((pistons[0][0][0] + pistons[0][1][0]) / 2, top - long / 2, (pistons[0][0][2] + pistons[0][1][2]) / 2)})
        in_cab.append(name + "_piston")
    if rails:
        piece("_rails", "beam", group, rails, 0.0)
    boxed("_pit", "concrete", group, (cab[0][a] - 0.1, cab[1][a] + 0.1), (pit - 0.1, pit), (cab[0][d] - 0.1, cab[1][d] + 0.1))

    # The outer face of the wall that the door is in.
    faces = [w[1][d] if out > 0 else w[0][d] for w in walls if w[0][1] < lowest + 1.0 < w[1][1] and w[0][a] < start - 0.1 and w[1][a] > end + 0.1
             and w[1][d] - w[0][d] < 0.5 and 0.0 < (w[1][d] if out > 0 else w[0][d]) * out - far * out < 0.6]
    face = min(faces, key=lambda v: v * out) if faces else far + out * 0.15
    thick = 0.023   # m, of a door
    doors, buttons = [], []
    for side, (left, right) in (("left", (start, between)), ("right", (between, end))):
        doors.append({"object": boxed("_door_" + side, "steel", group, (left, right), (lowest, lowest + tall), (near, near + out * thick)), "slide": slides(-1 if side == "left" else 1)})
    for number, (height, own_group) in enumerate(stops, 1):
        for side, (left, right) in (("left", (start - 0.02, between)), ("right", (between, end + 0.02))):   # behind the wall, and a little larger than the hole in it
            doors.append({"object": boxed("_landing_%d_%s" % (number, side), "steel", own_group, (left, right), (height, height + tall + 0.12), (far - out * 0.01, far - out * 0.01 + out * thick)),
                          "slide": slides(-1 if side == "left" else 1), "stop": number})
        boxed("_sill_%d" % number, "beam", own_group, (start, end), (height - 0.1, height), (near + out * 0.03, face))
        buttons.append({"object": boxed("_button_%d" % number, "button", own_group, (end + 0.15, end + 0.25), (height + 1.05, height + 1.15), (face, face + out * 0.02)), "stop": number})
    # Inside, beside the door: one above the other.
    inner = near - out * 0.04
    across = min(end + 0.22, (end + cab[1][a]) / 2)
    for step in range(1, 12):   # where the wall around the door begins
        probe = [0.0, floor + 1.2, 0.0]
        probe[a], probe[d] = across, near - out * 0.4
        way = [0.0, 0.0, 0.0]
        way[d] = out * 0.01 * step * 4
        if crossings(probe, tuple(way), corners, cab[2]) != crossings(add(probe, way), tuple(way), corners, cab[2]):
            inner = max((probe[d] + way[d] * k / 40 for k in range(41)
                         if crossings(add(probe, scaled(way, k / 40)), tuple(way), corners, cab[2]) == crossings(probe, tuple(way), corners, cab[2])), key=lambda v: v * out)
            break
    for number in range(1, len(stops) + 1):
        up = lowest + 0.95 + 0.14 * number
        own = boxed("_inside_%d" % number, "button", group, (across - 0.045, across + 0.045), (up - 0.045, up + 0.045), (inner - out * 0.02, inner))
        in_cab.append(own)
        buttons.append({"object": own, "stop": number})
    lamp = boxed("_lamp", "lamp", group, (middle[a] - 0.5, middle[a] + 0.5), (ceiling - down - 0.03, ceiling - down), (middle[d] - 0.3, middle[d] + 0.3))
    in_cab.append(lamp)

    # The pump stands in a room of its own, if there is one.
    own_rooms = [(max(p[0] for p in outline) + min(p[0] for p in outline), max(p[1] for p in outline) + min(p[1] for p in outline), height)
                 for room, height, outline in rooms if re.match(r"(Elev\w*\.? *(equip|mach)|Machine room)", room, re.I)]
    if own_rooms:
        x, z, height = min(own_rooms, key=lambda r: math.dist((r[0] / 2, r[1] / 2), (middle[0], middle[2])))
        x, z = x / 2, z / 2
        half = (0.45, 0.3)
    else:
        x, z, height, half = cab[0][0] + 0.25, cab[0][2] + 0.25, pit, (0.2, 0.2)
        REPORT.note("Assumed", "the pump of %s stands below it: there is no room for its machines" % name)
    at, own_corners, own_triangles = block((x - half[0], height, z - half[1]), (x + half[0], height + 1.0 if own_rooms else height + 0.6, z + half[1]))
    objects.append({"name": name + "_pump", "look": "machine", "group": group, "at": at, "corners": own_corners, "triangles": own_triangles})

    entry = {"name": name, "stops": [round(height - lowest, 4) for height, _ in stops], "cab": in_cab, "doors": doors, "buttons": buttons, "pump": name + "_pump", "supply": lamp}
    box = [0.0] * 3   # beside the door, where the cable to the cab begins
    box[a], box[1], box[d] = end + 0.2, lowest + 2.3, face
    around = 0.3      # m, from the cab to behind the walls
    return entry, objects, {"pump": at, "lamp": tuple(box), "shaft": ((cab[0][0] - around, cab[0][2] - around), (cab[1][0] + around, cab[1][2] + around)),
                            "top": stops[-1][0] + cab[1][1] - floor + 0.5}, group


def missing_floors(floors, laid, rooms, doors, shafts):
    """[(storey, corners, triangles)] below the rooms of storeys that have no floor in the drawings."""
    found = []
    for group, height in floors.items():
        own = [(name, corners) for name, floor, corners in rooms if abs(floor - height) < 0.5]
        size = sum(flat_size(corners) for _, corners in own)
        if not own or laid[group] > 0.3 * size:
            continue
        lowest = height == min(floors.values())
        corners, triangles = [], []
        def lay(outline, top):
            more, faces = plate(outline, top)
            triangles.extend(tuple(i + len(corners) for i in t) for t in faces)
            corners.extend(more)
        left = [name for name, _ in own if not lowest and re.match("Stair|Elevator|Shaft|Roof", name) or shafts and re.match("Elevator|Shaft", name)]
        for name, outline in own:
            if name not in left:
                lay(outline, height)
        # Rooms end at their walls: a little more below the doors. Slightly lower, where it lies in a room too.
        for low, high in doors:
            if abs(low[1] - height) < 0.5:
                x0, x1, z0, z1 = low[0] - 0.15, high[0] + 0.15, low[2] - 0.15, high[2] + 0.15
                lay([(x0, z0), (x1, z0), (x1, z1), (x0, z1)], height - 0.002)
        found.append((group, corners, triangles))
        REPORT.note("Assumed", "a floor for %s, %.0f m2, from the outlines of its %d rooms: the drawings have none%s"
                    % (group, size, len(own), ". Left open: " + ", ".join(sorted(left)) if left else ""))
    return found


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    building, folder = sys.argv[1:]
    options = settings_of(building)
    electric = options["electricity"]
    objects, meshes, mesh_names, counts = [], [], {}, collections.Counter()
    devices, panels = {}, {}   # that use electricity: what is known of them, by name
    water, water_names, links = {}, {}, []   # of the plumbing file: what is known of its parts, by name, and their names by id
    placed = set()   # machines are in more than one file
    rooms, floors, covers, named, high = [], {}, collections.defaultdict(list), {}, 2.9
    lifts, elevators, shafts, wall_boxes = [], [], [], []
    laid, doors = collections.Counter(), []   # m2 of floor on each storey; the space every door takes
    middle_of_all = options["middle"]
    in_rooms = {"outlet", "light", "sign", "light_switch", "thermostat", "toilet", "urinal", "fountain", "washbasin", "sink", "bathtub", "shower", *electric["machines"], *electric["plugged"]}

    def panel_name(text):
        if not text:
            return None
        return next((short for name, short in electric["panels"].items() if text.startswith(name)), None) or re.sub(r"\W", "", text).lower()

    for file_name, role, lines in files_in(folder, options["files"]):
        scene, data = read_shapes(os.path.join(folder, file_name))
        unit = unit_of(lines)
        storeys = storeys_of(lines, unit)
        properties, frames = read_properties(lines), read_frames(lines)
        nodes = scene["nodes"]
        parents = {child: i for i, node in enumerate(nodes) for child in node.get("children", [])}
        placements = {}

        def placement(i):
            if i not in placements:
                m = nodes[i].get("matrix", [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1])
                m = [[m[c * 4 + r] for c in range(4)] for r in range(4)]
                placements[i] = multiply(placement(parents[i]), m) if i in parents else m
            return placements[i]

        if middle_of_all is None:
            walls = [placement(i) for i, node in enumerate(nodes) if node["name"].startswith("IfcWall")] or [placement(0)]
            middle_of_all = [round((min(m[r][3] for m in walls) + max(m[r][3] for m in walls)) * unit / 2, 1) if r != 1 else 0.0 for r in range(3)]
            REPORT.facts.append("Its middle is at %s of the drawings" % middle_of_all)
        if not floors:
            floors = {group: height for group, height in storeys.values() if group.startswith("level")}
            heights = sorted(floors.values()) + [h for g, h in storeys.values() if g == "roof"][:1]
            high = min((round(b - a - 0.2, 3) for a, b in zip(heights, heights[1:])), default=2.9)
            REPORT.facts.append("Storeys: " + ", ".join("%s at %.2f m" % (name, height) for name, (_, height) in storeys.items()))
        if role == "water":
            links = read_links(lines)
        if role == "building":
            try:
                rooms = read_rooms(lines, middle_of_all, options["room_names"], options["room_numbers"])
            except ValueError:
                REPORT.note("Look at", "rooms are placed in a way that is not understood, so there are none")
            REPORT.facts.append("%d rooms" % len(rooms))
        REPORT.facts.append("%s: %s, one unit is %g m" % (file_name, role, 0.001 if any(t.startswith("IFCSIUNIT(") and ".LENGTHUNIT.,.MILLI." in t for t in lines.values()) else unit))

        @functools.lru_cache(maxsize=None)
        def numbers(index, form, width):
            accessor = scene["accessors"][index]
            view = scene["bufferViews"][accessor["bufferView"]]
            start = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
            step = view.get("byteStride", struct.calcsize(form) * width)
            if step == struct.calcsize(form) * width:
                return list(struct.iter_unpack("<%d%s" % (width, form), data[start:start + step * accessor["count"]]))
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
            group = storeys.get(nodes[storey]["name"].split("_")[1], ("ground", 0))[0]

            m = placement(i)
            size = length((m[0][0], m[1][0], m[2][0]))   # units, the same in all directions
            turn = [[m[r][c] / size for c in range(3)] for r in range(3)]
            size *= unit
            at = [m[r][3] * unit for r in range(3)]
            # The engine is left-handed: z turns around. For the turn that is before and after.
            position = (at[0] - middle_of_all[0], at[1] - middle_of_all[1], middle_of_all[2] - at[2])
            turn = [[turn[r][c] * (-1 if (r == 2) != (c == 2) else 1) for c in range(3)] for r in range(3)]

            by_look = {}
            for index, primitive in enumerate(scene["meshes"][node["mesh"]]["primitives"]):
                material = scene["materials"][primitive["material"]]["name"]
                description = describe(kind, name, properties.get(guid, {}), material, options["leave_out"])
                if description:
                    by_look.setdefault(description, []).append(index)
            for (own, look), indices in by_look.items():
                where = (own, tuple(round(v, 1) for v in position), look)
                about = properties.get(guid, {})
                feeds = {}   # what the drawings say about its electricity
                if panel_name(about.get("Panel")):
                    feeds["panel"] = panel_name(about["Panel"])
                    circuits = [int(n) for n in re.findall(r"\d+", about.get("Circuit Number", ""))]
                    if circuits:
                        feeds["circuits"] = circuits
                if electric_data(about):
                    feeds["volts"], feeds["poles"], feeds["watts"] = electric_data(about)
                if look == "machine" and role == "electricity" and any(p[0] == own and length(sub(p[1], position)) < 0.3 for p in placed):
                    # What the electrical file adds: whose it is.
                    twin = min((p for p in placed if p[0] == own), key=lambda p: length(sub(p[1], position)))[3]
                    devices[twin].update(feeds)
                    continue
                corners, triangles = [], []
                for index in indices:
                    primitive = scene["meshes"][node["mesh"]]["primitives"][index]
                    first = len(corners)
                    corners += [(x * size, y * size, -z * size) for x, y, z in numbers(primitive["attributes"]["POSITION"], "f", 3)]
                    component = scene["accessors"][primitive["indices"]]["componentType"]
                    flat = [v[0] + first for v in numbers(primitive["indices"], {5121: "B", 5123: "H", 5125: "I"}[component], 1)]
                    triangles += [(flat[k], flat[k + 2], flat[k + 1]) for k in range(0, len(flat), 3)]   # and so do the triangles

                if own == "elevator":   # for later, when all of the walls are known
                    turned = moved(corners, turn, position)
                    span = [min(v) for v in zip(*turned)], [max(v) for v in zip(*turned)]
                    if any(all(abs(span[0][k] + span[1][k] - o[0][k] - o[1][k]) < 1.0 for k in (0, 2)) for *_, o in lifts):
                        REPORT.note("Look at", "%s shows an elevator that another file has as well: left out" % file_name)
                        continue
                    counts[own] += 1
                    lifts.append(("elevator_%d" % counts[own], turned, triangles, feeds, span))
                    continue
                opened = opened_toilet([tuple(dot(turn[r], c) for r in range(3)) for c in corners], triangles) if own == "toilet" else None
                if opened:
                    corners, triangles, rim = opened
                    corners = [tuple(sum(turn[r][k] * c[r] for r in range(3)) for k in range(3)) for c in corners]   # back again

                counts[own] += 1
                entry = {"name": "%s_%d" % (own, counts[own])}
                placed.add((*where, entry["name"]))
                if (guid, own) in named and own in ("light", "sign"):   # in several pieces: they shine together, but only one uses electricity
                    counts["= lights in pieces"] += 1
                named[guid, own] = entry["name"]
                if own in ("outlet", "light_switch", "light", "sign", "breaker_panel") or look == "machine" or own in electric["machines"] or own in electric["plugged"]:
                    turned = moved(corners, turn, position)
                    device = {"kind": own, "at": tuple((min(c[i] for c in turned) + max(c[i] for c in turned)) / 2 for i in range(3)),
                              "group": group if group in floors else max(floors, key=floors.get), **feeds}
                    device["room"] = room_of(device["at"], rooms, high)
                    if own == "breaker_panel":
                        label = panel_name(about.get("Panel Name") or name)
                        entry["name"] = "breaker_panel_" + label
                        volts = [int(v) for v in re.findall(r"\d+", about.get("Distribution System", ""))]
                        if electric["main_amps"]:
                            amps = electric["main_amps"]
                        elif "Mains" in about:
                            amps, known = float(about["Mains"]), float(about.get("Total Connected Current", 0))
                            wanted = breaker_for(known)
                            if amps * 1.2 < known:
                                REPORT.note("Assumed", "panel %s: a main breaker of %d A. The drawings say %d A, but that %d A hang on it" % (label, wanted, amps, round(known)))
                                amps = wanted
                        else:
                            amps = 100
                            REPORT.note("Assumed", "panel %s: a main breaker of %d A" % (label, amps))
                        panels[label] = {"at": device["at"], "group": device["group"], "floor": floors[device["group"]], "parent": panel_name(about.get("Supply From")),
                                         "volts": min(volts) if volts and electric["supply"] != "split" else electric["volts"], "amps": int(amps),
                                         "split": electric["supply"] == "split" or not volts and electric["supply"] is None}
                    else:
                        devices[entry["name"]] = device
                pipe = as_pipe(corners, triangles) if own.endswith("_pipe") else None
                if role == "water" and look != "pipe_rain":
                    turned = moved(corners, turn, position)
                    about = {"look": look, "name": name, "called": entry["name"], "low": [min(v) for v in zip(*turned)], "high": [max(v) for v in zip(*turned)],
                             "corners": turned, "triangles": triangles}
                    if pipe:
                        about["radius"] = round(pipe[2], 4)
                        about["ends"] = [add(position, tuple(dot(turn[r], add(pipe[0], scaled(pipe[1], half))) for r in range(3)))
                                         for half in (-pipe[3] / 2, pipe[3] / 2)]
                    if opened:
                        about["rim"] = position[1] + rim
                    if re.search(r":(\d+)L\b", name):
                        about["liters"] = int(re.search(r":(\d+)L\b", name).group(1))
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
                        if own == "wall":
                            triangles = without_loose(moved(corners, turn, position), triangles)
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
                    entry["group"] = max((g for g in floors if position[1] > floors[g] - 0.45), key=floors.get, default="level_1")
                if look == "door" or look in ("floor", "concrete"):
                    turned = moved(corners, turn, position)
                    if look == "door":
                        doors.append(([min(v) for v in zip(*turned)], [max(v) for v in zip(*turned)]))
                    else:   # seen from above; every plate has a side below as well
                        size = sum(abs(cross(sub(turned[b], turned[a]), sub(turned[c], turned[a]))[1]) for a, b, c in triangles) / 4
                        for storey in floors:
                            if min(c[1] for c in turned) - 0.5 < floors[storey] < max(c[1] for c in turned) + 0.5:
                                laid[storey] += size
                if own == "wall":
                    turned = moved(corners, turn, position)
                    wall_boxes.append(([min(v) for v in zip(*turned)], [max(v) for v in zip(*turned)]))
                if own == "covering":
                    covers[group].append(max(position[1] + dot(turn[1], c) for c in corners))
                if own in in_rooms or look == "machine":
                    room = room_of(entry["position"], rooms, high)
                    if room:
                        entry["room"] = room
                if look == "door":
                    entry["solid"] = False   # they cannot open, so people walk through them
                objects.append(entry)
    for name, corners, triangles, feeds, span in lifts:
        found = elevator_of(name, corners, triangles, floors, wall_boxes, rooms)
        if not found:
            REPORT.note("Look at", "%s does not look like a cab with a door between rails: it does not move" % name)
            at = tuple(span[0])
            meshes.append((name, [sub(c, at) for c in corners], facing_out(corners, triangles)))
            objects.append({"name": name, "shape": {"mesh": name}, "position": [round(v, 4) + 0.0 for v in at], "look": "machine", "group": min(floors, key=floors.get)})
            continue
        entry, parts, ways, group = found
        entry["speed"] = options["elevator"]["speed"]
        for part in parts:
            if "radius" in part:
                shape = {"cylinder": {"radius": part["radius"], "height": part["height"]}}
            else:
                meshes.append((part["name"], part["corners"], part["triangles"]))
                shape = {"mesh": part["name"]}
            objects.append({"name": part["name"], "shape": shape, "position": [round(v, 4) + 0.0 for v in part["at"]], "look": part["look"], "group": part["group"]})
            room = room_of(part["at"], rooms, high)
            if room and part["look"] in ("machine", "lamp"):
                objects[-1]["room"] = room
        REPORT.note("Assumed", "%s: doors on every storey, buttons, a lamp and a pump of %g kW; %g m/s" % (name, options["elevator"]["watts"] / 1000, entry["speed"]))
        if panels:
            label = feeds.get("panel") if feeds.get("panel") in panels else max(panels, key=lambda p: (panels[p]["amps"], p))
            poles = 2 if panels[label]["split"] else 3
            taken = max([0] + [n for d in devices.values() if d.get("panel") == label for n in d.get("circuits", [])])
            first = taken + 1 + taken % 2
            device = {"group": group, "room": None, "panel": label, "volts": panels[label]["volts"]}
            devices[name + "_pump"] = {**device, "kind": "elevator", "at": ways["pump"], "poles": poles, "watts": feeds.get("watts") or options["elevator"]["watts"],
                                       "circuits": feeds.get("circuits") or [first + 2 * k for k in range(poles)]}
            devices[name + "_lamp"] = {**device, "kind": "light", "at": ways["lamp"], "watts": options["elevator"]["lamp"], "circuits": [first + 2 * poles]}
            if "circuits" not in feeds:
                REPORT.note("Assumed", "%s hangs on panel %s: it is on no breaker in the drawings" % (name, label))
        else:
            del entry["pump"], entry["supply"]
        REPORT.facts.append("%s: %d storeys, %s m apart" % (name, len(entry["stops"]), ", ".join("%.2f" % (b - a) for a, b in zip(entry["stops"], entry["stops"][1:]))))
        elevators.append(entry)
        shafts.append((*ways["shaft"], ways["top"]))
    for group, corners, triangles in missing_floors(floors, laid, rooms, doors, bool(elevators)):
        meshes.append(("floor_of_" + group, corners, triangles))
        objects.append({"name": "floor_of_" + group, "shape": {"mesh": "floor_of_" + group}, "position": [0.0, 0.0, 0.0], "look": "floor", "group": group})
    # Not in the drawings: whoever looks around in the building.
    start = options["person"]
    if not start:
        inside = [(flat_size(corners), floor, corners) for _, floor, corners in rooms if abs(floor - min(floors.values())) < 0.5]
        if inside:
            _, floor, corners = max(inside)
            start = [round(sum(c[0] for c in corners) / len(corners), 1), round(floor + 0.9, 2), round(sum(c[1] for c in corners) / len(corners), 1)]
        else:
            start = [0.0, round(min(floors.values()) + 0.9, 2), 0.0]
        REPORT.note("Assumed", "whoever looks around starts at %s, in the largest room" % start)
    objects.append({"name": "person", "shape": {"cylinder": {"radius": 0.2, "height": 1.7}}, "position": start, "walk": {}})

    for name, about in water.items():
        if name in devices and "circuits" in devices[name]:
            about["watts"] = devices[name].get("watts")
    pipes = plumbing(water, [(water_names[a], water_names[b]) for a, b in links if a in water_names and b in water_names], options["water"])
    # Pipes lie above the ceilings too, so what lies above them is as good a guess as any.
    ceilings = {**{group: round(sorted(tops)[len(tops) // 2] + 0.05, 2) for group, tops in covers.items()}, **options["ceilings"]}
    circuit, wires = electricity(devices, panels, ceilings, electric, shafts)
    for wire in wires:
        start = wire["path"][0]
        corners, triangles = tube([sub(p, start) for p in wire["path"]], wire["radius"])
        meshes.append((wire["name"], corners, triangles))
        objects.append({"name": wire["name"], "shape": {"mesh": wire["name"]}, "position": [round(v, 4) + 0.0 for v in start],
                        "look": "cable", "group": wire["group"]})
    out = os.path.join(ROOT, "Resources", "Worlds", building)
    with open(out + ".json", "w", encoding="utf-8", newline="\n") as file:
        file.write('{\n  "meshes": "%s.meshes",\n  "objects": [\n' % building)
        file.write(",\n".join("    " + json.dumps(entry) for entry in objects))
        file.write('\n  ],\n  "plumbing": [\n')
        file.write(",\n".join("    " + json.dumps(part) for part in pipes))
        file.write('\n  ],\n  "circuit": [\n')
        file.write(",\n".join("    " + json.dumps(part) for part in circuit))
        if elevators:
            file.write('\n  ],\n  "elevators": [\n')
            file.write(",\n".join("    " + json.dumps(entry) for entry in elevators))
        if rooms:
            heights = dict(storeys.values())
            file.write('\n  ],\n  "rooms": [\n')
            file.write(",\n".join("    " + json.dumps({"name": name, "group": min(heights, key=lambda g: abs(heights[g] - floor)), "floor": round(floor, 3) + 0.0,
                                                     "outline": [[round(x, 3) + 0.0, round(z, 3) + 0.0] for x, z in corners]}) for name, floor, corners in rooms))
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
    REPORT.facts.append("%d objects, %d meshes with %d triangles" % (len(objects), len(meshes), sum(len(t) for _, _, t in meshes)))
    text = ["# %s" % options.get("about", building), "", "## In the drawings", ""] + ["- " + fact for fact in REPORT.facts]
    text += ["", "| Part | |", "|---|---|"] + ["| %s | %d |" % (name.replace("_", " "), count) for name, count in sorted(counts.items()) if name[0] != "="]
    for topic in ("Look at", "Assumed", "Assumed, as the settings do not say"):
        if REPORT.notes[topic]:
            text += ["", "## " + topic, ""] + ["- " + note for note in REPORT.notes[topic]]
    if REPORT.unknown:
        text += ["", "## Not known, shown as plain things", ""] + ["- %d x %s" % (count, name) for name, count in REPORT.unknown.most_common()]
    with open(os.path.join(folder, building + "_report.md"), "w", encoding="utf-8", newline="\n") as file:
        file.write("\n".join(text) + "\n")
    print("\n".join(text))


if len(sys.argv) == 4 and sys.argv[1] == "--convert":
    convert(*sys.argv[2:])
else:
    main()
