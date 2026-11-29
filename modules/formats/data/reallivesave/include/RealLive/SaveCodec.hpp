#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace RealLive {

// Header of a native RealLive AVG_SYSTEM_SAVE / AVG_GLOBAL_SAVE / game save.
// Only the byte-format layer is decoded here; game-state projection stays in
// the runtime. No commercial data is versioned.
struct AvgSaveHeader {
  std::uint32_t sectionBytes = 0; // [0x00] declared section length
  std::uint32_t marker = 0;       // [0x04] 0x2712 in the local samples
  std::uint16_t version = 0;      // [0x08] 2025/2026 in the local samples
  std::array<std::uint16_t, 6> fields{}; // [0x0a..0x15]
  std::string name;               // [0x18] 32-byte NUL-padded ASCII label
  std::size_t payloadOffset = 0x38;
  std::size_t payloadBytes = 0;
};

bool parseAvgSaveHeader(const std::vector<std::uint8_t> &bytes,
                        AvgSaveHeader *out, std::string *error);

} // namespace RealLive
