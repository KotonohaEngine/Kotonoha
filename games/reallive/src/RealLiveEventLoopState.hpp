// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include <map>
#include <stdexcept>
#include <string>
#include <utility>

namespace RealLive {
class EventLoopVisualState {
  bool interfaceHidden_ = false;
  std::map<int, bool> overrides_;
public:
  bool visible(int window) const {
    auto entry = overrides_.find(window);
    return !interfaceHidden_ && (entry == overrides_.end() || entry->second);
  }
  void toggleInterface() { interfaceHidden_ = !interfaceHidden_; }
  void setWindow(int window, bool visible) {
    if (window < 0 || window > 65535)
      throw std::out_of_range("RealLive visual override window");
    overrides_[window] = visible;
  }
  void setAll(bool visible) {
    for (int window = 0; window < 64; ++window)
      overrides_[window] = visible;
  }
  void clearOverrides() { overrides_.clear(); }
  void reset() { interfaceHidden_ = false; clearOverrides(); }
};

// Explicit script cache slots are separate from the runtime's implicit
// decoded graphics cache. Clearing a slot never removes a displayed image.
class PreloadedGraphics {
  std::map<int, std::string> slots_;
public:
  static void validate(int slot) {
    if (slot < 0 || slot >= 256)
      throw std::out_of_range("RealLive G00 preload slot");
  }
  void set(int slot, std::string id) {
    validate(slot);
    if (id.empty()) throw std::invalid_argument("Empty RealLive G00 preload");
    slots_.insert_or_assign(slot, std::move(id));
  }
  const std::string *find(int slot) const {
    validate(slot);
    auto entry = slots_.find(slot);
    return entry == slots_.end() ? nullptr : &entry->second;
  }
  void clear(int slot) { validate(slot); slots_.erase(slot); }
  void clearAll() { slots_.clear(); }
};
} // namespace RealLive
