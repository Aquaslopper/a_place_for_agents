// save_ids.hpp — variable-length id lists for the legacy SaveBlob (W-03).
//
// The blob's openedChests/defeatedMonsters arrays are fixed at 256 entries,
// so a long run silently lost every id past the cap (looted chests
// reappeared, field monsters respawned). Since SAVE_VERSION 9 the complete
// lists live in a trailing section that grows with the run:
//
//   [SaveBlob][id section][map-session bytes]
//
// The blob keeps its first 256 ids inline (counts included) so the blob
// stays self-consistent for readers that ignore the trailing section; the
// id section is authoritative when present and valid. Layout, all
// little-endian-friendly native integers (the blob itself is a native
// memcpy struct, so this matches its portability):
//
//   magic 'APID' (4 bytes), version u32 (=1), chestCount u32,
//   monsterCount u32, chest ids u64[count], monster ids u64[count],
//   checksum u32 (FNV-1a over every preceding byte of the section)
//
// Pure and raylib-free so the headless verifier can exercise it directly.
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <unordered_set>
#include <vector>

namespace apfa {

// Hard cap per list. The runtime sets are unbounded, but a corrupt save
// must not be able to demand an unbounded allocation. 262144 ids is far
// beyond any plausible run; hitting the cap truncates and the caller logs.
constexpr std::uint32_t SAVE_IDS_MAX = 262144;

constexpr std::uint32_t SAVE_IDS_VERSION = 1;
constexpr std::size_t SAVE_IDS_HEADER = 16;  // magic + version + 2 counts
constexpr std::size_t SAVE_IDS_TRAILER = 4;  // checksum

inline std::uint32_t saveIdsChecksum(const std::uint8_t* p, std::size_t n) {
    std::uint32_t h = 2166136261u;
    for (std::size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 16777619u; }
    return h;
}

// Serialize both lists (sorted, so identical state gives identical bytes).
// Returns false only on allocation failure; when a list exceeds
// SAVE_IDS_MAX it is truncated to the cap and *truncated is set true so
// the caller can log instead of dropping state quietly.
inline bool saveIdsSerialize(const std::unordered_set<std::uint64_t>& chests,
                             const std::unordered_set<std::uint64_t>& monsters,
                             std::vector<std::uint8_t>& out, bool* truncated = nullptr) {
    if (truncated) *truncated = false;
    std::vector<std::uint64_t> c(chests.begin(), chests.end());
    std::vector<std::uint64_t> m(monsters.begin(), monsters.end());
    std::sort(c.begin(), c.end());
    std::sort(m.begin(), m.end());
    if (c.size() > SAVE_IDS_MAX) { c.resize(SAVE_IDS_MAX); if (truncated) *truncated = true; }
    if (m.size() > SAVE_IDS_MAX) { m.resize(SAVE_IDS_MAX); if (truncated) *truncated = true; }

    out.clear();
    out.reserve(SAVE_IDS_HEADER + (c.size() + m.size()) * 8 + SAVE_IDS_TRAILER);
    const std::uint8_t magic[4] = {'A', 'P', 'I', 'D'};
    out.insert(out.end(), magic, magic + 4);
    auto put32 = [&out](std::uint32_t v) {
        std::uint8_t b[4];
        std::memcpy(b, &v, 4);
        out.insert(out.end(), b, b + 4);
    };
    auto put64 = [&out](std::uint64_t v) {
        std::uint8_t b[8];
        std::memcpy(b, &v, 8);
        out.insert(out.end(), b, b + 8);
    };
    put32(SAVE_IDS_VERSION);
    put32(static_cast<std::uint32_t>(c.size()));
    put32(static_cast<std::uint32_t>(m.size()));
    for (std::uint64_t id : c) put64(id);
    for (std::uint64_t id : m) put64(id);
    put32(saveIdsChecksum(out.data(), out.size()));
    return true;
}

// Parse one id section from the front of `bytes`. On success returns true,
// fills both sets, and sets *consumed to the section's total length (so
// the caller can locate the map-session bytes that follow it). Returns
// false on any malformation — bad magic, bad version, counts that do not
// fit the buffer, or a checksum mismatch — without touching the outputs
// beyond clearing them.
inline bool saveIdsDeserialize(const std::uint8_t* bytes, std::size_t size,
                               std::unordered_set<std::uint64_t>& chests,
                               std::unordered_set<std::uint64_t>& monsters,
                               std::size_t* consumed = nullptr) {
    chests.clear();
    monsters.clear();
    if (consumed) *consumed = 0;
    if (!bytes || size < SAVE_IDS_HEADER + SAVE_IDS_TRAILER) return false;
    if (std::memcmp(bytes, "APID", 4) != 0) return false;
    auto get32 = [bytes](std::size_t off) {
        std::uint32_t v;
        std::memcpy(&v, bytes + off, 4);
        return v;
    };
    if (get32(4) != SAVE_IDS_VERSION) return false;
    const std::uint32_t chestCount = get32(8);
    const std::uint32_t monsterCount = get32(12);
    if (chestCount > SAVE_IDS_MAX || monsterCount > SAVE_IDS_MAX) return false;
    const std::size_t total = SAVE_IDS_HEADER +
                              static_cast<std::size_t>(chestCount + monsterCount) * 8 +
                              SAVE_IDS_TRAILER;
    if (total > size) return false;
    if (saveIdsChecksum(bytes, total - SAVE_IDS_TRAILER) != get32(total - SAVE_IDS_TRAILER))
        return false;
    auto get64 = [bytes](std::size_t off) {
        std::uint64_t v;
        std::memcpy(&v, bytes + off, 8);
        return v;
    };
    std::size_t off = SAVE_IDS_HEADER;
    chests.reserve(chestCount);
    for (std::uint32_t i = 0; i < chestCount; ++i, off += 8) chests.insert(get64(off));
    monsters.reserve(monsterCount);
    for (std::uint32_t i = 0; i < monsterCount; ++i, off += 8) monsters.insert(get64(off));
    if (consumed) *consumed = total;
    return true;
}

} // namespace apfa
