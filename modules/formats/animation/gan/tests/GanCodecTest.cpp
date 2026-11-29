// Synthetic GAN header plus optional local Clannad samples.
#include <RealLive/GanCodec.hpp>
#include <RealLive/Images.hpp>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool value, const std::string &message) {
  if (!value)
    throw std::runtime_error(message);
}

std::vector<std::uint8_t> build() {
  std::vector<std::uint8_t> bytes(0x60, 0);
  const std::uint32_t fields[] = {0x2710u, 0x2710u, 0x2774u, 2u};
  for (std::size_t i = 0; i < 4; ++i)
    for (std::size_t b = 0; b < 4; ++b)
      bytes[4 * i + b] = static_cast<std::uint8_t>(fields[i] >> (8 * b));
  const std::string label = "SYNTH";
  for (std::size_t i = 0; i < label.size(); ++i)
    bytes[0x10 + i] = static_cast<std::uint8_t>(label[i]);
  const std::size_t marker = 0x16;
  bytes[marker + 0] = 0x20;
  bytes[marker + 1] = 0x4e;
  const std::uint32_t values[] = {2u, 30000u, 51u, 30100u};
  for (std::size_t i = 0; i < 4; ++i)
    for (std::size_t b = 0; b < 4; ++b)
      bytes[marker + 4 + 4 * i + b] =
          static_cast<std::uint8_t>(values[i] >> (8 * b));
  return bytes;
}

void localSample(const char *path) {
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    std::cerr << "[SKIP] GAN sample not available: " << path << "\n";
    return;
  }
  const std::vector<std::uint8_t> bytes(
      (std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  RealLive::GanHeader header;
  std::string error;
  require(RealLive::parseGanHeader(bytes, &header, &error),
          "local GAN must parse: " + error);
  require(header.entries.size() == header.entryCount,
          "local GAN entry count must match the header");
  std::vector<RealLive::GanBlock> blocks;
  require(RealLive::parseGanBlocks(bytes, header.payloadOffset, &blocks,
                                   &error),
          "local GAN frame blocks must parse: " + error);
  require(!blocks.empty(), "local GAN must contain at least one frame block");
  const auto frames = RealLive::groupGanFrames(blocks);
  require(frames.size() == blocks.size(),
          "every GAN block must become one animation frame");
  std::size_t records = 0;
  for (const auto &frame : frames)
    records += frame.assignments.size() + frame.layers.size();
  require(records > 0, "local GAN frames must carry control records");
  std::vector<RealLive::GanFrame> parsedFrames;
  require(RealLive::parseGanFrames(bytes, header.payloadOffset, &parsedFrames,
                                   &error),
          "local GAN alternating frame tables must parse: " + error);
  std::size_t parsedRecords = 0;
  for (const auto &frame : parsedFrames) {
    parsedRecords += frame.assignments.size() + frame.layers.size();
    for (const auto &record : frame.assignments)
      require(record.first >= 30000,
              "assignment table must be normalized to (id,value)");
    for (const auto &record : frame.layers)
      require(record.first >= 30000,
              "layer table must be normalized to (id,value)");
  }
  require(!parsedFrames.empty() && parsedRecords > 0,
          "local GAN must carry normalized animation frames");
  const auto timing = RealLive::projectGanTiming(header);
  const auto layers = RealLive::ganFrameLayers(parsedFrames);
  require(layers.size() == parsedFrames.size() && !layers.front().empty(),
          "GAN layer projection must cover every frame");
  const auto imageIds = RealLive::ganImageLayerIds(header);
  require(imageIds.size() == 2 && imageIds[0] == 30100u &&
              imageIds[1] == 30101u,
          "GAN image layer ids must come from header entry 30000");
  const auto resolved =
      RealLive::resolveGanLayers(parsedFrames, imageIds, 64);
  require(resolved.size() == parsedFrames.size(),
          "GAN sprite resolution must cover every frame");
  std::size_t validSprites = 0;
  for (const auto &layers : resolved)
    for (const auto &layer : layers)
      if (layer.valid)
        ++validSprites;
  require(validSprites > 0, "GAN frames must resolve G00 sprite patterns");
  if (const char *g00Path = std::getenv("GAN_G00_SAMPLE")) {
    std::ifstream imageFile(g00Path, std::ios::binary);
    if (imageFile) {
      const std::vector<std::uint8_t> imageBytes(
          (std::istreambuf_iterator<char>(imageFile)),
          std::istreambuf_iterator<char>());
      const auto image = RealLive::decodeG00(imageBytes);
      const auto decoded = RealLive::resolveGanLayers(
          parsedFrames, imageIds, image.regions.size());
      std::size_t decodedSprites = 0;
      for (const auto &layers : decoded)
        for (const auto &layer : layers)
          if (layer.valid)
            ++decodedSprites;
      const auto canvas = RealLive::composeGanFrame(
          image, decoded.front(), image.sourceWidth ? image.sourceWidth
                                                    : image.width,
          image.sourceHeight ? image.sourceHeight : image.height);
      std::size_t painted = 0;
      for (std::size_t p = 3; p < canvas.rgba.size(); p += 4)
        if (canvas.rgba[p])
          ++painted;
      require(painted > 0, "composed GAN frame must contain visible pixels");
      std::cout << "GAN G00 regions=" << image.regions.size()
                << " resolved=" << decodedSprites << " painted=" << painted
                << " canvas=" << canvas.width << "x" << canvas.height << "\n";
    }
  }
  const auto timeline = RealLive::buildGanTimeline(timing, parsedFrames.size());
  require(timeline.size() == parsedFrames.size() &&
              timeline.front().startMs == 0 &&
              timeline.back().startMs < timing.duration + timeline.back().durationMs,
          "GAN timeline must cover every parsed frame");
  std::cout << "local GAN timeline frames=" << timeline.size()
            << " stepMs=" << timeline.front().durationMs << "\n";
  std::cout << "local GAN timing frames=" << timing.frameCount
            << " duration=" << timing.duration << " opacity="
            << timing.opacity << "\n";
  std::cout << "local GAN " << header.label << " entries="
            << header.entries.size() << " frames=" << parsedFrames.size()
            << " records=" << parsedRecords << "\n";
}

} // namespace

