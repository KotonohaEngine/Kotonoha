#include <RealLive/FontInfo.hpp>

#include <algorithm>

namespace RealLive {
namespace {

std::uint32_t u32(const std::vector<std::uint8_t> &b, std::size_t p) {
  return std::uint32_t(b[p]) | (std::uint32_t(b[p + 1]) << 8) |
         (std::uint32_t(b[p + 2]) << 16) |
         (std::uint32_t(b[p + 3]) << 24);
}

std::uint16_t u16(const std::vector<std::uint8_t> &b, std::size_t p) {
  return std::uint16_t(b[p] | (std::uint16_t(b[p + 1]) << 8));
}

bool fail(std::string *error, const char *message) {
  if (error)
    *error = message;
  return false;
}

} // namespace

bool parseFontInfo(const std::vector<std::uint8_t> &bytes, FontInfo *out,
                   std::string *error) {
  if (!out)
    return fail(error, "FontInfo: missing output");
  if (bytes.size() < 0x2c)
    return fail(error, "FontInfo: truncated header");
  const std::uint32_t sizeCount = u32(bytes, 4);
  if (!sizeCount || sizeCount > 256)
    return fail(error, "FontInfo: invalid size count");
  if (std::uint64_t(0x2c) + std::uint64_t(sizeCount) * 8 > bytes.size())
    return fail(error, "FontInfo: truncated size table");

  out->sizes.clear();
  out->sizes.reserve(sizeCount);
  for (std::uint32_t i = 0; i < sizeCount; ++i) {
    const std::size_t record = 0x2c + std::size_t(i) * 8;
    const std::uint32_t sector = u32(bytes, record);
    const std::uint32_t length = u32(bytes, record + 4);
    constexpr std::uint64_t kSectorSize = 2048;
    const std::uint64_t offset = std::uint64_t(sector) * kSectorSize;
    if (!sector || !length || offset + 8 > bytes.size())
      return fail(error, "FontInfo: invalid size payload");
    if (offset + length > bytes.size())
      return fail(error, "FontInfo: payload exceeds file");
    FontSizeInfo info;
    info.sector = sector;
    info.byteLength = length;
    info.offset = static_cast<std::size_t>(offset);
    info.fontSize = u16(bytes, info.offset);
    info.slotCount = u16(bytes, info.offset + 6);
    const std::size_t tableOffset = 8 + std::size_t(3) * info.slotCount;
    if (!info.slotCount ||
        tableOffset + 65536ull * 2 > info.byteLength)
      return fail(error, "FontInfo: truncated glyph table");
    info.glyphSlots.resize(65536);
    const std::size_t base = info.offset + tableOffset;
    for (std::size_t cp = 0; cp < 65536; ++cp)
      info.glyphSlots[cp] = u16(bytes, base + cp * 2);
    out->sizes.push_back(std::move(info));
  }
  return true;
}

bool parseFontDirectory(const std::vector<std::uint8_t> &bytes,
                        FontDirectory *out, std::string *error) {
  if (!out)
    return fail(error, "FontInfo: missing directory output");
  if (bytes.size() < 0x2c)
    return fail(error, "FontInfo: truncated directory header");
  const std::uint32_t unit = u32(bytes, 0);
  const std::uint32_t count = u32(bytes, 4);
  if (unit != 2048 || !count || count > 256)
    return fail(error, "FontInfo: unsupported directory layout");
  const std::uint32_t namesEnd = u32(bytes, 0x24);
  const std::uint32_t namesStart = u32(bytes, 0x28);
  if (namesStart != 0x2c + count * 8 || namesEnd < namesStart ||
      namesEnd > bytes.size())
    return fail(error, "FontInfo: invalid directory names range");

  out->discriminator = u32(bytes, 8);
  out->count = count;
  out->entries.clear();
  out->entries.reserve(count);
  std::uint64_t previousEnd = 0;
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::size_t record = 0x2c + std::size_t(i) * 8;
    const std::uint32_t sector = u32(bytes, record);
    const std::uint32_t length = u32(bytes, record + 4);
    const std::uint64_t offset = std::uint64_t(sector) * unit;
    if (!sector || !length || offset < previousEnd ||
        offset + length > bytes.size())
      return fail(error, "FontInfo: invalid directory entry range");
    previousEnd = offset + length;
    out->entries.push_back({offset, length, {}});
  }
  std::size_t cursor = namesStart;
  for (std::uint32_t i = 0; i < count; ++i) {
    const auto end = std::find(bytes.begin() + static_cast<std::ptrdiff_t>(cursor),
                               bytes.begin() + static_cast<std::ptrdiff_t>(namesEnd),
                               0);
    if (end == bytes.begin() + static_cast<std::ptrdiff_t>(namesEnd))
      return fail(error, "FontInfo: missing strike name");
    out->entries[i].name.assign(
        bytes.begin() + static_cast<std::ptrdiff_t>(cursor), end);
    cursor = static_cast<std::size_t>(end - bytes.begin()) + 1;
  }
  return true;
}

bool composeCz2Glyph(const std::vector<std::uint8_t> &atlasRgba,
                     std::uint32_t atlasWidth, std::uint32_t atlasHeight,
                     std::uint16_t slot, std::uint16_t fontSize,
                     std::uint16_t columns, std::uint32_t originX,
                     std::uint32_t originY, GlyphBitmap *out,
                     std::string *error) {
  if (!out)
    return fail(error, "FontInfo: missing glyph output");
  if (!fontSize || !columns || slot >= columns * 1024u)
    return fail(error, "FontInfo: invalid glyph geometry");
  const std::uint32_t pitch = std::uint32_t(fontSize) + 1;
  const std::uint64_t x = std::uint64_t(slot % columns) * pitch + originX;
  const std::uint64_t y = std::uint64_t(slot / columns) * pitch + originY;
  if (x + fontSize > atlasWidth || y + fontSize > atlasHeight)
    return fail(error, "FontInfo: glyph outside atlas");
  out->width = fontSize;
  out->height = fontSize;
  out->rgba.resize(std::size_t(fontSize) * fontSize * 4);
  for (std::uint32_t row = 0; row < fontSize; ++row) {
    const std::size_t source =
        (static_cast<std::size_t>(y + row) * atlasWidth + x) * 4;
    const std::size_t destination = std::size_t(row) * fontSize * 4;
    std::copy_n(atlasRgba.begin() + static_cast<std::ptrdiff_t>(source),
                std::size_t(fontSize) * 4,
                out->rgba.begin() + static_cast<std::ptrdiff_t>(destination));
  }
  return true;
}

} // namespace RealLive
