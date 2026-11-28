#!/usr/bin/env python3
"""Build and run the REAL game headlessly against a software raylib shim.

Every src/*.cpp compiles unchanged against the real raylib 5.5 headers; only
the library behind them is swapped for tools/headless/raylib_shim.cpp (CPU
textures, stb_truetype glyphs, software rasteriser, scripted input, PNG
capture). The game's own main() runs — this is a runtime test, not a link
check.

    python3 tools/headless/run.py                     # smoke scenario
    python3 tools/headless/run.py --sanitize          # +ASan/UBSan
    python3 tools/headless/run.py --scenario smoke --out docs/screenshots/headless

Exit code 0 = the scenario's checks all passed and the process exited cleanly.
"""
from __future__ import annotations

import argparse
import os
import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from link_check import get_raylib_headers  # noqa: E402

BUILD = ROOT / "build" / "headless"


def run(cmd: list[str], **kw) -> subprocess.CompletedProcess:
    return subprocess.run(cmd, capture_output=True, text=True, **kw)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--scenario", default="smoke")
    ap.add_argument("--out", default="docs/screenshots/headless")
    ap.add_argument("--sanitize", action="store_true", help="build with ASan+UBSan")
    ap.add_argument("--raylib-include", default=os.environ.get("RAYLIB_INCLUDE"))
    ap.add_argument("--skip-build", action="store_true")
    args = ap.parse_args()

    inc = get_raylib_headers(args.raylib_include)
    if inc is None or not (inc / "raylib.h").exists():
        print("run.py: raylib headers unavailable (need network once)", file=sys.stderr)
        return 2

    objdir = BUILD / ("obj-san" if args.sanitize else "obj")
    objdir.mkdir(parents=True, exist_ok=True)
    binpath = BUILD / ("game_headless_san" if args.sanitize else "game_headless")

    if not args.skip_build:
        flags = ["-std=c++17", "-O1", "-g", f"-I{ROOT/'src'}", f"-I{inc}"]
        if args.sanitize:
            flags += ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"]
        objs = []
        procs = []
        for cpp in sorted((ROOT / "src").glob("*.cpp")):
            o = objdir / (cpp.stem + ".o")
            extra = ["-Dmain=game_main"] if cpp.name == "main.cpp" else []
            cmd = ["g++"] + flags + extra + ["-c", str(cpp), "-o", str(o)]
            procs.append((cpp, subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)))
            objs.append(str(o))
        failed = False
        for cpp, p in procs:
            out, err = p.communicate()
            if p.returncode != 0:
                failed = True
                print(f"COMPILE FAIL {cpp.name}\n{err.decode()[:4000]}")
        for name, extra_inc in (("raylib_shim", [f"-I{inc/'external'}"]), ("harness", [])):
            o = objdir / (name + ".o")
            cmd = ["g++"] + flags + extra_inc + ["-c", str(ROOT / "tools" / "headless" / (name + ".cpp")), "-o", str(o)]
            r = run(cmd)
            if r.returncode != 0:
                failed = True
                print(f"COMPILE FAIL {name}.cpp\n{r.stderr[:6000]}")
            objs.append(str(o))
        if failed:
            return 1
        link = ["g++"] + (["-fsanitize=address,undefined"] if args.sanitize else []) + ["-o", str(binpath)] + objs + ["-lm"]
        r = run(link)
        if r.returncode != 0:
            print(f"LINK FAIL\n{r.stderr[:6000]}")
            return 1
        print(f"built {binpath}")

    env = dict(os.environ)
    if args.sanitize:
        env["ASAN_OPTIONS"] = "detect_leaks=0:abort_on_error=0"
        env["UBSAN_OPTIONS"] = "print_stacktrace=1:halt_on_error=0"
    cmd = [str(binpath), "--scenario", args.scenario, "--out", args.out]
    print("running:", " ".join(cmd), flush=True)
    r = subprocess.run(cmd, cwd=ROOT, env=env)
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
