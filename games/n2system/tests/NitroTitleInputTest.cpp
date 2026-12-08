// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <N2System/NitroTitleInput.hpp>

#include <iostream>
#include <stdexcept>

namespace {
void require(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}
} // namespace

int main() {
  try {
    SDL_Event event{};
    event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = 400.0f;
    event.button.y = 510.0f;
    require(N2System::nitroTitleChoiceAt(event, 2) == 0,
            "mouse must select first logical choice");

    event.button.y = 545.0f;
    require(N2System::nitroTitleChoiceAt(event, 2) == 1,
            "mouse must select second logical choice");
    event.button.button = SDL_BUTTON_RIGHT;
    require(!N2System::nitroTitleChoiceAt(event, 2),
            "right mouse button must not activate a choice");
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = 720.0f;
    require(!N2System::nitroTitleChoiceAt(event, 2),
            "right half-open button edge must be excluded");

    event = {};
    event.type = SDL_EVENT_FINGER_DOWN;
    event.tfinger.x = 0.5f;
    event.tfinger.y = 0.85f; // 510 px in the 600 px logical viewport.
    require(N2System::nitroTitleChoiceAt(event, 2) == 0,
            "normalized touch must select first logical choice");
    event.tfinger.y = 0.91f; // 546 px.
    require(N2System::nitroTitleChoiceAt(event, 2) == 1,
            "normalized touch must select second logical choice");
    event.tfinger.x = 1.0f;
    require(!N2System::nitroTitleChoiceAt(event, 2),
            "touch at right viewport edge must be excluded");

    std::cout << "Nitro title mouse/touch choice tests passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Nitro title input test: " << error.what() << '\n';
    return 1;
  }
}
