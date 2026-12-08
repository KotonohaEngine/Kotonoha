#include <Kirikiri/KirikiriRuntime.hpp>

#include <Kotonoha/core/Engine.hpp>
#include <SDL3/SDL.h>

#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace {

void require(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

void keyDown(Kotonoha::Engine &engine, SDL_Keycode key) {
  SDL_Event event{};
  event.type = SDL_EVENT_KEY_DOWN;
  event.key.key = key;
  require(engine.Event(&event) == SDL_APP_CONTINUE,
          "Engine rejected synthetic key-down");
}

void mouseDown(Kotonoha::Engine &engine, float x, float y) {
  SDL_Event event{};
  event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  event.button.button = SDL_BUTTON_LEFT;
  event.button.x = x;
  event.button.y = y;
  require(engine.Event(&event) == SDL_APP_CONTINUE,
          "Engine rejected synthetic mouse-down");
}

} // namespace

int main() {
  const auto directory =
      std::filesystem::temp_directory_path() /
      ("kotonoha-kirikiri-touch-" + std::to_string(SDL_GetTicksNS()));
  try {
    std::filesystem::create_directories(directory);
    {
      std::ofstream script(directory / "first.ks", std::ios::binary);
      script << "First line\nSecond line\nThird line\nFourth line\n";
      require(static_cast<bool>(script), "cannot create KAG fixture");
    }

    auto assets =
        std::make_shared<Kotonoha::Providers::KirikiriAssets>(directory);
    {
      Kirikiri::KirikiriRuntime runtime(assets);
      Kotonoha::EngineOptions options;
      options.persistSettings = false;
      options.rendererOverride = "software";
      options.skipEngineSplash = true;
      Kotonoha::Engine engine(runtime, options);
      runtime.SetState(Kotonoha::GameState::Gameplay);

      require(runtime.dialogueText().find("First line") != std::string::npos,
              "synthetic KAG must start at the first line");

      SDL_Event down{};
      down.type = SDL_EVENT_FINGER_DOWN;
      down.tfinger.touchID = 1;
      down.tfinger.fingerID = 1;
      down.tfinger.x = 0.5f;
      down.tfinger.y = 0.5f;
      require(engine.Event(&down) == SDL_APP_CONTINUE,
              "Engine rejected synthetic touch-down");
      SDL_Event up = down;
      up.type = SDL_EVENT_FINGER_UP;
      require(engine.Event(&up) == SDL_APP_CONTINUE,
              "Engine rejected synthetic touch-up");

      require(runtime.dialogueText().find("Second line") != std::string::npos,
              "one Engine touch must advance exactly one KAG dialogue line");

      keyDown(engine, SDLK_RETURN);
      require(runtime.dialogueText().find("Third line") != std::string::npos,
              "keyboard confirm must advance exactly one KAG dialogue line");

      mouseDown(engine, 640, 360);
      require(runtime.dialogueText().find("Fourth line") != std::string::npos,
              "left mouse click must advance exactly one KAG dialogue line");
    }
    std::filesystem::remove_all(directory);
    std::cout << "[Kirikiri.InputAdvance] touch, keyboard and mouse each "
                 "advance one line\n";
    return 0;
  } catch (const std::exception &error) {
    std::filesystem::remove_all(directory);
    std::cerr << "[Kirikiri.TouchAdvance] " << error.what() << '\n';
    return 1;
  }
}
