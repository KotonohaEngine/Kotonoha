#include <RealLive/GanCodec.hpp>

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <utility>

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

bool parseGanBlocks(const std::vector<std::uint8_t> &bytes,
                    std::size_t startOffset, std::vector<GanBlock> *out,
                    std::string *error) {
  if (!out)
    return fail(error, "GAN blocks: missing output");
  out->clear();
  if (startOffset >= bytes.size())
    return fail(error, "GAN blocks: offset out of range");
  GanBlock current;
  for (std::size_t at = startOffset; at + 8 <= bytes.size(); at += 8) {
    const auto first = u32(bytes, at);
    const auto second = u32(bytes, at + 4);
    if (second == 999999u) {
      if (current.records.empty())
        return fail(error, "GAN blocks: empty block");
      out->push_back(std::move(current));
      current = {};
      if (out->size() >= 1024)
        break;
      continue;
    }
    current.records.emplace_back(first, second);
  }
  if (current.records.empty() && out->empty())
    return fail(error, "GAN blocks: no complete block");
  return true;
}

bool parseGanFrames(const std::vector<std::uint8_t> &bytes,
                    std::size_t startOffset, std::vector<GanFrame> *out,
                    std::string *error) {
  if (!out)
    return fail(error, "GAN frames: missing output");
  out->clear();
  if (startOffset >= bytes.size())
    return fail(error, "GAN frames: offset out of range");

  GanFrame frame;
  bool layers = false;
  for (std::size_t at = startOffset; at + 8 <= bytes.size(); at += 8) {
    const auto first = u32(bytes, at);
    const auto second = u32(bytes, at + 4);
    if (!layers) {
      if (first == 999999u) {
        layers = true;
        continue;
      }
      frame.assignments.emplace_back(first, second);
    } else {
      if (second == 999999u) {
        out->push_back(std::move(frame));
        frame = {};
        layers = false;
        if (out->size() >= 1024)
          break;
        continue;
      }
      // Second table stores (value,id); normalize to (id,value).
      frame.layers.emplace_back(second, first);
    }
  }
  if (out->empty())
    return fail(error, "GAN frames: no complete frame");
  return true;
}

GanTiming projectGanTiming(const GanHeader &header) {
  GanTiming timing;
  for (const auto &entry : header.entries) {
    switch (entry.resourceId) {
    case 30100u:
      if (entry.value < (1u << 20))
        timing.frameCount = entry.value;
      break;
    case 30101u:
      timing.hasLoopStart = entry.value != 0xffffffffu;
      timing.loopStart = entry.value;
      break;
    case 30104u:
      timing.duration = entry.value;
      break;
    case 30105u:
      timing.opacity = entry.value;
      break;
    default:
      break;
    }
  }
  return timing;
}

std::vector<std::vector<std::pair<std::uint32_t, std::uint32_t>>>
ganFrameLayers(const std::vector<GanFrame> &frames) {
  std::vector<std::vector<std::pair<std::uint32_t, std::uint32_t>>> layers;
  layers.reserve(frames.size());
  for (const auto &frame : frames) {
    std::vector<std::pair<std::uint32_t, std::uint32_t>> merged;
    merged.reserve(frame.assignments.size() + frame.layers.size());
    for (const auto &record : frame.assignments)
      merged.push_back(record);
    for (const auto &record : frame.layers)
      merged.push_back(record);
    layers.push_back(std::move(merged));
  }
  return layers;
}

std::vector<std::uint32_t> ganImageLayerIds(const GanHeader &header) {
  std::uint32_t layerCount = 0;
  for (const auto &entry : header.entries)
    if (entry.resourceId == 30000u) {
      layerCount = entry.value;
      break;
    }
  if (!layerCount || layerCount > 16)
    return {};
  std::vector<std::uint32_t> ids;
  ids.reserve(layerCount);
  for (std::uint32_t i = 0; i < layerCount; ++i)
    ids.push_back(30100u + i);
  return ids;
}

std::vector<std::vector<GanResolvedLayer>>
resolveGanLayers(const std::vector<GanFrame> &frames,
                 const std::vector<std::uint32_t> &imageIds,
                 std::size_t regionCount) {
  std::vector<std::vector<GanResolvedLayer>> resolved;
  resolved.reserve(frames.size());
  for (const auto &frame : frames) {
    std::vector<GanResolvedLayer> layers;
    for (const auto &table : {&frame.assignments, &frame.layers})
      for (const auto &record : *table) {
        if (std::find(imageIds.begin(), imageIds.end(), record.first) ==
            imageIds.end())
          continue;
        GanResolvedLayer layer;
        layer.id = record.first;
        layer.pattern = record.second;
        layer.region = record.second;
        layer.valid = record.second < regionCount;
        layers.push_back(layer);
      }
    resolved.push_back(std::move(layers));
  }
  return resolved;
}

