#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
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

// One 18-byte named-directory record of the `flags=4 / marker 01 06 0b 08`
// PAK layout observed in AIR's SCRIPT.PAK.
// A raw payload descriptor from the [offset,size] table.
struct PakEntry {
  std::uint32_t offset = 0;
  std::uint32_t size = 0;
};

// Finds the longest valid run of little-endian [offset,size] pairs between
// 0x20 and 0x200. Offsets must be non-decreasing and payloads must fit inside
// `totalSize`; the header count is treated as a hint, not an authority.
std::vector<PakEntry> findPakEntries(const std::vector<std::uint8_t> &bytes,
                                     std::uint64_t totalSize);

// Copies one payload out of a fully materialized archive. Returns an empty
// vector for out-of-range descriptors; no decompression is performed here.
std::vector<std::uint8_t>
extractPakEntry(const std::vector<std::uint8_t> &bytes, const PakEntry &entry);

// Extracts one payload and, when its RealLive script header declares a
// compressed section, runs the shared XOR/LZSS decoder. Returns nullopt only
// when a compressed payload is corrupt; uncompressed payloads are returned
// verbatim.
std::optional<std::vector<std::uint8_t>>
decodePakEntry(const std::vector<std::uint8_t> &bytes, const PakEntry &entry);

struct PakNamedEntry {
  std::uint16_t sequence = 0;   // [+4] increments with the resource id
  std::uint16_t resourceId = 0; // [+6] 1-based id
  std::string name;             // [+10] 8-byte NUL-padded ASCII name
};

// Scans consecutive 18-byte records from `tableOffset` until an invalid
// record is found or `maxEntries` is reached. Pure stdlib.
std::vector<PakNamedEntry>
parsePakNamedDirectory(const std::vector<std::uint8_t> &bytes,
                       std::size_t tableOffset, std::size_t maxEntries);

} // namespace RealLive
