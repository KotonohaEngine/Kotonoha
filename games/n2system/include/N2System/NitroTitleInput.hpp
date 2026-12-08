// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <SDL3/SDL.h>

#include <cstddef>
#include <optional>

namespace N2System {

// NitroTitleRuntime draws choice buttons in the 800x600 logical viewport.
// Engine dispatch has already converted mouse coordinates to logical pixels;
// finger coordinates remain normalized by SDL.
inline std::optional<std::size_t>
nitroTitleChoiceAt(const SDL_Event &event, std::size_t choiceCount) noexcept {
  float x = 0.0f;
  float y = 0.0f;
  switch (event.type) {
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
    if (event.button.button != SDL_BUTTON_LEFT)
      return std::nullopt;
    x = event.button.x;
    y = event.button.y;
    break;
  case SDL_EVENT_FINGER_DOWN:
    x = event.tfinger.x * 800.0f;
    y = event.tfinger.y * 600.0f;
    break;
  default:
    return std::nullopt;
  }

  if (x < 80.0f || x >= 720.0f)
    return std::nullopt;
  for (std::size_t i = 0; i < choiceCount; ++i) {
    const float top = 500.0f + static_cast<float>(i) * 34.0f;
    if (y >= top && y < top + 28.0f)
      return i;
  }
  return std::nullopt;
}

} // namespace N2System
