"""Turns every shader of the Mac build into Metal's language, as the build on the Mac does (see CMakeLists.txt).

    python Tools/check_mac_shaders.py

Needs glslang and spirv-cross; those that come with RenderDoc will do. It finds what only the Mac refuses, such as
names that are types there. Whether Apple's compiler takes the result is only known on a Mac.
"""
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = pathlib.Path(__file__).resolve().parent.parent
# Asked for by the scenes, but never drawn with on the Mac: the marks of lights, and what other cameras see
# (ZNSceneDrawer has a shader of its own for that).
WINDOWS_ONLY = {"forward_pbr", "forward_unlit"}
RENDERDOC = r"C:\Program Files\RenderDoc\plugins\spirv"


def find(*names):
    for name in names:
        found = shutil.which(name) or shutil.which(name, path=RENDERDOC)
        if found:
            return found
    sys.exit(f"{names[0]} is not installed")


def main():
    glslang, spirv_cross = find("glslang", "glslangValidator"), find("spirv-cross")
    names = re.search(r"foreach\(name ([^)]*)\)", (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")).group(1).split()
    shaders = ROOT / "Resources" / "Shaders"

    with tempfile.TemporaryDirectory() as folder:
        def convert(job):
            name, kind, entry = job
            spirv = pathlib.Path(folder) / f"{name}.{kind}.spv"
            for command in ([glslang, "-D", "-V", "-S", kind, "-e", entry, "--hlsl-offsets", "-o", spirv, shaders / f"{name}.hlsli"],
                            [spirv_cross, spirv, "--msl", "--msl-version", "20300", "--msl-decoration-binding", "--output", spirv.with_suffix(".metal")]):
                result = subprocess.run(command, capture_output=True, text=True, errors="replace")
                if result.returncode:
                    return f"{name}.{kind}:\n{result.stdout}{result.stderr}"
            return None

        jobs = [(name, kind, entry) for name in names for kind, entry in (("vert", "VS_Main"), ("frag", "PS_Main"))]
        with ThreadPoolExecutor(8) as pool:
            failed = [message for message in pool.map(convert, jobs) if message]

    # A pipeline that asks for a shader the Mac build does not make would only fail when it runs.
    used = set()
    for file in [*(ROOT / "ZN" / "ZNFramework").rglob("*.cpp"), *(ROOT / "ZN" / "ZNFramework").rglob("*.mm"), *(ROOT / "TestApp").rglob("*.cpp")]:
        if "Direct3D12" not in file.parts and "ThirdParty" not in file.parts and not any("Win32" in part for part in file.parts):
            used.update(re.findall(r'L"(\w+)\.hlsli"', file.read_text(encoding="utf-8", errors="replace")))
    missing = sorted(used - set(names) - WINDOWS_ONLY)

    for message in failed:
        print(message)
    if missing:
        print("not in CMakeLists.txt:", ", ".join(missing))
    print(f"{len(jobs) - len(failed)} of {len(jobs)} converted")
    return 1 if failed or missing else 0


if __name__ == "__main__":
    sys.exit(main())
