#include <Kirikiri/Xp3.hpp>

#include <algorithm>
#include <cstring>
#include <utility>

namespace Kirikiri {
namespace {

bool fail(std::string *error, const char *message) {
  if (error)
    *error = message;
  return false;
}

} // namespace

bool parseXp3Header(const std::vector<std::uint8_t> &bytes, Xp3Header *out,
                    std::string *error) {
  if (!out)
    return fail(error, "XP3: missing output");
  if (bytes.size() < 8)
    return fail(error, "XP3: truncated header");
  static constexpr std::uint8_t kStandardMagic[] = {
      'X', 'P', '3', 0x0d, 0x0a, 0x1a, 0x0a, 0x00};
  std::copy_n(bytes.begin(), out->magic.size(), out->magic.begin());
  out->standardMagic = std::equal(out->magic.begin(), out->magic.end(),
                                  std::begin(kStandardMagic));
  if (bytes[0] != 'X' || bytes[1] != 'P' || bytes[2] != '3' ||
      bytes[3] != 0x0d || bytes[4] != 0x0a)
    return fail(error, "XP3: not an XP3 container");
  out->fileSize = bytes.size();
  return true;
}

namespace {

std::uint64_t le64(const std::vector<std::uint8_t> &b, std::size_t p) {
  std::uint64_t value = 0;
  for (std::size_t i = 0; i < 8; ++i)
    value |= std::uint64_t(b[p + i]) << (8 * i);
  return value;
}

std::uint32_t le32(const std::vector<std::uint8_t> &b, std::size_t p) {
  return std::uint32_t(b[p]) | (std::uint32_t(b[p + 1]) << 8) |
         (std::uint32_t(b[p + 2]) << 16) |
         (std::uint32_t(b[p + 3]) << 24);
}

} // namespace

bool hasReadableIndex(const std::vector<std::uint8_t> &bytes) {
  const std::uint8_t signature[] = {0x58, 0x50, 0x33, 0x03}; // 'XP3\x03'
  return std::search(bytes.begin(), bytes.end(), std::begin(signature),
                     std::end(signature)) != bytes.end();
}

bool recoverXp3Directory(const std::vector<std::uint8_t> &bytes,
                         Xp3Directory *out, std::string *error) {
  if (!out)
    return fail(error, "XP3: missing directory output");
  const std::uint8_t signature[] = {0x58, 0x50, 0x33, 0x03};
  const auto found = std::search(bytes.begin(), bytes.end(),
                                 std::begin(signature), std::end(signature));
  if (found == bytes.end())
    return fail(error, "XP3: no readable index chunk");
  const std::size_t at = static_cast<std::size_t>(found - bytes.begin());
  if (at + 16 > bytes.size())
    return fail(error, "XP3: truncated index header");
  const std::uint64_t chunk = le32(bytes, at + 4);
  if (!chunk || at + 8 + chunk > bytes.size())
    return fail(error, "XP3: index chunk exceeds file");
  const std::uint64_t count = le64(bytes, at + 8);
  if (count > 1000000)
    return fail(error, "XP3: unreasonable entry count");
  out->entryCount = count;
  out->entries.clear();
  out->entries.reserve(static_cast<std::size_t>(count));
  const std::size_t end = at + 8 + static_cast<std::size_t>(chunk);
  std::size_t p = at + 16;
  for (std::uint64_t i = 0; i < count; ++i) {
    if (p + 27 > end)
      return fail(error, "XP3: truncated index entry");
    Xp3Entry entry;
    entry.flags = le32(bytes, p);
    entry.offset = le64(bytes, p + 4);
    entry.packedSize = le64(bytes, p + 12);
    entry.logicalSize = le64(bytes, p + 20);
    p += 28;
    if (p + 2 > end)
      return fail(error, "XP3: truncated entry name length");
    const std::uint16_t nameLen =
        static_cast<std::uint16_t>(bytes[p] | (std::uint16_t(bytes[p + 1]) << 8));
    p += 2;
    if (p + nameLen > end)
      return fail(error, "XP3: truncated entry name");
    entry.name.assign(bytes.begin() + static_cast<std::ptrdiff_t>(p),
                      bytes.begin() + static_cast<std::ptrdiff_t>(p + nameLen));
    p += nameLen;
    if (entry.offset + entry.packedSize > bytes.size())
      return fail(error, "XP3: entry range exceeds file");
    out->entries.push_back(std::move(entry));
  }
  return true;
}

} // namespace Kirikiri