int main() {
  try {
    RealLive::GanHeader header;
    std::string error;
    require(RealLive::parseGanHeader(build(), &header, &error),
            "synthetic GAN must parse: " + error);
    require(header.label == "SYNTH" && header.entryCount == 2 &&
                header.entries.size() == 2 &&
                header.entries[0].resourceId == 30000 &&
                header.entries[1].resourceId == 30100,
            "synthetic GAN fields must round-trip");
    const auto syntheticTiming = RealLive::projectGanTiming(header);
    require(syntheticTiming.frameCount == 51 &&
                syntheticTiming.opacity == 255 &&
                !syntheticTiming.hasLoopStart,
            "synthetic GAN timing must project header entries");
    std::vector<std::uint8_t> blockBytes(24, 0);
    const std::uint32_t blockValues[] = {1u, 30000u, 0u, 999999u};
    for (std::size_t i = 0; i < 4; ++i)
      for (std::size_t b = 0; b < 4; ++b)
        blockBytes[4 * i + b] =
            static_cast<std::uint8_t>(blockValues[i] >> (8 * b));
    std::vector<RealLive::GanBlock> blocks;
    require(RealLive::parseGanBlocks(blockBytes, 0, &blocks, &error),
            "synthetic GAN block must parse: " + error);
    require(blocks.size() == 1 && blocks[0].records.size() == 1 &&
                blocks[0].records[0].second == 30000,
            "synthetic GAN block must round-trip");

    // One frame is two alternating tables: (id,value) then (value,id).
    std::vector<std::uint8_t> frameBytes(8 * 6, 0);
    const std::uint32_t frameValues[] = {
        30000u, 51u,        30100u, 1u,  999999u, 30000u,
        7u,     30100u,     0u,     30101u};
    for (std::size_t i = 0; i < 10; ++i)
      for (std::size_t b = 0; b < 4; ++b)
        frameBytes[4 * i + b] =
            static_cast<std::uint8_t>(frameValues[i] >> (8 * b));
    // Second sentinel (value,999999) closes the layer table.
    const std::uint32_t tail[] = {0u, 999999u};
    for (std::size_t i = 0; i < 2; ++i)
      for (std::size_t b = 0; b < 4; ++b)
        frameBytes[40 + 4 * i + b] =
            static_cast<std::uint8_t>(tail[i] >> (8 * b));
    std::vector<RealLive::GanFrame> syntheticFrames;
    require(RealLive::parseGanFrames(frameBytes, 0, &syntheticFrames, &error),
            "synthetic GAN frames must parse: " + error);
    require(syntheticFrames.size() == 1 &&
                syntheticFrames[0].assignments.size() == 2 &&
                syntheticFrames[0].layers.size() == 2 &&
                syntheticFrames[0].assignments[0].second == 51 &&
                syntheticFrames[0].layers[1].first == 30101u,
            "synthetic GAN frame tables must normalize to (id,value)");

    const auto syntheticIds = RealLive::ganImageLayerIds(header);
    require(syntheticIds.size() == 2 && syntheticIds[1] == 30101u,
            "synthetic GAN image ids must be derived from entry 30000");
    const auto syntheticResolved =
        RealLive::resolveGanLayers(syntheticFrames, syntheticIds, 4);
    require(syntheticResolved.size() == 1 &&
                syntheticResolved[0].size() == 3 &&
                syntheticResolved[0][0].valid &&
                syntheticResolved[0][0].pattern == 1 &&
                !syntheticResolved[0][1].valid,
            "GAN sprite patterns must resolve within G00 region count");

    RealLive::Image tiny;
    tiny.width = tiny.height = 2;
    tiny.rgba = {255, 0, 0, 255, 0, 255, 0, 255,
                 0, 0, 255, 255, 255, 255, 255, 255};
    RealLive::ImageRegion region;
    region.x1 = region.y1 = 0;
    region.x2 = region.y2 = 1;
    region.atlasX = region.atlasY = 0;
    region.originX = region.originY = 0;
    tiny.regions.push_back(region);
    RealLive::GanResolvedLayer sprite;
    sprite.id = 30100;
    sprite.region = 0;
    sprite.valid = true;
    const auto tinyCanvas =
        RealLive::composeGanFrame(tiny, {sprite}, 2, 2);
    require(tinyCanvas.rgba.size() == 16 && tinyCanvas.rgba[0] == 255 &&
                tinyCanvas.rgba[1] == 0 && tinyCanvas.rgba[3] == 255,
            "synthetic GAN frame must compose RGBA pixels");

    const auto syntheticTimeline = RealLive::buildGanTimeline(
        RealLive::projectGanTiming(header), syntheticFrames.size());
    require(syntheticTimeline.size() == 1 &&
                syntheticTimeline[0].startMs == 0 &&
                syntheticTimeline[0].durationMs == 1,
            "synthetic GAN timeline must schedule a frame");

    auto bad = build();
    bad[0] = 0;
    require(!RealLive::parseGanHeader(bad, &header, &error),
            "wrong version must be rejected");
    require(!RealLive::parseGanHeader(std::vector<std::uint8_t>(8, 0), &header,
                                      &error),
            "truncated header must be rejected");

    if (const char *path = std::getenv("GAN_SAMPLE"))
      localSample(path);
    else
      std::cerr << "[SKIP] set GAN_SAMPLE to a local .gan file\n";
    std::cout << "GAN header regressions passed\n";
    return 0;
  } catch (const std::exception &failure) {
    std::cerr << "GAN header regression: " << failure.what() << '\n';
    return 1;
  }
}
