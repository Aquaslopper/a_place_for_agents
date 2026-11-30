// ow_shot.cpp -- headless overworld frame dumper.
//
// Pure C++17, no raylib and no display.  It runs the real world generator and
// the real overworld tilemap (src/ow_tiles.cpp) and writes the frame as a list
// of chipset cells.  tools/ow_shot.py composites those cells from
// assets/tiles/ow_world.png into a PNG.
//
// This exists because the raylib build needs a GL context; the tilemap does
// not.  The cells dumped here are exactly the cells the running game draws.
#include "overworld_gen.hpp"
#include "ow_tiles.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace apfa;

static void put32(FILE* f, std::uint32_t v) { std::fwrite(&v, 4, 1, f); }
static void puti(FILE* f, int v) { std::fwrite(&v, 4, 1, f); }

int main(int argc, char** argv) {
    std::uint32_t seed = 20261128u;
    int x0 = -8, y0 = -7, w = 16, h = 14, frame = 0;
    int heroTx = 0, heroTy = 0;
    bool sites = true;
    std::string out = "owshot.bin";

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&](int& target) { if (i + 1 < argc) target = std::atoi(argv[++i]); };
        if (a == "--seed") { std::uint32_t v = 0; if (i + 1 < argc) v = (std::uint32_t)std::strtoul(argv[++i], nullptr, 10); seed = v; }
        else if (a == "--x") next(x0);
        else if (a == "--y") next(y0);
        else if (a == "--w") next(w);
        else if (a == "--h") next(h);
        else if (a == "--frame") next(frame);
        else if (a == "--hero-x") next(heroTx);
        else if (a == "--hero-y") next(heroTy);
        else if (a == "--no-sites") sites = false;
        else if (a == "--out") { if (i + 1 < argc) out = argv[++i]; }
        else {
            std::fprintf(stderr, "unknown argument: %s\n", a.c_str());
            return 2;
        }
    }
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) {
        std::fprintf(stderr, "bad frame size %dx%d\n", w, h);
        return 2;
    }

    FILE* f = std::fopen(out.c_str(), "wb");
    if (!f) { std::perror(out.c_str()); return 1; }
    std::fwrite("OWSHOT1\0", 1, 8, f);
    put32(f, seed);
    puti(f, x0);
    puti(f, y0);
    puti(f, w);
    puti(f, h);
    puti(f, frame);
    puti(f, heroTx);
    puti(f, heroTy);

    std::vector<OwSiteInfo> siteList;
    if (sites) owSitesInRect(seed, x0, y0, x0 + w - 1, y0 + h - 1, siteList);
    put32(f, static_cast<std::uint32_t>(siteList.size()));
    for (const OwSiteInfo& s : siteList) {
        std::uint8_t type = static_cast<std::uint8_t>(s.type);
        std::uint8_t climate = static_cast<std::uint8_t>(s.climate);
        std::uint8_t len = static_cast<std::uint8_t>(s.name.size() > 255 ? 255 : s.name.size());
        std::fwrite(&type, 1, 1, f);
        puti(f, s.tx);
        puti(f, s.ty);
        std::fwrite(&climate, 1, 1, f);
        std::fwrite(&len, 1, 1, f);
        std::fwrite(s.name.data(), 1, len, f);
    }

    for (int ty = y0; ty < y0 + h; ++ty) {
        for (int tx = x0; tx < x0 + w; ++tx) {
            OwTileDraw draws[OW_DRAW_MAX];
            int n = owTileDraws(seed, tx, ty, frame, draws, OW_DRAW_MAX);
            std::uint8_t count = static_cast<std::uint8_t>(n);
            std::fwrite(&count, 1, 1, f);
            for (int i = 0; i < n; ++i) {
                std::fwrite(&draws[i].slot, 1, 1, f);
                std::fwrite(&draws[i].flags, 1, 1, f);
            }
        }
    }
    std::fclose(f);
    std::printf("wrote %s  seed=%u  origin=(%d,%d)  %dx%d  sites=%zu\n",
                out.c_str(), seed, x0, y0, w, h, siteList.size());
    return 0;
}
