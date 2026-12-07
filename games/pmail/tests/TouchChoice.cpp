#include "PmailSession.hpp"

#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/UI.hpp>
#include <Pmail/Port.hpp>
#include <SnowRadish/SnowAssets.hpp>
#include <SDL3/SDL.h>

#include "../../../tools/test_support/SyntheticSnowAssets.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {

void require(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

class SessionRuntime final : public Kotonoha::Runtime {
public:
  Kotonoha::PmailPort::PmailSession *session = nullptr;
  SessionRuntime() : Runtime("PmailTouchChoiceTest", "1", "pmail-touch-test") {
  }
  SDL_Point viewport() const override { return {800, 600}; }

  bool onEvent(Kotonoha::EventRef event) override {
    if (event.type >= SDL_EVENT_FINGER_DOWN &&
        event.type <= SDL_EVENT_FINGER_CANCELED)
      return false;
    if (!session)
      return false;
    session->onEvent(event);
    return true;
  }
};

SDL_FPoint normalizedPoint(Kotonoha::Engine &engine, float x, float y) {
  int width = 0, height = 0;
  require(SDL_GetWindowSize(&engine.GetWindow(), &width, &height),
          "cannot query Pmail test window size");
  const auto fit = Kotonoha::UI::fit({800, 600}, {width, height});
  return {(fit.x + x * fit.scale) / width,
          (fit.y + y * fit.scale) / height};
}

void sendFinger(Kotonoha::Engine &engine, Uint32 type, SDL_FingerID id,
                SDL_FPoint point) {
  SDL_Event event{};
  event.type = type;
  event.tfinger.touchID = 1;
  event.tfinger.fingerID = id;
  event.tfinger.x = point.x;
  event.tfinger.y = point.y;
  require(engine.Event(&event) == SDL_APP_CONTINUE,
          "Engine stopped while delivering Pmail touch input");
}

void createChoices(Kotonoha::PmailPort::PmailGame &game) {
  game.vm().lines().push_back({3, 3});
  game.vm().lines().push_back({3, 4});
  const Pmail::Arg choiceVar = {uint32_t((1u << 16) | 0x34e4)};
  game.native(game.vm(), 7, {choiceVar});
  require(game.choosing(), "synthetic Pmail choice did not open");
}

} // namespace

int main() {
  std::filesystem::path directory;
  try {
    directory = std::filesystem::temp_directory_path() /
                ("kotonoha-pmail-touch-" +
                 std::to_string(SDL_GetTicksNS()));
    KotonohaTest::writeMinimalSnowAssets(directory);
    auto assets =
        std::make_shared<Kotonoha::Providers::SnowAssets>(directory);
    SessionRuntime runtime;
    Kotonoha::EngineOptions options;
    options.persistSettings = false;
    options.rendererOverride = "software";
    options.skipEngineSplash = true;
    Kotonoha::Engine engine(runtime, options);
    runtime.SetState(Kotonoha::GameState::Gameplay);

    auto game = std::make_shared<Kotonoha::PmailPort::PmailGame>(
        std::vector<std::uint8_t>{});
    auto object = std::make_shared<Pmail::ScriptObject>();
    object->id = 3;
    object->name = "synthetic-choice.obj";
    object->strings = {"mail", "hello", "12:30", "one", "two"};
    game->vm().registerObject(object);
    Kotonoha::PmailPort::PmailSession session(game, engine, assets);
    runtime.session = &session;
    session.init();

    createChoices(*game);
    const auto secondChoice = normalizedPoint(engine, 400, 244);
    const auto outside = normalizedPoint(engine, 0, 0);
    sendFinger(engine, SDL_EVENT_FINGER_DOWN, 1, secondChoice);
    sendFinger(engine, SDL_EVENT_FINGER_MOTION, 1, outside);
    sendFinger(engine, SDL_EVENT_FINGER_UP, 1, outside);
    require(game->choosing() && game->vm().var(0x34e4) == 0,
            "dragged Pmail touch activated a choice");

    sendFinger(engine, SDL_EVENT_FINGER_DOWN, 2, secondChoice);
    sendFinger(engine, SDL_EVENT_FINGER_UP, 2, secondChoice);
    require(!game->choosing() && game->vm().var(0x34e4) == 2,
            "Engine tap did not select the second Pmail choice");

    session.shutdown();
    runtime.session = nullptr;
    std::filesystem::remove_all(directory);
    std::cout << "[PmailTouchChoiceTest] tap selection and drag cancellation "
                 "passed\n";
    return 0;
  } catch (const std::exception &error) {
    if (!directory.empty())
      std::filesystem::remove_all(directory);
    std::cerr << "[PmailTouchChoiceTest] " << error.what() << '\n';
    return 1;
  }
}
