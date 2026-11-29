#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Artemis {

// BOWG (global/route progress) and BOWX (system settings) retail save files
// used by Artemis Engine titles such as NUKITASHI.
struct ArtemisSave {
  std::string magic;            // "BOWG" or "BOWX"
  std::uint32_t version = 0;    // little-endian, 0x3eb in the local samples
  std::uint32_t decodedSize = 0;// length of the zlib-inflated payload
  std::vector<std::uint8_t> payload;
};

// Parses the 12-byte header and inflates the remaining zlib stream into
// `decodedSize` bytes. Returns false with a human-readable error on invalid
// headers, truncated streams or size mismatches. Pure byte-format module;
// no engine types or game data.
bool parseArtemisSave(const std::vector<std::uint8_t> &bytes,
                      ArtemisSave *out, std::string *error);

} // namespace Artemis
