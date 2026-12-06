// Pure-stdlib RealLive XOR/LZSS decoder. Adapted from libreallive (MIT,
// copyright 2006 Peter Jolly); see games/reallive/vendor/libreallive/LICENSE.
// No engine types, no file I/O: consumes and produces neutral byte buffers.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace RealLive {

// Optional second-stage XOR used by a few later titles. xorOffset < 0 ends
// the list.
struct XorKey {
  std::array<std::uint8_t, 16> key{};
  std::ptrdiff_t offset = -1;
  std::size_t length = 0;
};

inline constexpr std::uint8_t kXorMask[256] = {
    static_cast<std::uint8_t>(0x8b), static_cast<std::uint8_t>(0xe5), 0x5d, static_cast<std::uint8_t>(0xc3), static_cast<std::uint8_t>(0xa1), static_cast<std::uint8_t>(0xe0), 0x30, 0x44, 0x00, static_cast<std::uint8_t>(0x85), static_cast<std::uint8_t>(0xc0), 0x74,
    0x09, 0x5f, 0x5e, 0x33, static_cast<std::uint8_t>(0xc0), 0x5b, static_cast<std::uint8_t>(0x8b), static_cast<std::uint8_t>(0xe5), 0x5d, static_cast<std::uint8_t>(0xc3), static_cast<std::uint8_t>(0x8b), 0x45,
    0x0c, static_cast<std::uint8_t>(0x85), static_cast<std::uint8_t>(0xc0), 0x75, 0x14, static_cast<std::uint8_t>(0x8b), 0x55, static_cast<std::uint8_t>(0xec), static_cast<std::uint8_t>(0x83), static_cast<std::uint8_t>(0xc2), 0x20, 0x52,
    0x6a, 0x00, static_cast<std::uint8_t>(0xe8), static_cast<std::uint8_t>(0xf5), 0x28, 0x01, 0x00, static_cast<std::uint8_t>(0x83), static_cast<std::uint8_t>(0xc4), 0x08, static_cast<std::uint8_t>(0x89), 0x45,
    0x0c, static_cast<std::uint8_t>(0x8b), 0x45, static_cast<std::uint8_t>(0xe4), 0x6a, 0x00, 0x6a, 0x00, 0x50, 0x53, static_cast<std::uint8_t>(0xff), 0x15,
    0x34, static_cast<std::uint8_t>(0xb1), 0x43, 0x00, static_cast<std::uint8_t>(0x8b), 0x45, 0x10, static_cast<std::uint8_t>(0x85), static_cast<std::uint8_t>(0xc0), 0x74, 0x05, static_cast<std::uint8_t>(0x8b),
    0x4d, static_cast<std::uint8_t>(0xec), static_cast<std::uint8_t>(0x89), 0x08, static_cast<std::uint8_t>(0x8a), 0x45, static_cast<std::uint8_t>(0xf0), static_cast<std::uint8_t>(0x84), static_cast<std::uint8_t>(0xc0), 0x75, 0x78, static_cast<std::uint8_t>(0xa1),
    static_cast<std::uint8_t>(0xe0), 0x30, 0x44, 0x00, static_cast<std::uint8_t>(0x8b), 0x7d, static_cast<std::uint8_t>(0xe8), static_cast<std::uint8_t>(0x8b), 0x75, 0x0c, static_cast<std::uint8_t>(0x85), static_cast<std::uint8_t>(0xc0),
    0x75, 0x44, static_cast<std::uint8_t>(0x8b), 0x1d, static_cast<std::uint8_t>(0xd0), static_cast<std::uint8_t>(0xb0), 0x43, 0x00, static_cast<std::uint8_t>(0x85), static_cast<std::uint8_t>(0xff), 0x76, 0x37,
    static_cast<std::uint8_t>(0x81), static_cast<std::uint8_t>(0xff), 0x00, 0x00, 0x04, 0x00, 0x6a, 0x00, 0x76, 0x43, static_cast<std::uint8_t>(0x8b), 0x45,
    static_cast<std::uint8_t>(0xf8), static_cast<std::uint8_t>(0x8d), 0x55, static_cast<std::uint8_t>(0xfc), 0x52, 0x68, 0x00, 0x00, 0x04, 0x00, 0x56, 0x50,
    static_cast<std::uint8_t>(0xff), 0x15, 0x2c, static_cast<std::uint8_t>(0xb1), 0x43, 0x00, 0x6a, 0x05, static_cast<std::uint8_t>(0xff), static_cast<std::uint8_t>(0xd3), static_cast<std::uint8_t>(0xa1), static_cast<std::uint8_t>(0xe0),
    0x30, 0x44, 0x00, static_cast<std::uint8_t>(0x81), static_cast<std::uint8_t>(0xef), 0x00, 0x00, 0x04, 0x00, static_cast<std::uint8_t>(0x81), static_cast<std::uint8_t>(0xc6), 0x00,
    0x00, 0x04, 0x00, static_cast<std::uint8_t>(0x85), static_cast<std::uint8_t>(0xc0), 0x74, static_cast<std::uint8_t>(0xc5), static_cast<std::uint8_t>(0x8b), 0x5d, static_cast<std::uint8_t>(0xf8), 0x53, static_cast<std::uint8_t>(0xe8),
    static_cast<std::uint8_t>(0xf4), static_cast<std::uint8_t>(0xfb), static_cast<std::uint8_t>(0xff), static_cast<std::uint8_t>(0xff), static_cast<std::uint8_t>(0x8b), 0x45, 0x0c, static_cast<std::uint8_t>(0x83), static_cast<std::uint8_t>(0xc4), 0x04, 0x5f, 0x5e,
    0x5b, static_cast<std::uint8_t>(0x8b), static_cast<std::uint8_t>(0xe5), 0x5d, static_cast<std::uint8_t>(0xc3), static_cast<std::uint8_t>(0x8b), 0x55, static_cast<std::uint8_t>(0xf8), static_cast<std::uint8_t>(0x8d), 0x4d, static_cast<std::uint8_t>(0xfc), 0x51,
    0x57, 0x56, 0x52, static_cast<std::uint8_t>(0xff), 0x15, 0x2c, static_cast<std::uint8_t>(0xb1), 0x43, 0x00, static_cast<std::uint8_t>(0xeb), static_cast<std::uint8_t>(0xd8), static_cast<std::uint8_t>(0x8b),
    0x45, static_cast<std::uint8_t>(0xe8), static_cast<std::uint8_t>(0x83), static_cast<std::uint8_t>(0xc0), 0x20, 0x50, 0x6a, 0x00, static_cast<std::uint8_t>(0xe8), 0x47, 0x28, 0x01,
    0x00, static_cast<std::uint8_t>(0x8b), 0x7d, static_cast<std::uint8_t>(0xe8), static_cast<std::uint8_t>(0x89), 0x45, static_cast<std::uint8_t>(0xf4), static_cast<std::uint8_t>(0x8b), static_cast<std::uint8_t>(0xf0), static_cast<std::uint8_t>(0xa1), static_cast<std::uint8_t>(0xe0), 0x30,
    0x44, 0x00, static_cast<std::uint8_t>(0x83), static_cast<std::uint8_t>(0xc4), 0x08, static_cast<std::uint8_t>(0x85), static_cast<std::uint8_t>(0xc0), 0x75, 0x56, static_cast<std::uint8_t>(0x8b), 0x1d, static_cast<std::uint8_t>(0xd0),
    static_cast<std::uint8_t>(0xb0), 0x43, 0x00, static_cast<std::uint8_t>(0x85), static_cast<std::uint8_t>(0xff), 0x76, 0x49, static_cast<std::uint8_t>(0x81), static_cast<std::uint8_t>(0xff), 0x00, 0x00, 0x04,
    0x00, 0x6a, 0x00, 0x76};

