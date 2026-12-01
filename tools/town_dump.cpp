// town_dump.cpp — headless town inspector.
//
// Generates towns with the same pure generator the game uses and prints a
// structural summary plus an ASCII map, so a layout can be read and checked
// on a machine with no display:
//
//   town_dump --list <seed>                 settlements of the homeland
//   town_dump --show <seed> <tx> <ty>       one town as ASCII (verifies too)
//   town_dump --sweep <seed> [<seed> ...]   verify every settlement in 3x3 continents
#include "overworld_gen.hpp"
#include "town_gen.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

const char* tierName(apfa::TownTier t) {
    return t == apfa::TIER_HAMLET ? "hamlet" : (t == apfa::TIER_TOWN ? "town" : "city");
}
const char* climateName(apfa::OwClimate c) {
    return c == apfa::OWC_TEMPERATE ? "temperate" : (c == apfa::OWC_SAND ? "sand" : "snow");
}
char buildingChar(apfa::TownBuildingKind k) {
    switch (k) {
        case apfa::TB_SHOP:   return 'S';
        case apfa::TB_INN:    return 'I';
        case apfa::TB_TEMPLE: return 'T';
        case apfa::TB_MANOR:  return 'M';
        case apfa::TB_CASTLE: return 'C';
        case apfa::TB_SMITHY: return 'F';
        default:              return 'H';
    }
}

std::string signature(const apfa::TownDef& t) {
    std::string s = std::to_string(t.w) + "x" + std::to_string(t.h) + " g";
    for (const auto& g : t.gates) s += std::to_string(g.dir);
    s += " b";
    std::vector<std::string> parts;
    for (const auto& b : t.buildings)
        parts.push_back(std::string(1, buildingChar(b.kind)) + std::to_string(b.tx) + "," + std::to_string(b.ty));
    std::sort(parts.begin(), parts.end());
    for (auto& p : parts) s += p + ";";
    return s;
}

void printSummary(const apfa::TownDef& t, bool verifyIt) {
    int kinds[11] = {0};
    for (const auto& b : t.buildings) kinds[b.kind]++;
    std::string reason;
    bool ok = verifyIt ? apfa::townVerify(t, &reason) : true;
    std::printf("%-14s %-7s %-9s %2dx%-2d gates=%zu bld=%zu(H%d S%d I%d T%d M%d C%d F%d) props=%zu chests=%zu npcs=%zu %s%s\n",
                t.name.c_str(), tierName(t.tier), climateName(t.climate), t.w, t.h,
                t.gates.size(), t.buildings.size(), kinds[0] + kinds[1] + kinds[2] + kinds[3] + kinds[4],
                kinds[5], kinds[6], kinds[7], kinds[8], kinds[9], kinds[10],
                t.props.size(), t.chests.size(), t.npcs.size(),
                ok ? "OK" : "FAIL", ok ? "" : reason.c_str());
}

void printAscii(const apfa::TownDef& t) {
    std::vector<std::string> rows(static_cast<std::size_t>(t.h), std::string(static_cast<std::size_t>(t.w), ' '));
    for (int y = 0; y < t.h; ++y) {
        for (int x = 0; x < t.w; ++x) {
            char c = '.';
            switch (apfa::townTileAt(t, x, y)) {
                case apfa::TT_GRASS:      c = '.'; break;
                case apfa::TT_GRASS_DARK: c = ','; break;
                case apfa::TT_ROAD:       c = '='; break;
                case apfa::TT_COBBLE:     c = '#'; break;
                case apfa::TT_COURT:      c = '%'; break;
                case apfa::TT_SOIL:       c = 's'; break;
                case apfa::TT_WATER:      c = '~'; break;
                case apfa::TT_BRIDGE:     c = '+'; break;
                case apfa::TT_WALL_TOP:   c = 'W'; break;
                case apfa::TT_WALL_FACE:  c = 'W'; break;
                case apfa::TT_GATE_FLOOR: c = 'G'; break;
                case apfa::TT_DIRT:       c = '-'; break;
                case apfa::TT_QUAY:       c = 'q'; break;
            }
            rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] = c;
        }
    }
    for (const auto& b : t.buildings) {
        int left = b.tx - b.w / 2;
        for (int y = b.ty - b.h + 1; y <= b.ty; ++y)
            for (int x = left; x < left + b.w; ++x)
                rows[static_cast<std::size_t>(y)][static_cast<std::size_t>(x)] = buildingChar(b.kind);
        rows[static_cast<std::size_t>(b.doorTy)][static_cast<std::size_t>(b.doorTx)] = 'D';
    }
    for (const auto& p : t.props) {
        char c = 'o';
        switch (p.kind) {
            case apfa::TP_TREE: case apfa::TP_PINE: case apfa::TP_WILLOW: case apfa::TP_DEADTREE: c = 't'; break;
            case apfa::TP_YUCCA: c = 'y'; break;
            case apfa::TP_BUSH: case apfa::TP_MUSHROOM: c = 'b'; break;
            case apfa::TP_ROCK: case apfa::TP_BOULDER: c = 'o'; break;
            case apfa::TP_FENCE_H: c = '|'; break;
            case apfa::TP_FENCE_GATE: c = 'g'; break;
            case apfa::TP_FENCE_POST: c = 'i'; break;
            case apfa::TP_WELL: c = 'O'; break;
            case apfa::TP_NOTICEBOARD: c = 'n'; break;
            case apfa::TP_BENCH: c = '_'; break;
            case apfa::TP_TORCH: case apfa::TP_LANTERN: c = '!'; break;
            case apfa::TP_CAR: c = 'A'; break;
            case apfa::TP_CONE: c = '^'; break;
            case apfa::TP_TIRES: c = '0'; break;
            case apfa::TP_MARKET_SACKS: case apfa::TP_MARKET_FLOWERS_RED: case apfa::TP_MARKET_FLOWERS_ORANGE: c = 'm'; break;
            case apfa::TP_TURRET: case apfa::TP_TOWER: c = 'U'; break;
            case apfa::TP_GATE: case apfa::TP_GATE_DOUBLE: c = 'P'; break;
            case apfa::TP_MONUMENT: case apfa::TP_STATUE: case apfa::TP_PILLAR: c = 'u'; break;
            case apfa::TP_SIGN_GOODS: case apfa::TP_SIGN_INN: case apfa::TP_SIGN_WEAPON: case apfa::TP_SIGNPOST: c = '?'; break;
            case apfa::TP_REEDS: c = 'r'; break;
            default: c = 'x'; break;
        }
        rows[static_cast<std::size_t>(p.ty)][static_cast<std::size_t>(p.tx)] = c;
    }
    for (const auto& ch : t.chests) rows[static_cast<std::size_t>(ch.ty)][static_cast<std::size_t>(ch.tx)] = '$';
    for (const auto& n : t.npcs) rows[static_cast<std::size_t>(n.ty)][static_cast<std::size_t>(n.tx)] = 'N';
    rows[static_cast<std::size_t>(t.spawnTy)][static_cast<std::size_t>(t.spawnTx)] = '@';
    for (const auto& r : rows) std::printf("%s\n", r.c_str());
    std::printf("legend: .=grass ,=woods floor ==road #=cobble %%=court -=dirt s=soil ~=water +=bridge q=quay W=wall G=gate\n");
    std::printf("         H/S/I/T/M/C/F=building  D=door @=spawn $=chest N=npc t=tree b=bush y=yucca |=fence g=fence gate\n");
    std::printf("         O=well n=board _=bench !=light A=car ^=cone 0=tires m=market U=turret/tower P=gate prop u=statue ?=sign r=reeds o/x=other\n");
}

