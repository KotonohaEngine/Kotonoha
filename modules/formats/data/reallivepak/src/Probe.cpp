#include <RealLive/PakProbe.hpp>

#include <cstddef>
#include <initializer_list>
#include <limits>

namespace RealLive {
namespace {

std::uint32_t u32(const std::vector<std::uint8_t> &b, std::size_t p) {
  return std::uint32_t(b.at(p)) | (std::uint32_t(b.at(p + 1)) << 8) |
         (std::uint32_t(b.at(p + 2)) << 16) |
         (std::uint32_t(b.at(p + 3)) << 24);
}

} // namespace

std::optional<PakHeader>
parsePakHeader(const std::vector<std::uint8_t> &bytes,
               std::uint64_t totalSize) {
  if (bytes.size() < 36)
    return std::nullopt;
  PakHeader out;
  out.dataOffset = u32(bytes, 0x00);
  out.entryCount = u32(bytes, 0x04);
  out.baseId = u32(bytes, 0x08);
  out.flags = u32(bytes, 0x0C);
  // The version/type marker sits at 0x20 in every local sample.
  for (std::size_t i = 0; i < out.marker.size(); ++i)
    out.marker[i] = bytes[0x20 + i];
  if ((out.marker[0] != 1 && out.marker[0] != 2) || out.marker[1] != 0x06)
    return std::nullopt;

  // The data section must start inside the file and after the 32-byte header.
  const auto archiveSize = totalSize ? totalSize : bytes.size();
  if (out.dataOffset < 32 || out.dataOffset > archiveSize ||
      out.entryCount == 0 || out.entryCount > 1000000)
    return std::nullopt;
  return out;
}

} // namespace RealLive