// Decodes `src_len` bytes of RealLive compressed data into exactly `dst_len`
// bytes at `dst`. Throws std::runtime_error on truncated or invalid input.
inline void decompressRlInto(const std::uint8_t *src, std::size_t src_len,
                             std::uint8_t *dst, std::size_t dst_len,
                             const XorKey *per_game_key = nullptr) {
  if (src_len < 9)
    throw std::runtime_error("RealLive compressed script header truncated");
  std::size_t bit = 1;
  const std::uint8_t *src_end = src + src_len;
  std::uint8_t *dst_start = dst;
  const std::uint8_t *dst_end = dst + dst_len;
  src += 8;
  // The XOR mask repeats every 256 bytes. The original libreallive decoder
  // used an `unsigned char` index, which wrapped implicitly; keep that wrap
  // here or long scripts read past kXorMask and decode as garbage.
  std::uint8_t maskIndex = 8;
  std::uint8_t flag = static_cast<std::uint8_t>(*src++) ^ kXorMask[maskIndex++];
  while (dst < dst_end) {
    if (bit == 256) {
      bit = 1;
      if (src >= src_end)
        throw std::runtime_error("RealLive compressed flags truncated");
      flag = static_cast<std::uint8_t>(*src++) ^ kXorMask[maskIndex++];
    }
    if (flag & bit) {
      if (src >= src_end)
        throw std::runtime_error("RealLive compressed literal truncated");
      *dst++ = static_cast<std::uint8_t>(*src++) ^ kXorMask[maskIndex++];
    } else {
      if (src_end - src < 2)
        throw std::runtime_error("RealLive back-reference truncated");
      const auto low = static_cast<std::uint8_t>(*src++) ^ kXorMask[maskIndex++];
      const auto high = static_cast<std::uint8_t>(*src++) ^ kXorMask[maskIndex++];
      const unsigned code = low | (unsigned(high) << 8);
      const std::size_t distance = code >> 4;
      const std::size_t produced = static_cast<std::size_t>(dst - dst_start);
      if (distance == 0 || distance > produced)
        throw std::runtime_error("Invalid RealLive back-reference");
      const auto *repeat = dst - distance;
      const int count = int(code & 0x0f) + 2;
      if (static_cast<std::size_t>(dst_end - dst) < std::size_t(count))
        throw std::runtime_error("RealLive decoded size exceeded");
      for (int i = 0; i < count; ++i)
        *dst++ = *repeat++;
    }
    bit <<= 1;
  }
  for (; per_game_key && per_game_key->offset != -1; ++per_game_key) {
    if (per_game_key->offset < 0 ||
        static_cast<std::size_t>(per_game_key->offset) >= dst_len)
      continue;
    auto *p = dst_start + per_game_key->offset;
    for (std::size_t i = 0; i < per_game_key->length &&
                           p < dst_end; ++i)
      *p++ ^= per_game_key->key[i % per_game_key->key.size()];
  }
}

// Convenience vector API used by format modules and tests.
inline std::vector<std::uint8_t>
decompressRl(const std::vector<std::uint8_t> &bytes, std::size_t decodedSize,
             const XorKey *perGameKey = nullptr) {
  std::vector<std::uint8_t> out(decodedSize);
  decompressRlInto(bytes.data(), bytes.size(), out.data(), out.size(),
                   perGameKey);
  return out;
}

} // namespace RealLive