int usage() {
    std::fprintf(stderr, "usage: town_dump --list <seed>\n"
                         "       town_dump --show <seed> <tx> <ty> [--no-ascii]\n"
                         "       town_dump --sweep <seed> [<seed> ...] [--fail-only]\n");
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return usage();
    std::string mode = argv[1];
    auto toSeed = [](const char* s) { return static_cast<std::uint32_t>(std::strtoul(s, nullptr, 10)); };

    if (mode == "--list") {
        std::uint32_t seed = toSeed(argv[2]);
        std::vector<apfa::OwSiteInfo> sites;
        apfa::owSitesInRect(seed, -160, -160, 160, 160, sites);
        for (const auto& s : sites) {
            if (!apfa::owIsSettlement(s.type) || s.tideIslandIdx >= 0) continue;
            std::printf("%d %d %s %s %s\n", s.tx, s.ty,
                        s.type == apfa::OWS_HAMLET ? "hamlet" : (s.type == apfa::OWS_TOWN ? "town" : "city"),
                        climateName(s.climate), s.name.c_str());
        }
        return 0;
    }
    if (mode == "--show") {
        if (argc < 5) return usage();
        std::uint32_t seed = toSeed(argv[2]);
        int tx = std::atoi(argv[3]), ty = std::atoi(argv[4]);
        bool ascii = !(argc >= 6 && std::strcmp(argv[5], "--no-ascii") == 0);
        apfa::OwSiteInfo site;
        if (!apfa::owSiteAtTile(seed, tx, ty, site) || !apfa::owIsSettlement(site.type)) {
            std::fprintf(stderr, "no settlement at (%d,%d) for seed %u\n", tx, ty, seed);
            return 1;
        }
        apfa::TownDef t = apfa::townGenerate(seed, site);
        printSummary(t, true);
        if (ascii) printAscii(t);
        return 0;
    }
    if (mode == "--sweep") {
        bool failOnly = false;
        std::vector<std::uint32_t> seeds;
        for (int i = 2; i < argc; ++i) {
            if (std::strcmp(argv[i], "--fail-only") == 0) failOnly = true;
            else seeds.push_back(toSeed(argv[i]));
        }
        int towns = 0, fails = 0;
        std::map<std::string, int> sigs;
        for (std::uint32_t seed : seeds) {
            for (int ry = -1; ry <= 1; ++ry) {
                for (int rx = -1; rx <= 1; ++rx) {
                    std::vector<apfa::OwSiteInfo> sites;
                    apfa::owSitesInRect(seed, rx * 320 - 160, ry * 320 - 160, rx * 320 + 160, ry * 320 + 160, sites);
                    for (const auto& s : sites) {
                        if (!apfa::owIsSettlement(s.type) || s.tideIslandIdx >= 0) continue;
                        if (s.tx < rx * 320 - 160 || s.tx >= rx * 320 + 160 || s.ty < ry * 320 - 160 || s.ty >= ry * 320 + 160) continue;
                        apfa::TownDef t = apfa::townGenerate(seed, s);
                        ++towns;
                        sigs[signature(t)]++;
                        std::string reason;
                        if (!apfa::townVerify(t, &reason)) {
                            ++fails;
                            std::printf("FAIL seed=%u (%d,%d) ", seed, s.tx, s.ty);
                            printSummary(t, false);
                        } else if (!failOnly) {
                            std::printf("     seed=%u (%d,%d) ", seed, s.tx, s.ty);
                            printSummary(t, false);
                        }
                    }
                }
            }
        }
        std::printf("%d towns, %d failures, %zu distinct layout signatures\n", towns, fails, sigs.size());
        return fails == 0 ? 0 : 1;
    }
    return usage();
}
