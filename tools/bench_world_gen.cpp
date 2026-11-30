// bench_world_gen.cpp — W-01 regression benchmark for continent generation.
//
// Reproduces the town-entry stall: a cold 61x61 site rect straddling four
// 320x320 continents used to generate all four synchronously inside the
// query (~700 ms). The fix splits the cost:
//   * dialogue/prompts use owSitesInRectCached / owNearestSiteCached, which
//     never generate (cold answer is incomplete but instant, and the caller
//     degrades gracefully);
//   * owPrefetchAround builds the neighbourhood on a worker thread while
//     the player walks, so the blocking query is warm by the town door.
//
// This tool prints before/after numbers for the same rect. It exits
// non-zero if the non-blocking cold query or the prefetched warm query
// exceeds the 50 ms frame budget (main.cpp clamps dt to 50 ms).
#include "overworld_gen.hpp"

#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

namespace {

double msSince(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - t0)
        .count();
}

} // namespace

int main() {
    const std::uint32_t seed = 1337u;
    // Region (0,0) spans [-160,160); a 61x61 rect centred on its corner
    // (160,160) straddles four continents — the worst case for the query.
    const int cx = 160, cy = 160;

    // 1. Cold non-blocking query (what dialogue now issues): must be instant.
    {
        std::vector<apfa::OwSiteInfo> out;
        bool complete = true;
        auto t0 = std::chrono::steady_clock::now();
        apfa::owSitesInRectCached(seed, cx - 30, cy - 30, cx + 30, cy + 30, out, &complete);
        double dt = msSince(t0);
        std::printf("cold cached 61x61 rect (4 continents): %.3f ms, complete=%d, sites=%zu\n",
                    dt, complete ? 1 : 0, out.size());
        if (dt > 50.0) {
            std::fprintf(stderr, "FAIL bench: cold cached query took %.1f ms (> 50 ms)\n", dt);
            return 1;
        }
    }

    // 2. Prefetch the neighbourhood, then the blocking query must be warm.
    apfa::owPrefetchAround(seed, cx, cy);
    bool warm = false;
    for (int i = 0; i < 200 && !warm; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        warm = apfa::owRegionCached(seed, 0, 0) && apfa::owRegionCached(seed, 1, 0) &&
               apfa::owRegionCached(seed, 0, 1) && apfa::owRegionCached(seed, 1, 1);
    }
    if (!warm) {
        std::fprintf(stderr, "FAIL bench: prefetch did not warm the 4 continents in 2 s\n");
        return 1;
    }
    {
        std::vector<apfa::OwSiteInfo> out;
        auto t0 = std::chrono::steady_clock::now();
        apfa::owSitesInRect(seed, cx - 30, cy - 30, cx + 30, cy + 30, out);
        double dt = msSince(t0);
        std::printf("warm blocking 61x61 rect (4 continents): %.3f ms, sites=%zu\n", dt, out.size());
        if (dt > 50.0) {
            std::fprintf(stderr, "FAIL bench: warm query took %.1f ms (> 50 ms)\n", dt);
            return 1;
        }
        // Warm cached query must agree with the blocking one.
        std::vector<apfa::OwSiteInfo> cached;
        bool complete = false;
        apfa::owSitesInRectCached(seed, cx - 30, cy - 30, cx + 30, cy + 30, cached, &complete);
        if (!complete || cached.size() != out.size()) {
            std::fprintf(stderr, "FAIL bench: cached/warm mismatch (complete=%d, %zu vs %zu)\n",
                         complete ? 1 : 0, cached.size(), out.size());
            return 1;
        }
        std::printf("PASS bench: town-entry site query stays under the 50 ms frame budget\n");
    }
    return 0;
}
