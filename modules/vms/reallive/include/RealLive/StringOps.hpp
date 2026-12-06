// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace RealLive {
// The original RealLive scripts operate on Shift-JIS encoded byte strings.
// A lead byte consumes its trail when present, including non-ASCII glyphs.
// Embedded NUL is legitimate game state and is never an implicit terminator.
inline std::size_t nextScriptCharacter(std::string_view s, std::size_t offset) {
  if (offset >= s.size()) return s.size();
  const auto ch = static_cast<unsigned char>(s[offset++]);
  if (((ch >= 0x81 && ch <= 0x9f) || (ch >= 0xe0 && ch <= 0xfc)) &&
      offset < s.size())
    ++offset;
  return offset;
}
inline std::size_t scriptCharOffset(std::string_view s, std::size_t count) {
  std::size_t offset = 0;
  for (std::size_t n = 0; n < count && offset < s.size(); ++n)
    offset = nextScriptCharacter(s, offset);
  return offset;
}
inline std::size_t scriptCharCount(std::string_view s) {
  std::size_t count = 0, offset = 0;
  while (offset < s.size()) {
    offset = nextScriptCharacter(s, offset);
    ++count;
  }
  return count;
}
inline std::string scriptSubstring(std::string_view source,
                                   int start, std::optional<int> count = {}) {
  if (start < 0)
    throw std::out_of_range("REALLIVE negative substring offset");
  const auto first = scriptCharOffset(source, static_cast<std::size_t>(start));
  if (!count)
    return std::string(source.substr(first));
  const auto length = std::max(0, *count);
  // Count from the first character's byte offset; adding two signed int
  // parameters before clamping can overflow in retail script data.
  const auto bytes = scriptCharOffset(source.substr(first),
                                      static_cast<std::size_t>(length));
  return std::string(source.substr(first, bytes));
}
inline int scriptStringCompare(std::string_view a, std::string_view b) {
  // std::strcmp stops at the first embedded NUL and can compare distinct
  // script strings as identical. The VM uses length-preserving string state.
  return a.compare(b);
}
// Width counts magnitude digits, excluding the sign. The wide variants
// encode the decimal alphabet in CP932, not UTF-8.
inline std::string formatScriptInteger(int value, int width, bool wide,
                                       bool spacePad) {
  auto magnitude = std::to_string(value);
  const bool negative = value < 0;
  if (negative)
    magnitude.erase(0, 1);
  const auto minimum = static_cast<std::size_t>(std::clamp(width, 0, 10000));
  if (magnitude.size() < minimum)
    magnitude.insert(0, minimum - magnitude.size(), spacePad ? ' ' : '0');
  if (negative)
    magnitude.insert(0, 1, '-');
  if (!wide)
    return magnitude;
  std::string encoded;
  encoded.reserve(magnitude.size() * 2);
  for (const char ch : magnitude) {
    if (ch >= '0' && ch <= '9') {
      encoded.push_back(static_cast<char>(0x82));
      encoded.push_back(static_cast<char>(0x4f + ch - '0'));
    } else {
      encoded.push_back(static_cast<char>(0x81));
      encoded.push_back(static_cast<char>(ch == '-' ? 0x7c : 0x40));
    }
  }
  return encoded;
}
} // namespace RealLive
