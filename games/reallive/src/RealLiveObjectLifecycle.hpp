// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <map>
#include <stdexcept>
#include <utility>

namespace RealLive {
inline constexpr int kMaxObjectIndex = 65535;
inline void checkObjectIndex(int index) {
  if (index < 0 || index > kMaxObjectIndex)
    throw std::out_of_range("RealLive object index");
}
template <class F> void forObjectRange(int first, int last, F &&apply) {
  checkObjectIndex(first);
  checkObjectIndex(last);
  for (int id = first; id <= last; ++id) apply(id);
}
template <class F> void forObjectCount(int first, int count, F &&apply) {
  checkObjectIndex(first);
  if (count < 0 || static_cast<std::int64_t>(first) + count >
      static_cast<std::int64_t>(kMaxObjectIndex) + 1)
    throw std::out_of_range("RealLive object count");
  for (int offset = 0; offset < count; ++offset) apply(first + offset);
}

// Background entries replace foreground entries. Foreground entries with
// wipe-copy enabled survive only when no replacement was queued.
template <class Object>
void promoteObjectLayer(std::map<int, Object> &foreground,
                        std::map<int, Object> &background) {
  for (auto it = foreground.begin(); it != foreground.end();) {
    if (!it->second.wipeCopy) it = foreground.erase(it);
    else ++it;
  }
  for (auto &[id, object] : background)
    foreground.insert_or_assign(id, std::move(object));
  background.clear();
}
} // namespace RealLive
