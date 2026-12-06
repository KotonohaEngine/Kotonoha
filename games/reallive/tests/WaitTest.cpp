// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include "RealLiveWait.hpp"
#include <climits>
#include <iostream>
#include <stdexcept>
using namespace RealLive;
static void check(bool ok, const char *msg) {
  if (!ok) throw std::runtime_error(msg);
}
int main() {
  TimerBanks timers;
  timers.set(false, 1, 100, 300);
  timers.set(true, 1, 100, 0);
  check(timers.read(false, 1, 250) == 450 &&
        timers.read(true, 1, 250) == 150, "separate timer banks");
  check(timers.remaining(false, 1, 1000, 250) == 550, "remaining wait");
  check(timers.remaining(false, 1, 100, 250) == 0, "elapsed timer");
  timers.set(false, 2, 1, INT_MAX);
  check(timers.read(false, 2, 100) == INT_MAX, "bounded timer");
  bool rejected = false;
  try { timers.set(true, -1, 0); }
  catch (const std::out_of_range &) { rejected = true; }
  check(rejected, "bad timer id");
  ClickWait wait;
  wait.start(10, std::nullopt);
  check(wait.active() && !wait.poll(100000), "indefinite click wait");
  check(!wait.click(0) && wait.active(), "other button ignored");
  check(wait.click(-1) == -1 && !wait.active(), "right click result");
  wait.start(100, 50);
  wait.suspend(20);
  check(!wait.poll(150) && wait.poll(170) == 0, "pause and timeout");
  wait.start(100, 500);
  check(wait.click(1) == 1 && !wait.poll(1000), "left click result");
  wait.start(100, std::nullopt);
  check(wait.poll(100, true) == 0, "fast-forward");
  std::cout << "RealLive cooperative wait tests passed\n";
}
