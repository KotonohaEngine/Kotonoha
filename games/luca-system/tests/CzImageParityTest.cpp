// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
// Exact synthetic CZ3/CZ4 byte-layout regressions against LuckSystem's
// czimage/cz3.go, czimage/cz4.go and czimage/imagefix.go.
#include <LucaSystem/CzImage.hpp>
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
void check(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
void write16(std::vector<std::uint8_t> &d, size_t pos, unsigned value) {
  d.at(pos) = std::uint8_t(value);
  d.at(pos + 1) = std::uint8_t(value >> 8);
}
void write32(std::vector<std::uint8_t> &d, size_t pos, unsigned value) {
  for (unsigned shift = 0; shift < 32; shift += 8)
    d.at(pos + shift / 8) = std::uint8_t(value >> shift);
}
// Like LuckSystem's decompressLZW, the first code initializes the previous
// dictionary entry AND contributes its literal pixel to the output. A
// literal-only stream avoids proprietary artwork and isolates format parity.
std::vector<std::uint8_t> sampleCz(char kind, unsigned bits, unsigned width,
                                   unsigned height,
                                   const std::vector<std::uint8_t> &bytes) {
  const unsigned header = 28;
  std::vector<std::uint8_t> raw(header + 4 + 8 + bytes.size() * 2, 0);
  raw[0] = 'C';
  raw[1] = 'Z';
  raw[2] = std::uint8_t(kind);
  write32(raw, 4, header);
  write16(raw, 8, width);
  write16(raw, 10, height);
  write16(raw, 12, bits);
  raw[15] = 1; // CZ3 extended header flag
  write16(raw, 16, 7);
  write16(raw, 18, 9);
  write16(raw, 20, width);
  write16(raw, 22, height);
  write16(raw, 24, 1280);
  write16(raw, 26, 720);
  write32(raw, header, 1);
  write32(raw, header + 4, unsigned(bytes.size()));
  write32(raw, header + 8, unsigned(bytes.size()));
  for (size_t i = 0; i < bytes.size(); ++i)
    write16(raw, header + 12 + 2 * i, bytes[i]);
  return raw;
}
bool rejects(const std::vector<std::uint8_t> &bytes) {
  try {
    (void)LucaSystem::DecodeCzImage(bytes);
    return false;
  } catch (const std::runtime_error &) {
    return true;
  }
}
void testCz2Length() {
  constexpr size_t header = 18;
  constexpr size_t table = header + 1024;
  constexpr size_t payload = table + 12;
  // 32 literal zero indices encoded as 16-bit codes. The second palette
  // entry is opaque; changing all pixels compresses the repeated index.
  std::vector<uint8_t> atlas(payload + 64 + 3, 0);
  atlas[0] = 'C';
  atlas[1] = 'Z';
  atlas[2] = '2';
  write32(atlas, 4, header);
  write16(atlas, 8, 8);
  write16(atlas, 10, 4);
  write16(atlas, 12, 8);
  atlas[header + 4 + 3] = 255;
  write32(atlas, table, 1);
  write32(atlas, table + 4, 64);
  write32(atlas, table + 8, 32);
  atlas[payload + 64] = 0x7a;
  atlas[payload + 65] = 0x2b;
  atlas[payload + 66] = 0x91;
  check(LucaSystem::PatchCz2Alpha(atlas, 0, 0, 8, 4,
                                  std::vector<uint8_t>(32, 0)) == atlas,
        "CZ2 unchanged pixels preserve every source byte");
  const auto patched = LucaSystem::PatchCz2Alpha(
      atlas, 0, 0, 8, 4, std::vector<uint8_t>(32, 255));
  check(patched.size() == atlas.size() && patched[table + 4] < 64,
        "CZ2 shrinking recompression retains original entry length");
  const size_t compressed = patched[table + 4];
  check(patched[payload + compressed] == 0x7a &&
            patched[payload + compressed + 1] == 0x2b &&
            patched[payload + compressed + 2] == 0x91,
        "CZ2 opaque trailing bytes survive before added padding");
  const auto decoded = LucaSystem::DecodeCzImage(patched);
  check(decoded.rgba.size() == 32 * 4, "CZ2 pixel count retained");
  for (size_t i = 3; i < decoded.rgba.size(); i += 4)
    check(decoded.rgba[i] == 255, "CZ2 padded atlas retains edited alpha");
}
void testFontAlias() {
  const auto atlas = [](unsigned width, unsigned height, bool source) {
    constexpr size_t header = 18, table = header + 1024;
    const auto count = width * height;
    std::vector<uint8_t> bytes(table + 12 + count * 2, 0);
    bytes[0] = 'C'; bytes[1] = 'Z'; bytes[2] = '2';
    write32(bytes, 4, header);
    write16(bytes, 8, width);
    write16(bytes, 10, height);
    write16(bytes, 12, 8);
    bytes[header + 4 + 3] = 255;
    write32(bytes, table, 1);
    write32(bytes, table + 4, count * 2);
    write32(bytes, table + 8, count);
    if (source)
      bytes[table + 12 + 2 * 2] = 2; // opaque index at glyph 1, x=0
    return bytes;
  };
  const auto source = atlas(200, 2, true);
  const auto target = atlas(300, 3, false);
  std::vector<uint8_t> alpha(300 * 6, 0);
  alpha[301] = 255;
  const auto rebuilt = LucaSystem::RebuildCz2AlphaAtlas(target, 6, alpha);
  const auto rebuiltImage = LucaSystem::DecodeCzImage(rebuilt);
  check(rebuiltImage.width == 300 && rebuiltImage.height == 6 &&
            rebuiltImage.rgba[301 * 4 + 3] == 255 &&
            rebuiltImage.rgba[302 * 4 + 3] == 0,
        "CZ2 rebuild preserves target geometry and alpha palette");
  const auto aliased = LucaSystem::AliasCz2FontAtlas(source, target, 2, 3);
  const auto image = LucaSystem::DecodeCzImage(aliased);
  check(aliased.size() >= target.size() && image.width == 300 &&
            image.height == 3 && image.rgba[3 * 4 + 3] == 255 &&
            image.rgba[2 * 4 + 3] == 0 && image.rgba[4 * 4 + 3] == 0,
        "CZ2 alias regrids glyphs with transparent margins");
}
void testOtherEncoders() {
  for (char kind : {'1', '2'}) {
    for (unsigned bits : {4u, 8u}) {
      constexpr size_t header = 16;
      const auto table = header + (size_t(1) << bits) * 4;
      const unsigned raw = bits == 4 ? 2 : 3;
      std::vector<uint8_t> bytes(table + 12 + raw * 2, 0);
      bytes[0] = 'C'; bytes[1] = 'Z'; bytes[2] = uint8_t(kind);
      write32(bytes, 4, header);
      write16(bytes, 8, 3);
      write16(bytes, 10, 1);
      write16(bytes, 12, bits);
      bytes[header + 4] = 29;
      bytes[header + 6] = 91;
      bytes[header + 7] = 255;
      write32(bytes, table, 1);
      write32(bytes, table + 4, kind == '2' ? raw * 2 : raw);
      write32(bytes, table + 8, raw);
      auto image = LucaSystem::DecodeCzImage(bytes);
      image.rgba[0] = kind == '2' ? 91 : 29;
      image.rgba[2] = kind == '2' ? 29 : 91;
      image.rgba[3] = 255;
      const auto patched = LucaSystem::ReplaceCzImage(bytes, image);
      check(LucaSystem::DecodeCzImage(patched).rgba == image.rgba,
            "CZ1/CZ2 indexed replacement retains palette order");
    }
  }
  auto cz1 = sampleCz('1', 32, 1, 1, {1, 2, 3, 4});
  auto image = LucaSystem::DecodeCzImage(cz1);
  image.rgba[3] = 255;
  check(LucaSystem::DecodeCzImage(
            LucaSystem::ReplaceCzImage(cz1, image)).rgba == image.rgba,
        "CZ1 RGBA replacement");
  std::vector<uint8_t> cz0(20, 0);
  cz0[0] = 'C'; cz0[1] = 'Z'; cz0[2] = '0';
  write32(cz0, 4, 16);
  write16(cz0, 8, 1);
  write16(cz0, 10, 1);
  write16(cz0, 12, 32);
  check(LucaSystem::DecodeCzImage(
            LucaSystem::ReplaceCzImage(cz0, image)).rgba == image.rgba,
        "CZ0 raw replacement");
}
void test() {
  testOtherEncoders();
  testCz2Length();
  testFontAlias();
  // 1x4 RGB: delta lines restart every ceil(4/3)=2 rows.
  const auto cz3 =
      sampleCz('3', 24, 1, 4, {10, 20, 30, 5, 6, 7, 1, 2, 3, 2, 3, 4});
  const auto image = LucaSystem::DecodeCzImage(cz3);
  check(image.width == 1 && image.height == 4 && image.cropX == 7 &&
            image.cropY == 9 && image.canvasWidth == 1280 &&
            image.canvasHeight == 720 &&
            image.rgba ==
                std::vector<std::uint8_t>({10, 20, 30, 255, 15, 26, 37, 255, 1,
                                           2, 3, 255, 3, 5, 7, 255}),
        "CZ3 24-bit RGB delta rows expand to opaque RGBA like LuckSystem");
  const auto cz3Rgba =
      sampleCz('3', 32, 1, 4,
               {20, 40, 60, 220, 10, 20, 30, 125, 1, 2, 3, 4, 2, 3, 4, 5});
  const auto image32 = LucaSystem::DecodeCzImage(cz3Rgba);
  check(image32.rgba == std::vector<std::uint8_t>({20, 40, 60, 220, 30, 60, 90,
                                                   89, 1, 2, 3, 4, 3, 5, 7, 9}),
        "CZ3 32-bit retains four independent delta channels");
  const auto cz4 = sampleCz(
      '4', 32, 1, 4, {10, 20, 30, 7, 8, 9, 1, 2, 3, 5, 6, 7, 200, 10, 100, 20});
  const auto image4 = LucaSystem::DecodeCzImage(cz4);
  check(image4.rgba ==
            std::vector<std::uint8_t>({10, 20, 30, 200, 17, 28, 39, 210, 1, 2,
                                       3, 100, 6, 8, 10, 120}),
        "CZ4 separate RGB and alpha planes match LuckSystem LineDiff4");
  for (const auto *source : {&cz3, &cz3Rgba, &cz4}) {
    auto image = LucaSystem::DecodeCzImage(*source);
    check(LucaSystem::ReplaceCzDeltaImage(*source, image) == *source,
          "Unedited delta images round-trip exactly");
    image.rgba[0] = 231;
    image.rgba[4] = 17;
    const auto encoded = LucaSystem::ReplaceCzDeltaImage(*source, image);
    check(std::equal(source->begin(), source->begin() + 28, encoded.begin()),
          "CZ3/CZ4 original extended header retained");
    check(LucaSystem::DecodeCzImage(encoded).rgba == image.rgba,
          "CZ3/CZ4 replacement pixel round-trip");
  }
  auto large = sampleCz('4', 32, 128, 128, std::vector<uint8_t>(65536, 0));
  auto replacement = LucaSystem::DecodeCzImage(large);
  for (size_t i = 0; i < replacement.rgba.size(); ++i)
    replacement.rgba[i] = static_cast<uint8_t>((i / 11) ^ (i >> 8));
  const auto encoded = LucaSystem::ReplaceCzDeltaImage(large, replacement);
  check(LucaSystem::DecodeCzImage(encoded).rgba == replacement.rgba,
        "CZ4 multi-block replacement round-trip");
  auto wrong = image;
  wrong.width++;
  bool rejected = false;
  try {
    (void)LucaSystem::ReplaceCzDeltaImage(cz3, wrong);
  } catch (const std::runtime_error &) {
    rejected = true;
  }
  check(rejected, "CZ replacement rejects incompatible dimensions");
  auto truncated = cz3;
  truncated.pop_back();
  check(rejects(truncated),
        "Incomplete 24-bit CZ3 compressed payload rejected");
  check(rejects(sampleCz('4', 24, 1, 1, {20, 30, 40})),
        "CZ4 incorrectly marked as 24-bit must be rejected");
}
} // namespace
int main() {
  try {
    test();
    std::cout << "LuckSystem CZ3/CZ4 parity PASS\n";
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "LuckSystem CZ3/CZ4 parity FAIL: " << e.what() << '\n';
    return 1;
  }
}
