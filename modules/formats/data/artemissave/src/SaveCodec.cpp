#include <Artemis/SaveCodec.hpp>

#include <zlib.h>

#include <cstddef>
#include <cstring>
#include <limits>
#include <utility>

namespace Artemis {
namespace {

std::uint32_t read32(const std::vector<std::uint8_t> &bytes, std::size_t at) {
  return std::uint32_t(bytes.at(at)) |
         (std::uint32_t(bytes.at(at + 1)) << 8) |
         (std::uint32_t(bytes.at(at + 2)) << 16) |
         (std::uint32_t(bytes.at(at + 3)) << 24);
}

bool fail(std::string *error, const char *message) {
  if (error)
    *error = message;
  return false;
}

} // namespace

bool parseArtemisSave(const std::vector<std::uint8_t> &bytes,
                      ArtemisSave *out, std::string *error) {
  if (!out)
    return fail(error, "Artemis save: missing output");
  if (bytes.size() < 12)
    return fail(error, "Artemis save: truncated header");
  const std::string magic(bytes.begin(), bytes.begin() + 4);
  if (magic != "BOWG" && magic != "BOWX")
    return fail(error, "Artemis save: unknown magic");
  const auto version = read32(bytes, 4);
  const auto decoded = read32(bytes, 8);
  if (version == 0 || decoded == 0 ||
      decoded > std::numeric_limits<std::uint32_t>::max())
    return fail(error, "Artemis save: invalid header fields");

  std::vector<std::uint8_t> payload(decoded);
  z_stream stream{};
  if (inflateInit(&stream) != Z_OK)
    return fail(error, "Artemis save: inflateInit failed");
  stream.next_in = reinterpret_cast<Bytef *>(
      const_cast<std::uint8_t *>(bytes.data() + 12));
  stream.avail_in = static_cast<uInt>(bytes.size() - 12);
  stream.next_out = reinterpret_cast<Bytef *>(payload.data());
  stream.avail_out = static_cast<uInt>(payload.size());
  const int result = inflate(&stream, Z_FINISH);
  const bool ok = result == Z_STREAM_END && stream.total_out == decoded;
  inflateEnd(&stream);
  if (!ok)
    return fail(error, "Artemis save: zlib payload invalid or size mismatch");

  out->magic = magic;
  out->version = version;
  out->decodedSize = decoded;
  out->payload = std::move(payload);
  return true;
}

} // namespace Artemis
