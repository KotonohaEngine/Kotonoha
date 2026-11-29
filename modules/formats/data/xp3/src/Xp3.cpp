#include <Kirikiri/Xp3.hpp>

#include <algorithm>
#include <cstring>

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

bool hasReadableIndex(const std::vector<std::uint8_t> &bytes) {
  const std::uint8_t signature[] = {0x58, 0x50, 0x33, 0x03}; // 'XP3\x03'
  const auto begin = bytes.begin();
  const auto end = bytes.end();
  return std::search(begin, end, std::begin(signature), std::end(signature)) !=
         end;
}

} // namespace Kirikiri
