// SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace RealLive {

// RealLive variables are signed 32-bit integers. Keep wrap semantics
// deterministic on macOS, Windows, Linux and browser builds, regardless of the
// host compiler's conversion from oversized signed values.
inline int wrapInteger32(std::int64_t value) noexcept {
  const auto bits = static_cast<std::uint32_t>(value);
  if (bits <= static_cast<std::uint32_t>(
                  std::numeric_limits<std::int32_t>::max()))
    return static_cast<int>(bits);
  return static_cast<int>(static_cast<std::int64_t>(bits) -
                          INT64_C(4294967296));
}

inline int safeNegate(int value) noexcept {
  return wrapInteger32(-static_cast<std::int64_t>(value));
}

inline int safeMod(int numerator, int denominator) noexcept {
  // INT_MIN % -1 is undefined in native C++, but mathematically zero.
  return denominator == 0 || denominator == -1
             ? 0
             : numerator % denominator;
}

inline int safePercent(int numerator, int denominator) noexcept {
  if (denominator == 0)
    return 0;
  return wrapInteger32(static_cast<std::int64_t>(numerator) * 100 /
                       denominator);
}

// Deterministic math for the reference Sys numeric contracts.
inline int truncatedVmNumber(long double number) noexcept {
  if (std::isnan(number)) return 0;
  const auto lo = static_cast<long double>(std::numeric_limits<int>::min());
  const auto hi = static_cast<long double>(std::numeric_limits<int>::max());
  return static_cast<int>(std::clamp(number, lo, hi));
}
inline int scriptPower(int base, int exponent) noexcept {
  if (exponent < 0)
    return base == 1 ? 1 : base == -1 ? (exponent % 2 ? -1 : 1) : 0;
  if (exponent == 2)
    return wrapInteger32(static_cast<std::int64_t>(base) * base);
  return truncatedVmNumber(std::pow(static_cast<long double>(base), exponent));
}
inline int scriptTrig(int degrees, int divisor, bool cosine) noexcept {
  if (!divisor) return 0;
  constexpr long double pi = 3.1415926535897932384626433832795L;
  const int reduced = degrees % 360;
  const auto angle = static_cast<long double>(reduced) * pi / 180;
  // Exact cardinal angles avoid tiny floating-point discrepancies.
  const int cardinal = (reduced + 360) % 360;
  if (cardinal % 90 == 0) {
    constexpr int sinValues[] = {0, 32640, 0, -32640};
    constexpr int cosValues[] = {32640, 0, -32640, 0};
    return (cosine ? cosValues : sinValues)[cardinal / 90] / divisor;
  }
  return truncatedVmNumber((cosine ? std::cos(angle) : std::sin(angle)) *
                           32640 / divisor);
}
inline int scriptCoordinateRatio(int a, int b, int c, int d) noexcept {
  const auto denominator = static_cast<std::int64_t>(b) - d;
  if (!denominator) return 0;
  return wrapInteger32((static_cast<std::int64_t>(a) - c) / denominator);
}

// Unbiased uniform range sampling using only the host's existing rand()
// stream (or a deterministic supplied generator in tests). Unlike
// rand() % (upper - lower + 1), this supports the entire INT_MIN..INT_MAX
// interval and never performs signed subtraction overflow.
// The rejection step also avoids bias for ranges not dividing RAND_MAX+1.
template <class Next>
int randomInclusive(int lower, int upper, int randomMax, Next next) {
  if (lower > upper)
    std::swap(lower, upper);
  if (lower == upper)
    return lower;
  if (randomMax < 1)
    throw std::invalid_argument("RealLive RNG must have at least two outcomes");

  const auto width = static_cast<std::uint64_t>(
      static_cast<std::int64_t>(upper) -
      static_cast<std::int64_t>(lower) + 1);
  const auto base = static_cast<std::uint64_t>(randomMax) + 1;
  // Even at RAND_MAX=INT_MAX, two digits fit into a uint64_t.
  for (;;) {
    std::uint64_t sample = 0, space = 1;
    do {
      const int draw = next();
      if (draw < 0 || draw > randomMax)
        throw std::out_of_range("RealLive RNG returned an invalid value");
      sample = sample * base + static_cast<std::uint64_t>(draw);
      space *= base;
    } while (space < width);
    const auto accepted = (space / width) * width;
    if (sample < accepted)
      return static_cast<int>(
          static_cast<std::int64_t>(lower) +
          static_cast<std::int64_t>(sample % width));
  }
}

} // namespace RealLive
