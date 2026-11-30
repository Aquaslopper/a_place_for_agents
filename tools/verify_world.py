#!/usr/bin/env python3
"""Build and run the standalone C++ world & town acceptance verifiers.

Both verifiers use only the C++ standard library, so they can run on headless
machines without configuring Raylib or OpenGL.
"""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import shlex
import subprocess
import tempfile


def main() -> int:
    root = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--seeds", type=int, default=10, help="determinism seeds for map verifier (default: 10)")
    parser.add_argument("--radius", type=int, default=3, help="atlas cell radius for link checks (default: 3)")
    parser.add_argument("--outward", type=int, default=200, help="cells to generate eastward (default: 200)")
    parser.add_argument("--skip-map", action="store_true", help="skip the legacy map.cpp verifier")
    parser.add_argument("--cxx", default=os.environ.get("CXX", "c++"),
                        help="C++17 compiler command (default: CXX or c++)")
    args = parser.parse_args()

    if min(args.seeds, args.radius, args.outward) < 1:
        parser.error("--seeds, --radius and --outward must all be positive")

    compiler = shlex.split(args.cxx)
    if not compiler:
        parser.error("--cxx must name a compiler")

    common_flags = ["-std=c++17", "-O2", "-Wall", "-Wextra", "-Wpedantic", f"-I{root / 'src'}"]

    with tempfile.TemporaryDirectory(prefix="apfa-world-verify-") as temp:
        lufia_bin = Path(temp) / "verify_lufia_world"
        lufia_cmd = compiler + common_flags + [
            str(root / "src" / "overworld_gen.cpp"),
            str(root / "src" / "town_gen.cpp"),
            str(root / "tools" / "verify_lufia_world.cpp"),
            "-pthread",
            "-o", str(lufia_bin),
        ]
        print("Building Lufia overworld & town verifier:", " ".join(shlex.quote(part) for part in lufia_cmd))
        subprocess.run(lufia_cmd, cwd=root, check=True)
        rc = subprocess.run([str(lufia_bin)], cwd=root, check=False).returncode
        if rc != 0 or args.skip_map:
            return rc

        bench_bin = Path(temp) / "bench_world_gen"
        bench_cmd = compiler + common_flags + [
            str(root / "src" / "overworld_gen.cpp"),
            str(root / "tools" / "bench_world_gen.cpp"),
            "-pthread",
            "-o", str(bench_bin),
        ]
        print("Building world-gen benchmark:", " ".join(shlex.quote(part) for part in bench_cmd))
        subprocess.run(bench_cmd, cwd=root, check=True)
        rc = subprocess.run([str(bench_bin)], cwd=root, check=False).returncode
        if rc != 0:
            return rc

        ids_bin = Path(temp) / "verify_save_ids"
        ids_cmd = compiler + common_flags + [
            str(root / "tools" / "verify_save_ids.cpp"),
            "-o", str(ids_bin),
        ]
        print("Building save-id verifier:", " ".join(shlex.quote(part) for part in ids_cmd))
        subprocess.run(ids_cmd, cwd=root, check=True)
        rc = subprocess.run([str(ids_bin)], cwd=root, check=False).returncode
        if rc != 0:
            return rc

        map_bin = Path(temp) / "verify_world"
        map_cmd = compiler + common_flags + [
            str(root / "src" / "map.cpp"),
            str(root / "tools" / "verify_world.cpp"),
            "-o", str(map_bin),
        ]
        print("Building headless map verifier:", " ".join(shlex.quote(part) for part in map_cmd))
        subprocess.run(map_cmd, cwd=root, check=True)
        run = [str(map_bin), "--seeds", str(args.seeds), "--radius", str(args.radius),
               "--outward", str(args.outward)]
        return subprocess.run(run, cwd=root, check=False).returncode


if __name__ == "__main__":
    raise SystemExit(main())
