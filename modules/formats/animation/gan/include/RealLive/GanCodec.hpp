#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace RealLive {

// One GAN animation control record: a value paired with a numeric resource id.
struct GanEntry {
  std::uint32_t value = 0;
  std::uint32_t resourceId = 0;
};

// Header of a RealLive .GAN character-animation container. The pixel/frame
// payload layout is intentionally not guessed; only fields that can be
// validated against local Clannad samples are exposed here.
struct GanHeader {
  std::uint32_t versionA = 0; // 0x2710
  std::uint32_t versionB = 0; // 0x2710
  std::uint32_t versionC = 0; // 0x2774
  std::uint32_t entryCount = 0;
  std::string label;
  std::size_t markerOffset = 0;
  std::uint32_t marker = 0; // 0x4e20
  std::vector<GanEntry> entries;
  std::size_t payloadOffset = 0;
};

bool parseGanHeader(const std::vector<std::uint8_t> &bytes, GanHeader *out,
                    std::string *error);

// A frame control block: u32 pairs ending with the 999999 sentinel. RealLive
// alternates "value,id" and "id,value" blocks; both are kept verbatim so the
// runtime can project them without re-reading the container.
struct GanBlock {
  std::vector<std::pair<std::uint32_t, std::uint32_t>> records;
};

bool parseGanBlocks(const std::vector<std::uint8_t> &bytes,
                    std::size_t startOffset, std::vector<GanBlock> *out,
                    std::string *error);

// One animation frame: alternating control tables terminated by the 999999
// sentinel. The numeric ids reference G00 sprite resources; no pixels are
// stored inside the GAN container itself in the local Clannad samples.
struct GanFrame {
  std::vector<std::pair<std::uint32_t, std::uint32_t>> assignments;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> layers;
};

std::vector<GanFrame>
groupGanFrames(const std::vector<GanBlock> &blocks);

} // namespace RealLive
