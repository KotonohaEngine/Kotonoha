#include <MpegPs/Container.hpp>

#include <algorithm>

namespace MpegPs {
namespace {

bool fail(std::string *error, const char *message) {
  if (error)
    *error = message;
  return false;
}

} // namespace

bool isProgramStream(const std::vector<std::uint8_t> &bytes) {
  return bytes.size() >= 14 && bytes[0] == 0 && bytes[1] == 0 &&
         bytes[2] == 1 && bytes[3] == 0xBA;
}

bool parseHeader(const std::vector<std::uint8_t> &bytes, ContainerInfo *out,
                 std::string *error) {
  if (!out)
    return fail(error, "MPEG-PS: missing output");
  if (!isProgramStream(bytes))
    return fail(error, "MPEG-PS: missing pack start code");
  if (bytes[4] & 0x80u) {
    // MPEG-2 pack header: 6 SCR bytes followed by program mux rate.
    const std::uint64_t high = (std::uint64_t(bytes[4]) >> 3) & 7u;
    const std::uint64_t low =
        ((std::uint64_t(bytes[4]) & 3u) << 28) |
        (std::uint64_t(bytes[5]) << 20) |
        ((std::uint64_t(bytes[6]) >> 3) << 15) |
        ((std::uint64_t(bytes[6]) & 3u) << 13) |
        (std::uint64_t(bytes[7]) << 5) | (std::uint64_t(bytes[8]) >> 3);
    out->systemClock = (high << 30) | low;
    out->muxRate = (std::uint32_t(bytes[9] & 0x7fu) << 15) |
                   (std::uint32_t(bytes[10]) << 7) |
                   (std::uint32_t(bytes[11] >> 1));
  }
  out->hasSystemHeader = false;
  out->streams.clear();

  // The system header normally follows the pack header; accept a small gap so
  // private headers or padding between them do not hide the stream table.
  std::size_t systemAt = 0;
  for (std::size_t p = 12; p + 6 <= std::min<std::size_t>(bytes.size(), 64);
       ++p) {
    if (bytes[p] == 0 && bytes[p + 1] == 0 && bytes[p + 2] == 1 &&
        bytes[p + 3] == 0xBB) {
      systemAt = p;
      break;
    }
  }
  if (!systemAt)
    return true;

  const std::size_t length = (std::size_t(bytes[systemAt + 4]) << 8) |
                             std::size_t(bytes[systemAt + 5]);
  const std::size_t begin = systemAt + 6;
  const std::size_t end = std::min(bytes.size(), begin + length);
  if (end <= begin)
    return fail(error, "MPEG-PS: truncated system header");
  out->hasSystemHeader = true;
  for (std::size_t p = begin + 4; p + 2 < end;) {
    const std::uint8_t id = bytes[p];
    if (id < 0x80u) {
      ++p;
      continue;
    }
    StreamId stream;
    stream.id = id;
    stream.video = (id & 0xf0u) == 0xe0u;
    stream.audio = (id & 0xe0u) == 0xc0u;
    out->streams.push_back(stream);
    const std::size_t streamLength =
        (std::size_t(bytes[p + 1]) << 8) | std::size_t(bytes[p + 2]);
    p += 3 + streamLength;
  }
  return true;
}

} // namespace MpegPs
