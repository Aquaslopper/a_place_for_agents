#include "save_log.hpp"
#include <cassert>
#include <string>
#include <vector>

int main() {
    std::vector<std::string> events;
    for (int i = 0; i < 70; ++i) events.push_back("event " + std::to_string(i));
    auto chunk = apfa::saveLogEncode(events);
    std::vector<std::string> result;
    assert(apfa::saveLogDecode(reinterpret_cast<const uint8_t*>(&chunk), sizeof(chunk), result));
    assert(result.size() == 64 && result.front() == "event 6" && result.back() == "event 69");
    assert(!apfa::saveLogDecode(reinterpret_cast<const uint8_t*>(&chunk), sizeof(chunk) - 1, result));
    chunk.entries[0][0] ^= 1;
    assert(!apfa::saveLogDecode(reinterpret_cast<const uint8_t*>(&chunk), sizeof(chunk), result));
    assert(result.size() == 64 && result.front() == "event 6");
    auto empty = apfa::saveLogEncode({});
    assert(apfa::saveLogDecode(reinterpret_cast<const uint8_t*>(&empty), sizeof(empty), result));
    assert(result.empty());
    assert(!apfa::saveLogDecode(nullptr, 0, result));
}
