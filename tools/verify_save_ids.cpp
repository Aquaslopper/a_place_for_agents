// verify_save_ids.cpp — W-03 regression test for the save id lists.
//
// The blob's inline arrays hold only 256 ids; since SAVE_VERSION 9 the
// complete opened-chest / defeated-monster lists live in a trailing
// variable-length section (src/save_ids.hpp). This suite proves the
// section round-trips past the old cap — the exact failure that made
// looted chests reappear and field monsters respawn after a reload.
#include "save_ids.hpp"

#include <cstdint>
#include <cstdio>
#include <unordered_set>
#include <vector>

namespace {

bool fail(const char* check, const char* detail) {
    std::fprintf(stderr, "FAIL %s: %s\n", check, detail);
    return false;
}

std::unordered_set<std::uint64_t> synthetic(std::uint64_t base, int count) {
    std::unordered_set<std::uint64_t> ids;
    for (int i = 0; i < count; ++i) ids.insert(base + static_cast<std::uint64_t>(i) * 2654435761ull);
    return ids;
}

bool roundTrip(const std::unordered_set<std::uint64_t>& chests,
               const std::unordered_set<std::uint64_t>& monsters, const char* what) {
    std::vector<std::uint8_t> bytes;
    bool truncated = true;
    if (!apfa::saveIdsSerialize(chests, monsters, bytes, &truncated))
        return fail(what, "serialize failed");
    if (truncated) return fail(what, "unexpected truncation below the cap");
    std::unordered_set<std::uint64_t> backC, backM;
    std::size_t consumed = 0;
    if (!apfa::saveIdsDeserialize(bytes.data(), bytes.size(), backC, backM, &consumed))
        return fail(what, "deserialize failed");
    if (consumed != bytes.size()) return fail(what, "consumed length mismatch");
    if (backC != chests) return fail(what, "chest ids changed across the round-trip");
    if (backM != monsters) return fail(what, "monster ids changed across the round-trip");
    // Canonical bytes: serializing the reloaded sets must be identical.
    std::vector<std::uint8_t> again;
    apfa::saveIdsSerialize(backC, backM, again);
    if (again != bytes) return fail(what, "re-serialized bytes differ (not canonical)");
    return true;
}

} // namespace

int main() {
    // The W-03 acceptance case: SAVE_MAX_IDS + 50 synthetic chest ids.
    constexpr int kOverCap = 256 + 50;
    if (!roundTrip(synthetic(0xC0FFEEull, kOverCap), synthetic(0xBEEFull, kOverCap),
                   "over-cap round-trip"))
        return 1;
    std::printf("PASS save ids: %d chests + %d monsters round-trip past the 256 inline cap\n",
                kOverCap, kOverCap);

    // Boundaries around the inline cap.
    for (int n : {0, 1, 255, 256, 257}) {
        if (!roundTrip(synthetic(0x1234ull, n), synthetic(0x5678ull, n), "boundary round-trip"))
            return 1;
    }
    std::printf("PASS save ids: boundary counts 0/1/255/256/257 round-trip\n");

    // Corruption must be rejected, not silently accepted.
    {
        std::vector<std::uint8_t> bytes;
        apfa::saveIdsSerialize(synthetic(1, 10), synthetic(2, 10), bytes);
        std::unordered_set<std::uint64_t> c, m;
        std::vector<std::uint8_t> corrupt = bytes;
        corrupt[corrupt.size() / 2] ^= 0x80u;
        if (apfa::saveIdsDeserialize(corrupt.data(), corrupt.size(), c, m))
            return fail("corruption", "checksum did not reject a flipped byte") ? 1 : 1;
        std::vector<std::uint8_t> truncated(bytes.begin(), bytes.end() - 1);
        if (apfa::saveIdsDeserialize(truncated.data(), truncated.size(), c, m))
            return fail("truncation", "loader accepted a truncated section") ? 1 : 1;
        std::vector<std::uint8_t> badMagic = bytes;
        badMagic[0] = 'X';
        if (apfa::saveIdsDeserialize(badMagic.data(), badMagic.size(), c, m))
            return fail("bad magic", "loader accepted a bad magic") ? 1 : 1;
        std::printf("PASS save ids: corrupted, truncated and bad-magic sections rejected\n");
    }

    // The hard cap truncates and reports it (the caller logs; nothing is
    // dropped quietly).
    {
        auto huge = synthetic(0xABCDEFull, static_cast<int>(apfa::SAVE_IDS_MAX) + 10);
        std::vector<std::uint8_t> bytes;
        bool truncated = false;
        apfa::saveIdsSerialize(huge, {}, bytes, &truncated);
        if (!truncated) return fail("cap", "over-cap serialize did not report truncation") ? 1 : 1;
        std::unordered_set<std::uint64_t> c, m;
        if (!apfa::saveIdsDeserialize(bytes.data(), bytes.size(), c, m) ||
            c.size() != apfa::SAVE_IDS_MAX)
            return fail("cap", "capped section did not reload at the cap") ? 1 : 1;
        std::printf("PASS save ids: over-cap lists truncate at %u and report it\n",
                    apfa::SAVE_IDS_MAX);
    }

    std::printf("PASS save id lists: complete lists survive save/load past 256\n");
    return 0;
}
