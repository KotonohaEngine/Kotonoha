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

} // namespace RealLive