GanCanvas composeGanFrame(const Image &image,
                          const std::vector<GanResolvedLayer> &layers,
                          std::uint32_t width, std::uint32_t height) {
  GanCanvas canvas;
  canvas.width = width;
  canvas.height = height;
  canvas.rgba.assign(std::size_t(width) * height * 4, 0);
  if (!width || !height || image.rgba.empty())
    return canvas;
  for (const auto &layer : layers) {
    if (!layer.valid || layer.region >= image.regions.size())
      continue;
    const auto &region = image.regions[layer.region];
    if (region.x2 < region.x1 || region.y2 < region.y1)
      continue;
    const std::int64_t sourceWidth =
        std::int64_t(region.x2) - region.x1 + 1;
    const std::int64_t sourceHeight =
        std::int64_t(region.y2) - region.y1 + 1;
    for (std::int64_t y = 0; y < sourceHeight; ++y) {
      const std::int64_t sourceY = std::int64_t(region.atlasY) + y;
      const std::int64_t destY = std::int64_t(region.originY) + y;
      if (sourceY < 0 || sourceY >= std::int64_t(image.height) || destY < 0 ||
          destY >= std::int64_t(height))
        continue;
      for (std::int64_t x = 0; x < sourceWidth; ++x) {
        const std::int64_t sourceX = std::int64_t(region.atlasX) + x;
        const std::int64_t destX = std::int64_t(region.originX) + x;
        if (sourceX < 0 || sourceX >= std::int64_t(image.width) || destX < 0 ||
            destX >= std::int64_t(width))
          continue;
        const std::size_t source =
            (std::size_t(sourceY) * image.width + std::size_t(sourceX)) * 4;
        const std::size_t dest =
            (std::size_t(destY) * width + std::size_t(destX)) * 4;
        if (source + 4 > image.rgba.size() || dest + 4 > canvas.rgba.size())
          continue;
        const unsigned alpha = image.rgba[source + 3];
        if (!alpha)
          continue;
        for (int channel = 0; channel < 3; ++channel) {
          const std::uint32_t blended =
              (std::uint32_t(image.rgba[source + channel]) * alpha +
               std::uint32_t(canvas.rgba[dest + channel]) * (255u - alpha)) /
              255u;
          canvas.rgba[dest + channel] = static_cast<std::uint8_t>(blended);
        }
        canvas.rgba[dest + 3] = static_cast<std::uint8_t>(
            alpha + unsigned(canvas.rgba[dest + 3]) * (255u - alpha) / 255u);
      }
    }
  }
  return canvas;
}

std::vector<GanFrameTime>
buildGanTimeline(const GanTiming &timing, std::size_t frameCount) {
  std::vector<GanFrameTime> timeline;
  if (!frameCount)
    return timeline;
  timeline.reserve(frameCount);
  // The header's frameCount is the authored loop length; parsed frames may be
  // fewer when identical poses are collapsed. Use the nominal count for the
  // time slice so playback keeps the authored duration.
  const std::uint64_t nominal = timing.frameCount ? timing.frameCount : frameCount;
  const std::uint64_t perFrame =
      timing.duration ? std::max<std::uint64_t>(1, timing.duration / nominal)
                      : 1;
  std::uint64_t cursor = 0;
  for (std::size_t i = 0; i < frameCount; ++i) {
    timeline.push_back({i, cursor, perFrame});
    cursor += perFrame;
  }
  return timeline;
}

std::vector<GanFrame> groupGanFrames(const std::vector<GanBlock> &blocks) {
  std::vector<GanFrame> frames;
  for (const auto &block : blocks) {
    GanFrame frame;
    // The first record of an assignment table is (value, resourceId); the
    // following table is (resourceId, value). Detect by the id range seen in
    // local samples (30000+ sprite ids) and keep both orders verbatim.
    bool assignments = !block.records.empty() &&
                       block.records.front().second >= 30000;
    for (const auto &record : block.records) {
      if (assignments)
        frame.assignments.push_back(record);
      else
        frame.layers.push_back(record);
    }
    frames.push_back(std::move(frame));
  }
  return frames;
}

} // namespace RealLive
