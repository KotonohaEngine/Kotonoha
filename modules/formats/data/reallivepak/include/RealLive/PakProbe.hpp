#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace RealLive {

// Header common to the RealLive PAK archives shipped with the AIR Steam build.
// The directory layout beyond the 32-byte header is deliberately NOT guessed:
// only fields that can be validated against the local retail samples are
// exposed here. Adding extraction requires a fully proven entry table.
struct PakHeader {
  std::uint32_t dataOffset = 0; // [0x00] start of the data section
  std::uint32_t entryCount = 0; // [0x04] number of indexed resources
  std::uint32_t baseId = 0;     // [0x08] first numeric resource id (0 if named)
  std::uint32_t flags = 0;      // [0x0C] archive layout selector
  std::array<std::uint8_t, 4> marker{}; // version/type marker at 0x20
};

// Returns a header only when the first 32 bytes are internally consistent and
// fit inside `bytes`. Pure stdlib; no files, no engine types.
// `totalSize` is the full archive size; it may exceed `bytes.size()` because
// only the first 32 bytes need to be materialized. Zero means bytes.size().
std::optional<PakHeader> parsePakHeader(const std::vector<std::uint8_t> &bytes,
                                        std::uint64_t totalSize = 0);

} // namespace RealLive
