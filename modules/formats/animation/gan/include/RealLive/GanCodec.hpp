#pragma once

#include <RealLive/Images.hpp>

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

// Parse the full alternating table stream: each frame is an (id,value)
// assignment table terminated by (999999,id), followed by a (value,id) layer
// table terminated by (value,999999). Both are normalized to (id,value) in
// the returned frame, with the sentinel records excluded.
bool parseGanFrames(const std::vector<std::uint8_t> &bytes,
                    std::size_t startOffset, std::vector<GanFrame> *out,
                    std::string *error);

// Neutral timing projection from the header's numeric entries. Values are
// kept verbatim; the engine decides how to schedule the frames. 0xffffffff on
// the loop entry means "no explicit loop point".
struct GanTiming {
  std::uint32_t frameCount = 0;
  std::uint32_t loopStart = 0;
  std::uint32_t duration = 0;
  std::uint32_t opacity = 255;
  bool hasLoopStart = false;
};
GanTiming projectGanTiming(const GanHeader &header);

// Merged (id,value) layer list for each frame, in table order.
std::vector<std::vector<std::pair<std::uint32_t, std::uint32_t>>>
ganFrameLayers(const std::vector<GanFrame> &frames);

// Header entry 30000 stores the number of image layers (30100, 30101, ...).
// Those are the ids whose frame values index G00/PDT regions; the remaining
// ids carry positions/effects and are not sprite indices.
std::vector<std::uint32_t> ganImageLayerIds(const GanHeader &header);

struct GanResolvedLayer {
  std::uint32_t id = 0;
  std::uint32_t pattern = 0;
  std::size_t region = 0;
  bool valid = false;
};
// Resolves each image layer's pattern index against the decoded G00/PDT
// region count. Out-of-range patterns stay in the result with valid=false so
// the caller can report missing sprites instead of silently dropping them.
std::vector<std::vector<GanResolvedLayer>>
resolveGanLayers(const std::vector<GanFrame> &frames,
                 const std::vector<std::uint32_t> &imageIds,
                 std::size_t regionCount);

// Composes one animation frame into neutral RGBA pixels using the resolved
// G00/PDT regions. Regions are alpha-blended in layer order at their stored
// origins; invalid or out-of-bounds regions are skipped.
struct GanCanvas {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::vector<std::uint8_t> rgba;
};
GanCanvas composeGanFrame(const Image &image,
                          const std::vector<GanResolvedLayer> &layers,
                          std::uint32_t width, std::uint32_t height);

// One scheduled animation frame. The header's duration/frameCount pair gives
// the nominal time slice; actual parsed frames are looped in table order.
struct GanFrameTime {
  std::size_t frame = 0;
  std::uint64_t startMs = 0;
  std::uint64_t durationMs = 0;
};
std::vector<GanFrameTime>
buildGanTimeline(const GanTiming &timing, std::size_t frameCount);

} // namespace RealLive
