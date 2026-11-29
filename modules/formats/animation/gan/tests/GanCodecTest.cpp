// Synthetic GAN header plus optional local Clannad samples.
#include <RealLive/GanCodec.hpp>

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
  std::cout << "local GAN " << header.label << " entries="
            << header.entries.size() << " frames=" << frames.size()
            << " records=" << records << "\n";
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
