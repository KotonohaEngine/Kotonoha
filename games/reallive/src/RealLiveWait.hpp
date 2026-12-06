// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>

namespace RealLive {
class TimerBanks {
  struct Timer {
    std::uint64_t start = 0;
    int initial = 0;
  };
  std::array<std::array<Timer, 256>, 2> banks_{};
  static std::size_t index(int id) {
    if (id < 0 || id > 255)
      throw std::out_of_range("RealLive timer index");
    return static_cast<std::size_t>(id);
  }
public:
  void set(bool extended, int id, std::uint64_t now, int initial = 0) {
    if (initial < 0) throw std::out_of_range("Negative RealLive timer value");
    banks_[extended][index(id)] = {now, initial};
  }
  int read(bool extended, int id, std::uint64_t now) const {
    const auto &timer = banks_[extended][index(id)];
    const auto elapsed = now >= timer.start ? now - timer.start : 0;
    const auto max = static_cast<std::uint64_t>(std::numeric_limits<int>::max());
    const auto initial = static_cast<std::uint64_t>(timer.initial);
    return elapsed >= max - initial ? std::numeric_limits<int>::max()
                                    : static_cast<int>(elapsed + initial);
  }
  int remaining(bool extended, int id, int target, std::uint64_t now) const {
    if (target < 0) throw std::out_of_range("Negative RealLive timer target");
    const int elapsed = read(extended, id, now);
    return target > elapsed ? target - elapsed : 0;
  }
};

class ClickWait {
  bool active_ = false;
  std::optional<std::uint64_t> deadline_;
public:
  bool active() const { return active_; }
  void start(std::uint64_t now, std::optional<int> duration) {
    if (duration && *duration < 0)
      throw std::out_of_range("Negative RealLive click wait");
    active_ = true;
    deadline_.reset();
    if (duration) {
      const auto ms = static_cast<std::uint64_t>(*duration);
      const auto max = std::numeric_limits<std::uint64_t>::max();
      deadline_ = ms > max - now ? max : now + ms;
    }
  }
  void clear() { active_ = false; deadline_.reset(); }
  std::optional<int> poll(std::uint64_t now, bool fastForward = false) {
    if (!active_ || (!fastForward && (!deadline_ || now < *deadline_)))
      return std::nullopt;
    clear();
    return 0;
  }
  std::optional<int> click(int button) {
    if (!active_ || (button != 1 && button != -1)) return std::nullopt;
    clear();
    return button;
  }
  void suspend(std::uint64_t ms) {
    if (active_ && deadline_) {
      const auto max = std::numeric_limits<std::uint64_t>::max();
      *deadline_ = ms > max - *deadline_ ? max : *deadline_ + ms;
    }
  }
};
} // namespace RealLive
