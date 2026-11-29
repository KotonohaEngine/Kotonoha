#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace MpegPs {

// Neutral view of an MPEG-2 program stream (the container used by NitroSystem
// .ngs movies). No decoding and no engine types: only the headers needed to
// identify the container and its elementary streams.
struct StreamId {
  std::uint8_t id = 0;
  bool video = false;
  bool audio = false;
};

struct ContainerInfo {
  std::uint64_t systemClock = 0;
  std::uint32_t muxRate = 0;
  bool hasSystemHeader = false;
  std::vector<StreamId> streams;
};

bool isProgramStream(const std::vector<std::uint8_t> &bytes);

bool parseHeader(const std::vector<std::uint8_t> &bytes, ContainerInfo *out,
                 std::string *error);

} // namespace MpegPs
