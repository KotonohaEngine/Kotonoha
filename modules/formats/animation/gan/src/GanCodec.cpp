#include <RealLive/GanCodec.hpp>

#include <algorithm>
#include <cstddef>

namespace RealLive {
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

bool parseGanHeader(const std::vector<std::uint8_t> &bytes, GanHeader *out,
                    std::string *error) {
  if (!out)
    return fail(error, "GAN: missing output");
  if (bytes.size() < 0x30)
    return fail(error, "GAN: truncated header");
  out->versionA = u32(bytes, 0);
  out->versionB = u32(bytes, 4);
  out->versionC = u32(bytes, 8);
  out->entryCount = u32(bytes, 0x0c);
  if (out->versionA != 0x2710u || out->versionB != 0x2710u ||
      out->versionC != 0x2774u)
    return fail(error, "GAN: unexpected version fields");
  if (out->entryCount == 0 || out->entryCount > 100000)
    return fail(error, "GAN: invalid entry count");

  std::string label;
  for (std::size_t p = 0x10; p < bytes.size() && p < 0x30; ++p) {
    const auto ch = bytes[p];
    if (ch == 0)
      break;
    if (ch < 0x20 || ch > 0x7e)
      return fail(error, "GAN: invalid label byte");
    label.push_back(static_cast<char>(ch));
  }
  if (label.empty())
    return fail(error, "GAN: empty label");
  out->label = label;

  // The version marker follows the label; its byte alignment varies between
  // files, so search a short bounded window instead of assuming 4-byte padding.
  out->markerOffset = 0;
  for (std::size_t p = 0x10 + label.size() + 1;
       p + 4 <= bytes.size() && p <= 0x30; ++p) {
    if (u32(bytes, p) == 0x4e20u) {
      out->markerOffset = p;
      break;
    }
  }
  if (!out->markerOffset)
    return fail(error, "GAN: version marker not found");
  out->marker = 0x4e20u;

  const auto table = out->markerOffset + 4;
  if (table + 8 * std::size_t(out->entryCount) > bytes.size())
    return fail(error, "GAN: truncated entry table");
  out->entries.clear();
  out->entries.reserve(out->entryCount);
  for (std::uint32_t i = 0; i < out->entryCount; ++i)
    out->entries.push_back(
        {u32(bytes, table + 8 * i), u32(bytes, table + 8 * i + 4)});
  out->payloadOffset = table + 8 * std::size_t(out->entryCount);
  return true;
}

} // namespace RealLive
