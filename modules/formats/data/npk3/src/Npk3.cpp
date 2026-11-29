#include <NitroPak/Npk3.hpp>

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace NitroPak {
namespace {

std::uint32_t u32(const std::vector<std::uint8_t> &b, std::size_t p) {
  return std::uint32_t(b[p]) | (std::uint32_t(b[p + 1]) << 8) |
         (std::uint32_t(b[p + 2]) << 16) |
         (std::uint32_t(b[p + 3]) << 24);
}

bool fail(std::string *error, const char *message) {
  if (error)
    *error = message;
  return false;
}

} // namespace

bool parseNpk3Header(const std::vector<std::uint8_t> &bytes,
                     Npk3Header *out, std::string *error) {
  if (!out)
    return fail(error, "NPK3: missing output");
  if (bytes.size() < 32)
    return fail(error, "NPK3: truncated header");
  if (std::memcmp(bytes.data(), "NPK3", 4) != 0)
    return fail(error, "NPK3: bad magic");
  out->version = u32(bytes, 4);
  if (out->version != 1)
    return fail(error, "NPK3: unsupported version");
  std::copy_n(bytes.begin() + 8, out->key.size(), out->key.begin());
  out->entryCount = u32(bytes, 24);
  out->tableSize = u32(bytes, 28);
  if (!out->entryCount || out->entryCount > 1000000)
    return fail(error, "NPK3: invalid entry count");
  if (!out->tableSize || out->tableSize > 256u * 1024u * 1024u)
    return fail(error, "NPK3: invalid table size");
  out->tableOffset = 32;
  if (std::uint64_t(out->tableOffset) + out->tableSize > bytes.size())
    return fail(error, "NPK3: table exceeds available bytes");
  out->dataOffset = out->tableOffset + out->tableSize;
  return true;
}

} // namespace NitroPak
