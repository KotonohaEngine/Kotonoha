#include <Kirikiri/Tjs2100.hpp>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace Kirikiri {
namespace {

std::uint32_t u32(const std::vector<std::uint8_t> &b, std::size_t p) {
  return std::uint32_t(b[p]) | (std::uint32_t(b[p + 1]) << 8) |
         (std::uint32_t(b[p + 2]) << 16) | (std::uint32_t(b[p + 3]) << 24);
}

bool fail(std::string *error, const char *message) {
  if (error)
    *error = message;
  return false;
}

} // namespace

bool parseTjs2100(const std::vector<std::uint8_t> &bytes, TjsCompiled *out,
                  std::string *error) {
  if (!out)
    return fail(error, "TJS2100: missing output");
  if (bytes.size() < 12)
    return fail(error, "TJS2100: truncated header");
  static constexpr char kMagic[] = "TJS2100";
  for (std::size_t i = 0; i < 8; ++i)
    if (bytes[i] != static_cast<std::uint8_t>(kMagic[i]))
      return fail(error, "TJS2100: bad magic");
  out->declaredSize = u32(bytes, 8);
  if (out->declaredSize < 12 || out->declaredSize > bytes.size())
    return fail(error, "TJS2100: declared size out of range");

  out->chunks.clear();
  std::size_t at = 12;
  while (at + 8 <= out->declaredSize) {
    std::string tag;
    for (std::size_t i = 0; i < 4; ++i) {
      const auto ch = bytes[at + i];
      if (ch < 0x20 || ch > 0x7e)
        return fail(error, "TJS2100: invalid chunk tag");
      tag.push_back(static_cast<char>(ch));
    }
    const auto size = u32(bytes, at + 4);
    at += 8;
    if (size > out->declaredSize - at)
      return fail(error, "TJS2100: chunk exceeds declared size");
    TjsChunk chunk;
    chunk.tag = std::move(tag);
    chunk.payload.assign(bytes.begin() + static_cast<std::ptrdiff_t>(at),
                         bytes.begin() + static_cast<std::ptrdiff_t>(at + size));
    out->chunks.push_back(std::move(chunk));
    at += size;
  }
  if (out->chunks.empty())
    return fail(error, "TJS2100: no chunks");
  return true;
}

} // namespace Kirikiri
