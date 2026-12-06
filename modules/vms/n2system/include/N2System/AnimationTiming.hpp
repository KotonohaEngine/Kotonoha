// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
// Behavioural parity with NitroSharp.Rebuild.Animation.GetFactor and
// NitroSharp.NsScript.Primitives.NsEaseFunction (C++17).
#include <algorithm>
#include <charconv>
#include <cmath>
#include <string>
#include <string_view>
#include <vector>

namespace N2System {

enum class EaseFunction : int {
  Linear = 0, QuadraticIn = 1, CubicIn = 2, QuarticIn = 3,
  QuadraticOut = 4, CubicOut = 5, QuarticOut = 6,
  SineIn = 7, SineOut = 8, SineInOut = 9, SineOutIn = 10
};

inline float easeFactor(float progress,
                        EaseFunction function = EaseFunction::Linear) {
  const float t = std::clamp(progress, 0.0f, 1.0f);
  constexpr float pi = 3.14159265358979323846f;
  switch (function) {
  case EaseFunction::QuadraticIn: return t * t;
  case EaseFunction::CubicIn: return t * t * t;
  case EaseFunction::QuarticIn: return t * t * t * t;
  case EaseFunction::QuadraticOut: return 1.0f - (1.0f - t) * (1.0f - t);
  case EaseFunction::CubicOut: return 1.0f - std::pow(1.0f - t, 3.0f);
  case EaseFunction::QuarticOut: return 1.0f - std::pow(1.0f - t, 4.0f);
  case EaseFunction::SineIn: return 1.0f - std::cos(t * pi * 0.5f);
  case EaseFunction::SineOut: return std::sin(t * pi * 0.5f);
  case EaseFunction::SineInOut: return 0.5f * (1.0f - std::cos(t * pi));
  case EaseFunction::SineOutIn:
    return std::acos(std::clamp(1.0f - t * 2.0f, -1.0f, 1.0f)) / pi;
  default: return t;
  }
}

inline EaseFunction parseEaseFunction(std::string_view value) {
  // NSB tempo arguments can be numeric enum values or spelling variants.
  int numeric = 0;
  const auto parsed = std::from_chars(value.data(), value.data() + value.size(),
                                       numeric);
  if (parsed.ec == std::errc{} &&
      parsed.ptr == value.data() + value.size() &&
      numeric >= 0 && numeric <= 10)
    return static_cast<EaseFunction>(numeric);
  std::string name;
  name.reserve(value.size());
  for (const char ch : value) {
    if (ch >= 'A' && ch <= 'Z')
      name.push_back(static_cast<char>(ch - 'A' + 'a'));
    else if (ch != '-' && ch != '_' && ch != ' ')
      name.push_back(ch);
  }
  if (name == "quadraticeasein" || name == "easeinquad")
    return EaseFunction::QuadraticIn;
  if (name == "cubiceasein" || name == "easeincubic")
    return EaseFunction::CubicIn;
  if (name == "quarticeasein") return EaseFunction::QuarticIn;
  if (name == "quadraticeaseout" || name == "easeoutquad")
    return EaseFunction::QuadraticOut;
  if (name == "cubiceaseout" || name == "easeoutcubic")
    return EaseFunction::CubicOut;
  if (name == "quarticeaseout") return EaseFunction::QuarticOut;
  if (name == "sineeasein") return EaseFunction::SineIn;
  if (name == "sineeaseout") return EaseFunction::SineOut;
  if (name == "sineeaseinout") return EaseFunction::SineInOut;
  if (name == "sineeaseoutin") return EaseFunction::SineOutIn;
  return EaseFunction::Linear;
}

struct BezierPoint {
  float x = 0.0f, y = 0.0f;
};
struct BezierSegment {
  BezierPoint start, control1, control2, end;
};
inline BezierPoint cubicBezierPoint(const BezierSegment &s, float progress) {
  const float t = std::isfinite(progress) ? std::clamp(progress, 0.0f, 1.0f) : 0.0f;
  if (t == 0) return s.start;
  if (t == 1) return s.end;
  const auto mix = [t](BezierPoint a, BezierPoint b) {
    return BezierPoint{static_cast<float>((1.0 - t) * a.x + t * b.x),
                       static_cast<float>((1.0 - t) * a.y + t * b.y)};
  };
  const auto a = mix(s.start, s.control1);
  const auto b = mix(s.control1, s.control2);
  const auto c = mix(s.control2, s.end);
  return mix(mix(a, b), mix(b, c));
}
// Divide normalized time evenly among segments; apply easing to the entire
// path before sampling. This is a host policy, not an arc-length solver.
inline BezierPoint compositeBezierPoint(const std::vector<BezierSegment> &path,
                                         float progress) {
  if (path.empty()) return {};
  const float t = std::isfinite(progress) ? std::clamp(progress, 0.0f, 1.0f) : 0.0f;
  if (t == 1) return path.back().end;
  const double scaled = static_cast<double>(t) * path.size();
  const auto index = std::min(static_cast<std::size_t>(scaled), path.size()-1);
  return cubicBezierPoint(path[index], static_cast<float>(scaled - index));
}

} // namespace N2System
