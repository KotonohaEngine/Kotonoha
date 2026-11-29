// Synthetic FONT__INFO vectors plus optional local Clannad/AIR samples.
#include <RealLive/FontInfo.hpp>
#include <LucaSystem/CzImage.hpp>

#include <algorithm>
#include <array>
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

void put32(std::vector<std::uint8_t> &out, std::size_t at, std::uint32_t v) {
  for (std::size_t b = 0; b < 4; ++b)
    out[at + b] = static_cast<std::uint8_t>(v >> (8 * b));
}

void put16(std::vector<std::uint8_t> &out, std::size_t at, std::uint16_t v) {
  out[at] = static_cast<std::uint8_t>(v & 0xffu);
  out[at + 1] = static_cast<std::uint8_t>(v >> 8);
}

std::vector<std::uint8_t> build() {
  // One size payload at sector 1 with one slot and the full BMP codepoint
  // table; U+3042 maps to slot 1.
  std::vector<std::uint8_t> bytes(0x800 + 8 + 3 + 65536 * 2, 0);
  put32(bytes, 4, 1);
  put32(bytes, 0x2c, 1);
  put32(bytes, 0x30, static_cast<std::uint32_t>(bytes.size() - 0x800));
  put16(bytes, 0x800 + 6, 1);
  put16(bytes, 0x800 + 8 + 3 + 0x3042 * 2, 1);
  return bytes;
}

} // namespace

int main() {
  try {
    RealLive::FontInfo info;
    std::string error;
    require(RealLive::parseFontInfo(build(), &info, &error),
            "synthetic FONT__INFO must parse: " + error);
    require(info.sizes.size() == 1 && info.sizes[0].slotCount == 1 &&
                info.sizes[0].glyphSlots[0x3042] == 1,
            "synthetic glyph table must round-trip");

    std::vector<std::uint8_t> directory(2048 * 2, 0);
    put32(directory, 0, 2048);
    put32(directory, 4, 1);
    put32(directory, 0x24, 0x36);
    put32(directory, 0x28, 0x34);
    put32(directory, 0x2c, 1);
    put32(directory, 0x30, 4);
    directory[0x34] = 'a';
    RealLive::FontDirectory dir;
    require(RealLive::parseFontDirectory(directory, &dir, &error),
            "synthetic font directory must parse: " + error);
    require(dir.entries.size() == 1 && dir.entries[0].offset == 2048 &&
                dir.entries[0].byteLength == 4 && dir.entries[0].name == "a",
            "synthetic font directory fields must round-trip");

    std::vector<std::uint8_t> atlas(1304 * 937 * 4, 0);
    atlas[(0 * 1304 + 33 * 13) * 4 + 3] = 255;
    RealLive::GlyphBitmap glyph;
    require(RealLive::composeCz2Glyph(
                atlas, 1304, 937, 33, 12, RealLive::kCz2Columns,
                RealLive::kCz2OriginX, RealLive::kCz2OriginY, &glyph, &error),
            "synthetic glyph crop must succeed: " + error);
    require(glyph.width == 12 && glyph.height == 12 &&
                glyph.rgba[3] == 255,
            "synthetic glyph pixels must come from the atlas slot");

    auto bad = build();
    bad[4] = 0;
    require(!RealLive::parseFontInfo(bad, &info, &error),
            "zero size count must be rejected");
    bad = build();
    bad[0x2c] = 0;
    require(!RealLive::parseFontInfo(bad, &info, &error),
            "zero sector must be rejected");

    if (const char *path = std::getenv("FONT_INFO_SAMPLE")) {
      std::ifstream file(path, std::ios::binary);
      require(file.good(), "FONT_INFO_SAMPLE must be readable");
      const std::vector<std::uint8_t> bytes(
          (std::istreambuf_iterator<char>(file)),
          std::istreambuf_iterator<char>());
      RealLive::FontInfo local;
      require(RealLive::parseFontInfo(bytes, &local, &error),
              "local FONT__INFO must parse: " + error);
      require(!local.sizes.empty() && local.sizes[0].slotCount > 100,
              "local font must carry a glyph table");
      std::cout << "local FONT__INFO sizes=" << local.sizes.size()
                << " slots=" << local.sizes[0].slotCount
                << " U+3042=" << local.sizes[0].glyphSlots[0x3042] << "\n";

      if (const char *facePath = std::getenv("FONT_FACE_SAMPLE")) {
        std::ifstream faceFile(facePath, std::ios::binary);
        require(faceFile.good(), "FONT_FACE_SAMPLE must be readable");
        const std::vector<std::uint8_t> faceBytes(
            (std::istreambuf_iterator<char>(faceFile)),
            std::istreambuf_iterator<char>());
        RealLive::FontDirectory faceDir;
        require(RealLive::parseFontDirectory(faceBytes, &faceDir, &error),
                "local font face directory must parse: " + error);
        require(!faceDir.entries.empty(), "font face must have a strike");
        const auto bbox = [](const RealLive::GlyphBitmap &glyph) {
          int x1 = 1000, y1 = 1000, x2 = -1, y2 = -1;
          for (std::uint32_t y = 0; y < glyph.height; ++y)
            for (std::uint32_t x = 0; x < glyph.width; ++x)
              if (glyph.rgba[(y * glyph.width + x) * 4 + 3] > 8) {
                x1 = std::min<int>(x1, int(x));
                y1 = std::min<int>(y1, int(y));
                x2 = std::max<int>(x2, int(x));
                y2 = std::max<int>(y2, int(y));
              }
          return std::array<int, 4>{x1, y1, x2, y2};
        };
        std::size_t paired = 0;
        for (std::size_t i = 0;
             i < std::min(faceDir.entries.size(), local.sizes.size()); ++i) {
          const auto &strike = faceDir.entries[i];
          const auto begin = faceBytes.begin() +
                             static_cast<std::ptrdiff_t>(strike.offset);
          const auto image = LucaSystem::DecodeCzImage(
              std::vector<std::uint8_t>(begin,
                  begin + static_cast<std::ptrdiff_t>(strike.byteLength)));
          const auto slot = local.sizes[i].glyphSlots[0x3042];
          RealLive::GlyphBitmap composed;
          require(RealLive::composeCz2Glyph(
                      image.rgba, static_cast<std::uint32_t>(image.width),
                      static_cast<std::uint32_t>(image.height), slot,
                      local.sizes[i].fontSize, RealLive::kCz2Columns,
                       RealLive::kCz2OriginX, RealLive::kCz2OriginY, &composed,
                       &error),
                  "local CZ2 glyph crop must succeed: " + error);
          const auto box = bbox(composed);
          if (box[2] >= 0)
            ++paired;
          std::cout << "local CZ2 size=" << local.sizes[i].fontSize
                    << " slot=" << slot << " atlas=" << image.width << "x"
                    << image.height << " bbox=" << box[0] << "," << box[1]
                    << "," << box[2] << "," << box[3] << "\n";
        }
        require(paired >= 2,
                "at least two decoded glyphs must carry visible pixels");
      }
    }

    std::cout << "FONT__INFO regressions passed\n";
    return 0;
  } catch (const std::exception &failure) {
    std::cerr << "FONT__INFO regression: " << failure.what() << '\n';
    return 1;
  }
}
