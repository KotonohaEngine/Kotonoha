// Synthetic FONT__INFO vectors plus optional local Clannad/AIR samples.
#include <RealLive/FontInfo.hpp>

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
    }

    std::cout << "FONT__INFO regressions passed\n";
    return 0;
  } catch (const std::exception &failure) {
    std::cerr << "FONT__INFO regression: " << failure.what() << '\n';
    return 1;
  }
}
