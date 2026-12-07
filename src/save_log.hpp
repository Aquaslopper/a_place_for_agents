#pragma once
#include "save_ids.hpp"
#include <string>
#include <vector>

namespace apfa {
// Optional chunk following the party metadata; old saves have no such chunk.
struct SaveLogChunk {
    char magic[4];
    uint32_t version, count;
    char entries[64][256];
    uint32_t checksum;
};
inline SaveLogChunk saveLogEncode(const std::vector<std::string>& entries) {
    SaveLogChunk c{};
    std::memcpy(c.magic, "ALOG", 4);
    c.version = 1;
    size_t start = entries.size() > 64 ? entries.size() - 64 : 0;
    c.count = static_cast<uint32_t>(entries.size() - start);
    for (size_t i = 0; i < c.count; ++i)
        std::strncpy(c.entries[i], entries[start + i].c_str(), sizeof(c.entries[i]) - 1);
    c.checksum = saveIdsChecksum(reinterpret_cast<const uint8_t*>(&c), offsetof(SaveLogChunk, checksum));
    return c;
}
inline bool saveLogDecode(const uint8_t* data, size_t size, std::vector<std::string>& entries) {
    if (!data || size < sizeof(SaveLogChunk)) return false;
    SaveLogChunk c{};
    std::memcpy(&c, data, sizeof(c));
    if (std::memcmp(c.magic, "ALOG", 4) || c.version != 1 || c.count > 64 ||
        c.checksum != saveIdsChecksum(reinterpret_cast<const uint8_t*>(&c), offsetof(SaveLogChunk, checksum))) return false;
    std::vector<std::string> result;
    for (size_t i = 0; i < c.count; ++i) {
        c.entries[i][255] = '\0';
        result.emplace_back(c.entries[i]);
    }
    entries = std::move(result);
    return true;
}
}
