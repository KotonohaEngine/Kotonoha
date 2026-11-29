#include <RealLive/PakProbe.hpp>
#include <RealLive/Compression.hpp>

#include <cstddef>
#include <initializer_list>
#include <limits>
#include <utility>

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

std::vector<std::uint8_t>
extractPakEntry(const std::vector<std::uint8_t> &bytes, const PakEntry &entry) {
  if (entry.offset > bytes.size() || entry.size > bytes.size() - entry.offset)
    return {};
  const auto begin = bytes.begin() + static_cast<std::ptrdiff_t>(entry.offset);
  return std::vector<std::uint8_t>(
      begin, begin + static_cast<std::ptrdiff_t>(entry.size));
}

std::optional<std::vector<std::uint8_t>>
decodePakEntry(const std::vector<std::uint8_t> &bytes, const PakEntry &entry) {
  auto payload = extractPakEntry(bytes, entry);
  if (payload.size() < 0x2C)
    return payload;
  const auto decoded = u32(payload, 0x24);
  const auto compressed = u32(payload, 0x28);
  constexpr std::uint32_t kMaxDecoded = 256u * 1024u * 1024u;
  if (decoded == 0 || decoded > kMaxDecoded || compressed == 0 ||
      compressed > payload.size())
    return payload; // uncompressed scene bytecode
  try {
    return RealLive::decompressRl(payload, decoded);
  } catch (const std::runtime_error &) {
    return std::nullopt;
  }
}

std::vector<PakEntry>
findPakEntries(const std::vector<std::uint8_t> &bytes,
               std::uint64_t totalSize) {
  std::vector<PakEntry> best;
  for (std::size_t start = 0x20; start + 8 <= bytes.size() && start <= 0x200;
       start += 4) {
    std::vector<PakEntry> run;
    std::uint32_t previous = 0;
    for (std::size_t p = start; p + 8 <= bytes.size(); p += 8) {
      const auto offset = u32(bytes, p);
      const auto size = u32(bytes, p + 4);
      if (offset < 32 || offset > totalSize || size == 0 ||
          static_cast<std::uint64_t>(offset) + size > totalSize ||
          (!run.empty() && offset < previous))
        break;
      previous = offset;
      run.push_back({offset, size});
    }
    if (run.size() > best.size())
      best = std::move(run);
  }
  return best;
}

std::vector<PakNamedEntry>
parsePakNamedDirectory(const std::vector<std::uint8_t> &bytes,
                       std::size_t tableOffset, std::size_t maxEntries) {
  std::vector<PakNamedEntry> result;
  for (std::size_t i = 0; i < maxEntries; ++i) {
    const auto p = tableOffset + i * 18;
    if (p + 18 > bytes.size() || u32(bytes, p) != 0x01000011u ||
        bytes[p + 8] != 0xFA || bytes[p + 9] != 0xFF)
      break;
    PakNamedEntry entry;
    entry.sequence = static_cast<std::uint16_t>(bytes[p + 4] |
                                                (bytes[p + 5] << 8));
    entry.resourceId = static_cast<std::uint16_t>(bytes[p + 6] |
                                                  (bytes[p + 7] << 8));
    std::string name;
    for (std::size_t c = 0; c < 8 && bytes[p + 10 + c] != 0; ++c) {
      const auto ch = bytes[p + 10 + c];
      if (ch < 0x20 || ch > 0x7E)
        break;
      name.push_back(static_cast<char>(ch));
    }
    if (name.empty())
      break;
    entry.name = std::move(name);
    result.push_back(std::move(entry));
  }
  return result;
}

} // namespace RealLive
