#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace RealLive {

// One size entry of a FONT__INFO.PAK / FONTZC__INFO.PAK table. `sector` is in
// 2048-byte units; `glyphSlots` maps BMP codepoints to atlas slot indices.
struct FontSizeInfo {
  std::uint32_t sector = 0;
  std::uint32_t byteLength = 0;
  std::size_t offset = 0;
  std::uint16_t slotCount = 0;
  std::vector<std::uint16_t> glyphSlots;
};

struct FontInfo {
  std::vector<FontSizeInfo> sizes;
};

bool parseFontInfo(const std::vector<std::uint8_t> &bytes, FontInfo *out,
                   std::string *error);

} // namespace RealLive
