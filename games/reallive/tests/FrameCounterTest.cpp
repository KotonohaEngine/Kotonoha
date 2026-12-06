// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include "RealLiveFrameCounters.hpp"
#include <climits>
#include <iostream>
#include <stdexcept>
using RealLive::FrameCounters;
using RealLive::FrameMode;
static void check(bool ok, const char *message) {
  if (!ok) throw std::runtime_error(message);
}
int main() {
  FrameCounters f;
  f.init(false, 1, 0, 100, 1000, FrameMode::Linear, 500);
  f.init(true, 1, 100, 0, 1000, FrameMode::Linear, 500);
  check(f.read(false, 1, 750) == 25 && f.read(true, 1, 750) == 75,
        "separate frame layers and reverse motion");
  check(f.active(false, 1, 1499) && !f.active(false, 1, 1500),
        "active follows the endpoint");
  check(f.read(false, 1, 2000) == 100, "linear endpoint");
  f.init(false, 2, 0, 20, 100, FrameMode::Turn, 0);
  check(f.read(false, 2, 150) == 10 && f.read(false, 2, 400) == 0,
        "turn reflects across multiple cycles");
  f.init(false, 3, 0, 20, 100, FrameMode::Loop, 0);
  check(f.read(false, 3, 50) == 10 && f.read(false, 3, 100) == 0,
        "loop resets at endpoint");
  f.init(false, 4, 0, 100, 1000, FrameMode::Accelerate, 0);
  f.init(false, 5, 0, 100, 1000, FrameMode::Decelerate, 0);
  check(f.read(false, 4, 250) < f.read(false, 5, 250), "easing direction");
  check(f.read(false, 4, 1000) == 100 && !f.active(false, 4, 1000),
        "eased endpoint");
  f.init(false, 255, INT_MIN, INT_MAX, 0, FrameMode::Linear, 0);
  check(f.read(false, 255, 1) == INT_MAX, "zero-duration signed limits");
  f.clear(false, 2, -9);
  check(f.read(false, 2, 500) == -9 && !f.active(false, 2, 500),
        "freeze at explicit value");
  check(f.anyActive(false, 500), "loop remains active");
  f.clearAll(false, 42);
  check(!f.anyActive(false, 500) && f.read(false, 3, 500) == 42,
        "freeze all in one layer");
  check(f.read(true, 1, 750) == 75, "other layer unchanged");
  f.clearAll(false);
  check(f.read(false, 3, 500) == 0, "erase all");
  bool rejected = false;
  try { f.init(false, 256, 0, 1, 1, FrameMode::Linear, 0); }
  catch (const std::out_of_range &) { rejected = true; }
  check(rejected, "invalid frame ID rejected");
  std::cout << "RealLive frame counters passed\n";
}
