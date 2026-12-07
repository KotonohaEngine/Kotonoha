#include "SnowComponents.hpp"
#include "SnowSession.hpp"

#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/UI.hpp>
#include <SnowRadish/SnowAssets.hpp>
#include <SDL3/SDL.h>

#include "../../../tools/test_support/SyntheticSnowAssets.hpp"

#include <filesystem>
#include <iostream>
#include <stdexcept>

namespace {

void require(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

class TestRuntime final : public Kotonoha::Runtime {
public:
  TestRuntime() : Runtime("SnowTouchChoiceTest", "1", "snow-touch-test") {}
  SDL_Point viewport() const override { return {800, 600}; }
};

class SyntheticSnowChoice final : public SnowRadish::SnowChoice {
public:
  SyntheticSnowChoice(Kotonoha::Engine &engine, SnowRadish::SnowSession &session,
                      SnowRadish::SnowLinks &links)
      : SnowChoice(engine, session, links,
                   SnowRadish::SnowSession::ChoiceKind::Text) {}

protected:
  void layout() override {
    for (std::size_t i = 0; i < options.size(); ++i)
      options[i].hitBox = {120.0f, 160.0f + float(i) * 72.0f, 560.0f, 56.0f};
  }
};

SDL_FPoint normalizedPoint(Kotonoha::Engine &engine, float x, float y) {
  int width = 0, height = 0;
  require(SDL_GetWindowSize(&engine.GetWindow(), &width, &height),
          "cannot query Snow test window size");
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
          "Engine stopped while delivering Snow touch input");
}

} // namespace

int main() {
  try {
    const auto directory = std::filesystem::temp_directory_path() /
                           ("kotonoha-snow-touch-" +
                            std::to_string(SDL_GetTicksNS()));
    KotonohaTest::writeMinimalSnowAssets(directory);
    auto assets =
        std::make_shared<Kotonoha::Providers::SnowAssets>(directory);
    TestRuntime runtime;
    Kotonoha::EngineOptions options;
    options.persistSettings = false;
    options.rendererOverride = "software";
    options.skipEngineSplash = true;
    Kotonoha::Engine engine(runtime, options);
    runtime.SetState(Kotonoha::GameState::Gameplay);
    SnowRadish::SnowSession session(engine, assets);
    SnowRadish::SnowLinks links;
    SyntheticSnowChoice choice(engine, session, links);
    runtime.AddScene(&choice);

    int selected = -1;
    choice.setQuestion(
        "", {{"first", 0}, {"second", 1}},
        [&](int id, const std::string &) { selected = id; });
    const auto target = normalizedPoint(engine, 300, 188);
    sendFinger(engine, SDL_EVENT_FINGER_DOWN, 1, target);
    sendFinger(engine, SDL_EVENT_FINGER_UP, 1, target);
    require(selected == 0 && !choice.isActive(),
            "Engine tap did not select SnowChoice's first option");

    choice.setQuestion(
        "", {{"first", 0}, {"second", 1}},
        [&](int id, const std::string &) { selected = id; });
    selected = -1;
    const auto outside = normalizedPoint(engine, 0, 0);
    sendFinger(engine, SDL_EVENT_FINGER_DOWN, 2, target);
    sendFinger(engine, SDL_EVENT_FINGER_MOTION, 2, outside);
    sendFinger(engine, SDL_EVENT_FINGER_UP, 2, outside);
    require(selected == -1 && choice.isActive(),
            "SnowChoice activated after a dragged/canceled touch");

    runtime.RemoveScene(&choice);
    session.Shutdown();
    std::filesystem::remove_all(directory);
    std::cout << "[SnowTouchChoiceTest] tap selection and drag cancellation "
                 "passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "[SnowTouchChoiceTest] " << error.what() << '\n';
    return 1;
  }
}
