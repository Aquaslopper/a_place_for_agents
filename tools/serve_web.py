#!/usr/bin/env python3
"""Serve the web build the way GitHub Pages will.

The browser build only works over HTTP (ES modules, fetch, WebAssembly
streaming), and GitHub Pages answers .wasm as application/wasm while some
hand-rolled servers do not. This serves build-web/bin/ with that MIME type so a
local run matches the deployed site.

    python3 tools/serve_web.py [build-web/bin] [port]
"""
import functools
import http.server
import pathlib
import sys


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {
        **http.server.SimpleHTTPRequestHandler.extensions_map,
        ".wasm": "application/wasm",
        ".data": "application/octet-stream",
        ".js": "text/javascript",
    }

    def end_headers(self):
        # No COOP/COEP on purpose: this build is single-threaded, exactly like
        # the Pages deployment, so verifying it here is meaningful.
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def log_message(self, fmt, *args):
        sys.stderr.write("%s - %s\n" % (self.address_string(), fmt % args))


def main() -> int:
    root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "build-web/bin")
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 8080
    if not (root / "index.html").exists():
        print(f"{root}/index.html not found — build first:\n"
              "  emcmake cmake -B build-web -S . && cmake --build build-web -j",
              file=sys.stderr)
        return 1
    handler = functools.partial(Handler, directory=str(root))
    server = http.server.ThreadingHTTPServer(("0.0.0.0", port), handler)
    print(f"serving {root} on http://localhost:{port}/")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
