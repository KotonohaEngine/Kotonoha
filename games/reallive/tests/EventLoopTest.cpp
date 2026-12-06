// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include "RealLiveEventLoopState.hpp"
#include <iostream>
#include <stdexcept>
using namespace RealLive;
static void check(bool ok, const char *message) {
  if (!ok) throw std::runtime_error(message);
}
int main() {
  EventLoopVisualState state;
  check(state.visible(0) && state.visible(10), "default visibility");
  state.setWindow(10, false);
  check(state.visible(0) && !state.visible(10), "per-window hide");
  state.setAll(false);
  state.setWindow(5, true);
  check(state.visible(5) && !state.visible(6) && state.visible(64), "all windows");
  state.toggleInterface();
  check(!state.visible(5), "interface hide");
  state.clearOverrides();
  check(!state.visible(5), "override clear does not clear interface");
  state.reset();
  check(state.visible(0) && state.visible(5), "reset");
  PreloadedGraphics slots;
  slots.set(0, "G00/A.G00");
  slots.set(255, "G00/B.G00");
  check(slots.find(0) && *slots.find(255) == "G00/B.G00", "independent slots");
  slots.set(0, "G00/C.G00");
  slots.clear(255);
  check(*slots.find(0) == "G00/C.G00" && !slots.find(255), "replace and clear");
  slots.clearAll();
  check(!slots.find(0), "clear all");
  bool rejected = false;
  try { slots.set(256, "X"); } catch (const std::out_of_range &) { rejected = true; }
  check(rejected, "slot limit");
  std::cout << "RealLive EventLoop state tests passed\n";
}
