// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <utility>
namespace RealLive {
enum class FrameMode { Linear, Loop, Turn, Accelerate, Decelerate };
inline FrameMode frameMode(int index) {
  if (index < 0 || index > 4)
    throw std::out_of_range("REALLIVE frame mode");
  return static_cast<FrameMode>(index);
}
class FrameCounters {
  struct Counter {
    int from, to, duration;
    std::uint64_t start, last;
    FrameMode mode;
    double value;
    bool running;
    void sample(std::uint64_t now) {
      if (!running || now < last)
        return;
      const double elapsed = static_cast<double>(now - last);
      const double distance = static_cast<double>(to) - from;
      if (mode == FrameMode::Turn) {
        const double phase = std::fmod(static_cast<double>(now - start) /
                                           duration, 2.0);
        value = from + distance * (phase <= 1.0 ? phase : 2.0 - phase);
      } else if (mode == FrameMode::Loop) {
        // Preserve the existing reset-on-read behavior of the port.
        value += distance * elapsed / duration;
        if ((distance > 0 && value >= to) || (distance < 0 && value <= to))
          value = from;
      } else {
        const double progress = std::clamp(
            static_cast<double>(now - start) / duration, 0.0, 1.0);
        if (mode == FrameMode::Linear) {
          value = from + distance * progress;
        } else {
          // Bounded varying interval; native timing traces remain a gate.
          const double scale = mode == FrameMode::Accelerate
                                   ? 1.1 - 0.2 * progress
                                   : 0.9 + 0.2 * progress;
          value += distance * elapsed / (duration * scale);
        }
        if (progress >= 1.0 ||
            (distance > 0 ? value >= to : value <= to)) {
          value = to;
          running = false;
        }
      }
      last = now;
      value = std::clamp(value, static_cast<double>(std::min(from, to)),
                         static_cast<double>(std::max(from, to)));
    }
  };
  std::map<std::pair<bool, int>, Counter> counters_;
public:
  static void validate(int id, int duration = 0) {
    if (id < 0 || id > 255 || duration < 0)
      throw std::out_of_range("REALLIVE invalid frame counter");
  }
  void init(bool extended, int id, int from, int to, int duration,
            FrameMode mode, std::uint64_t now) {
    validate(id, duration);
    counters_.insert_or_assign({extended, id},
        Counter{from, to, duration, now, now, mode,
                static_cast<double>(duration ? from : to),
                duration > 0 && from != to});
  }
  int read(bool extended, int id, std::uint64_t now) {
    validate(id);
    auto it = counters_.find({extended, id});
    if (it == counters_.end()) return 0;
    it->second.sample(now);
    return static_cast<int>(it->second.value);
  }
  bool active(bool extended, int id, std::uint64_t now) {
    validate(id);
    auto it = counters_.find({extended, id});
    if (it == counters_.end()) return false;
    it->second.sample(now);
    return it->second.running;
  }
  bool anyActive(bool extended, std::uint64_t now) {
    bool result = false;
    for (auto &[key, state] : counters_) {
      if (key.first != extended) continue;
      state.sample(now);
      result |= state.running;
    }
    return result;
  }
  void clear(bool extended, int id, std::optional<int> value = {}) {
    validate(id);
    auto it = counters_.find({extended, id});
    if (it == counters_.end()) return;
    if (!value) counters_.erase(it);
    else { it->second.running = false; it->second.value = *value; }
  }
  void clearAll(bool extended, std::optional<int> value = {}) {
    for (auto it = counters_.begin(); it != counters_.end();) {
      if (it->first.first != extended) { ++it; continue; }
      if (!value) it = counters_.erase(it);
      else {
        it->second.running = false;
        it->second.value = *value;
        ++it;
      }
    }
  }
};
} // namespace RealLive
