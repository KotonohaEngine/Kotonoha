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
  std::uint16_t fontSize = 0;
  std::uint16_t slotCount = 0;
  std::vector<std::uint16_t> glyphSlots;
};

struct FontInfo {
  std::vector<FontSizeInfo> sizes;
};

bool parseFontInfo(const std::vector<std::uint8_t> &bytes, FontInfo *out,
                   std::string *error);

// Directory of a FONT*.PAK / FONTZC*.PAK archive: fixed 2048-byte sectors
// followed by NUL-terminated strike names. Entries are whole strikes, not
// individual glyphs.
struct FontDirectoryEntry {
  std::uint64_t offset = 0;
  std::uint32_t byteLength = 0;
  std::string name;
};
struct FontDirectory {
  std::uint32_t discriminator = 0;
  std::uint32_t count = 0;
  std::vector<FontDirectoryEntry> entries;
};
bool parseFontDirectory(const std::vector<std::uint8_t> &bytes,
                        FontDirectory *out, std::string *error);

// Verified from all 13 local FONT__INFO sizes: 100 columns, pitch fontSize+1
// and an origin of (0,0) place every decoded U+3042 glyph inside its cell with
// a consistent 1-3 px inset. The typographic baseline is still not proven.
constexpr std::uint16_t kCz2Columns = 100;
constexpr std::uint32_t kCz2OriginX = 0;
constexpr std::uint32_t kCz2OriginY = 0;

// Crops one CZ2 atlas slot into a standalone RGBA glyph.
struct GlyphBitmap {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::vector<std::uint8_t> rgba;
};
bool composeCz2Glyph(const std::vector<std::uint8_t> &atlasRgba,
                     std::uint32_t atlasWidth, std::uint32_t atlasHeight,
                     std::uint16_t slot, std::uint16_t fontSize,
                     std::uint16_t columns, std::uint32_t originX,
                     std::uint32_t originY, GlyphBitmap *out,
                     std::string *error);

} // namespace RealLive
