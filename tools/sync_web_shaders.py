#!/usr/bin/env python3
"""Keep the WebGL twin of the CRT shader in step with the desktop shader.

The desktop build loads assets/shaders/crt-geom-deluxe-ntsc-adaptive.fs
(GLSL 330). WebGL 1 needs the same program in GLSL ES 1.00, which is
web/shaders/crt-geom-deluxe-ntsc-adaptive.fs. The two files must describe
the same picture, so this tool compares the desktop shader against the web
file with the GLSL 100 plumbing normalised away:

    #version 330 / in / out vec4 finalColor / texture(...)
    #version 100 / varying / gl_FragColor      / texture2D(...)

Run it after editing either file:

    python3 tools/sync_web_shaders.py           # check (CI + default)
    python3 tools/sync_web_shaders.py --write   # regenerate the web twin's body

The web file's header (its #version line, precision block and comment) is
preserved; only the GLSL body is rewritten.
"""
import argparse
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
DESKTOP = ROOT / "assets/shaders/crt-geom-deluxe-ntsc-adaptive.fs"
WEB = ROOT / "web/shaders/crt-geom-deluxe-ntsc-adaptive.fs"

WEB_HEADER = """#version 100
// Web twin of assets/shaders/crt-geom-deluxe-ntsc-adaptive.fs.
//
// The desktop shader is GLSL 330; WebGL 1 (what raylib's default web build
// targets) only accepts GLSL ES 1.00. The maths is identical — only the
// plumbing differs: `in` becomes `varying`, the explicit `out` becomes
// gl_FragColor, and `texture()` becomes `texture2D()`.
//
// tools/sync_web_shaders.py mirrors the body from the desktop file and checks
// that the two only differ in that plumbing, so the CRT look cannot drift
// between the two builds. Edit the desktop shader, then run that tool.
#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif

varying vec2 fragTexCoord;
varying vec4 fragColor;

uniform sampler2D texture0;
uniform vec2 sourceSize;
uniform vec2 outputSize;
uniform float crtStrength;
"""


WEB_STAGE_BANNER = "// Staged into the web bundle by CMakeLists.txt (see apfa_web_assets)."


def body(path: pathlib.Path) -> str:
    """The shader without its #version line, declarations preamble or comments."""
    text = path.read_text(encoding="utf-8")
    lines = [ln for ln in text.splitlines() if not ln.lstrip().startswith("//")]
    # Drop everything up to and including the last uniform declaration: that is
    # the plumbing (in/out/varying, precision) which legitimately differs.
    out = []
    seen_uniform = False
    for ln in lines:
        stripped = ln.strip()
        if stripped.startswith("#version") or stripped.startswith("precision") \
                or stripped.startswith("#ifdef GL_FRAGMENT") or stripped.startswith("#else") \
                or stripped.startswith("#endif"):
            continue
        if stripped.startswith("uniform "):
            seen_uniform = True
            continue
        if not seen_uniform:
            # still in the declaration preamble (in/varying/out)
            continue
        out.append(ln)
    return "\n".join(out).strip() + "\n"


def to_web(text: str) -> str:
    """Rewrite a GLSL 330 body as GLSL ES 1.00, plumbing only."""
    text = text.replace("texture(texture0", "texture2D(texture0")
    text = text.replace("finalColor", "gl_FragColor")
    return text


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--write", action="store_true",
                    help="regenerate web/shaders/ from the desktop shader")
    args = ap.parse_args()

    expected = to_web(body(DESKTOP))
    if args.write:
        WEB.parent.mkdir(parents=True, exist_ok=True)
        WEB.write_text(WEB_HEADER + "\n" + expected, encoding="utf-8")
        print(f"wrote {WEB.relative_to(ROOT)}")
        return 0

    if not WEB.exists():
        print(f"missing {WEB.relative_to(ROOT)}; run with --write", file=sys.stderr)
        return 1
    actual = body(WEB)
    # The web twin additionally carries a staging banner, which is not GLSL.
    if actual.startswith(WEB_STAGE_BANNER):
        actual = actual[len(WEB_STAGE_BANNER):].lstrip("\n")
    if actual != expected:
        print("web CRT shader is out of step with the desktop shader.\n"
              "Run: python3 tools/sync_web_shaders.py --write", file=sys.stderr)
        import difflib
        sys.stderr.writelines(
            difflib.unified_diff(expected.splitlines(True), actual.splitlines(True),
                                 "desktop (translated)", "web/shaders"))
        return 1
    print("web CRT shader matches the desktop shader")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
