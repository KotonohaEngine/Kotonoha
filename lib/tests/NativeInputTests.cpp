#include <Kotonoha/components/ChoiceQuestionScene.hpp>
#include <Kotonoha/components/SettingsMenu.hpp>
#include <Kotonoha/components/SplashScreen.hpp>
#include <Kotonoha/components/TextInputDialog.hpp>
#include <Kotonoha/components/TextInputForm.hpp>
#include <Kotonoha/components/VNManager.hpp>
#include <Kotonoha/components/VNTextBox.hpp>
#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/Runtime.hpp>
#include <Kotonoha/core/UI.hpp>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using namespace Kotonoha;
void require(bool ok, const char *message) {
  if (!ok)
    throw std::runtime_error(message);
}
SDL_Event pad(Uint8 button) {
  SDL_Event event{};
  event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  event.gbutton.button = button;
  event.gbutton.down = true;
  return event;
}
SDL_Event key(SDL_Keycode code) {
  SDL_Event event{};
  event.type = SDL_EVENT_KEY_DOWN;
  event.key.key = code;
  return event;
}
SDL_Event finger(Uint32 type, float x, float y, SDL_FingerID id = 1) {
  SDL_Event event{};
  event.type = type;
  event.tfinger.touchID = 1;
  event.tfinger.fingerID = id;
  event.tfinger.x = x;
  event.tfinger.y = y;
  return event;
}
SDL_Event release(float x, float y) {
  SDL_Event event{};
  event.type = SDL_EVENT_MOUSE_BUTTON_UP;
  event.button.which = SDL_TOUCH_MOUSEID;
  event.button.button = SDL_BUTTON_LEFT;
  event.button.x = x;
  event.button.y = y;
  return event;
}
SDL_Event press(float x, float y) {
  SDL_Event event{};
  event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  event.button.which = SDL_TOUCH_MOUSEID;
  event.button.button = SDL_BUTTON_LEFT;
  event.button.down = true;
  event.button.x = x;
  event.button.y = y;
  return event;
}
class TestRuntime : public Runtime {
public:
  bool nativeTouch = false;
  TestRuntime() : Runtime("Native input", "1", "native-input-test") {}
  bool continuousTouch() const override { return nativeTouch; }
};
class RecordingScene : public Scene {
public:
  int clicks = 0, fingerDowns = 0, fingerUps = 0;
  float lastX = -1, lastY = -1;
  float wheelY = 0;
  float fingerX = -1, fingerY = -1, fingerDx = 0, fingerDy = 0;
  explicit RecordingScene(Engine &engine) : Scene(engine) {}
  bool handleEvent(EventRef event) override {
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
      ++clicks;
      lastX = event.button.x;
      lastY = event.button.y;
    } else if (event.type == SDL_EVENT_FINGER_DOWN) {
      ++fingerDowns;
    } else if (event.type == SDL_EVENT_FINGER_UP) {
      ++fingerUps;
    } else if (event.type == SDL_EVENT_MOUSE_WHEEL) {
      wheelY += event.wheel.y;
    } else if (event.type == SDL_EVENT_FINGER_MOTION) {
      fingerX = event.tfinger.x;
      fingerY = event.tfinger.y;
      fingerDx = event.tfinger.dx;
      fingerDy = event.tfinger.dy;
    }
    return true;
  }
  bool capturesInput() const override { return true; }
};
class MouseOnlyScene : public Scene {
public:
  int clicks = 0;
  explicit MouseOnlyScene(Engine &engine) : Scene(engine) {}
  bool handleEvent(EventRef event) override {
    if (event.type != SDL_EVENT_MOUSE_BUTTON_DOWN)
      return false;
    ++clicks;
    return true;
  }
};
class TextBox : public VNTextBox {
public:
  int menus = 0, logs = 0;
  explicit TextBox(Engine &engine) : VNTextBox(engine, "", "Text") {}

protected:
  void openMenu() override { ++menus; }
  void openBacklog() override { ++logs; }
};
void choices(Engine &engine) {
  int choice = -1;
  ChoiceQuestionScene scene(
      engine, "Choose", {{"First", 0}, {"Second", 1}},
      [&](int value, const std::string &) { choice = value; });
  scene.onEvent(pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
  scene.onEvent(pad(SDL_GAMEPAD_BUTTON_EAST));
  require(choice == 1, "Raw controller navigates and confirms native choices");
  auto reset = [&] {
    choice = -1;
    scene.setQuestion("Choose", {{"First", 0}, {"Second", 1}},
                      [&](int value, const std::string &) { choice = value; });
  };
  reset();
  scene.render(engine.GetRenderer(), 0);
  SDL_FRect firstBox{}, secondBox{};
  for (const auto &element : engine.GetUI().elements())
    if (element.label == "First")
      firstBox = element.rect;
    else if (element.label == "Second")
      secondBox = element.rect;
  SDL_Event hover{};
  hover.type = SDL_EVENT_MOUSE_MOTION;
  hover.motion.x = secondBox.x + secondBox.w * 0.5f;
  hover.motion.y = secondBox.y + secondBox.h * 0.5f;
  scene.onEvent(hover);
  require(engine.GetUI().hoveredElement() != 0,
          "Physical mouse motion hits a declared choice item");
  scene.onEvent(key(SDLK_KP_ENTER));
  require(choice == 1,
          "Physical mouse hover updates selection for keypad confirmation");
  reset();
  scene.render(engine.GetRenderer(), 0);
  const float tapX = firstBox.x + firstBox.w * 0.5f;
  const float tapY = firstBox.y + firstBox.h * 0.5f;
  scene.onEvent(finger(SDL_EVENT_FINGER_DOWN, tapX / 1280.f, tapY / 720.f));
  scene.onEvent(press(tapX, tapY));
  scene.onEvent(finger(SDL_EVENT_FINGER_MOTION, .3f, .1f));
  scene.onEvent(finger(SDL_EVENT_FINGER_UP, .3f, .1f));
  scene.onEvent(release(384, 72));
  require(choice == -1 && scene.isActive(),
          "A touch scroll cannot select a choice on release");
  scene.onEvent(finger(SDL_EVENT_FINGER_DOWN, tapX / 1280.f, tapY / 720.f));
  scene.onEvent(press(tapX, tapY));
  scene.onEvent(finger(SDL_EVENT_FINGER_UP, tapX / 1280.f, tapY / 720.f));
  scene.onEvent(release(tapX, tapY));
  require(choice == 0, "A fresh touch tap selects after a canceled scroll");
  reset();
  scene.onEvent(finger(SDL_EVENT_FINGER_DOWN, .3f, .3f));
  scene.onEvent(finger(SDL_EVENT_FINGER_CANCELED, .3f, .3f));
  scene.onEvent(release(250, 205));
  require(choice == -1, "Canceled touch never confirms a choice");
  scene.hide();
  require(!scene.onEvent(release(250, 205)),
          "An inactive choice cannot consume a canceled touch release");
}
void touchChoiceThroughEngine(Engine &engine, TestRuntime &runtime) {
  SDL_SetWindowSize(&engine.GetWindow(), 1280, 720);
  engine.Iterate();
  int selected = -1;
  ChoiceQuestionScene scene(
      engine, "Touch choice", {{"First", 0}, {"Second", 1}},
      [&](int value, const std::string &) { selected = value; });
  runtime.SetState(GameState::Gameplay);
  runtime.AddScene(&scene);
  scene.render(engine.GetRenderer(), 0);
  SDL_FRect first{};
  for (const auto &element : engine.GetUI().elements())
    if (element.label == "First")
      first = element.rect;
  require(first.w > 0 && first.h > 0,
          "The integrated touch choice declares its first hit target");
  const float x = first.x + first.w * .5f;
  const float y = first.y + first.h * .5f;
  auto dragDown = finger(SDL_EVENT_FINGER_DOWN, x / 1280.f, y / 720.f);
  require(engine.Event(&dragDown) == SDL_APP_CONTINUE,
          "Engine accepts touch-down before a choice-list drag");
  auto dragMotion = finger(SDL_EVENT_FINGER_MOTION, .05f, .05f);
  require(engine.Event(&dragMotion) == SDL_APP_CONTINUE,
          "Engine keeps the choice runtime alive during a touch drag");
  auto dragUp = finger(SDL_EVENT_FINGER_UP, .05f, .05f);
  require(engine.Event(&dragUp) == SDL_APP_CONTINUE && selected == -1,
          "Dragging out of a shared choice never activates it");
  auto down = finger(SDL_EVENT_FINGER_DOWN, x / 1280.f, y / 720.f);
  require(engine.Event(&down) == SDL_APP_CONTINUE,
          "Engine keeps the choice runtime alive on touch-down");
  auto up = finger(SDL_EVENT_FINGER_UP, x / 1280.f, y / 720.f);
  require(engine.Event(&up) == SDL_APP_CONTINUE,
          "Engine keeps the choice runtime alive on touch-up");
  require(selected == 0,
          "A complete touch tap through Engine selects the shared VN choice");
  runtime.RemoveScene(&scene);
}
void touchTapForMouseOnlyRuntime(Engine &engine, TestRuntime &runtime) {
  MouseOnlyScene scene(engine);
  runtime.SetState(GameState::Gameplay);
  runtime.AddScene(&scene);
  auto down = finger(SDL_EVENT_FINGER_DOWN, .5f, .5f, 17);
  auto up = finger(SDL_EVENT_FINGER_UP, .5f, .5f, 17);
  require(engine.Event(&down) == SDL_APP_CONTINUE &&
              engine.Event(&up) == SDL_APP_CONTINUE,
          "Engine keeps a mouse-only runtime active during a touch tap");
  require(scene.clicks == 1,
          "Engine synthesizes one mouse activation for an unconsumed touch tap");
  runtime.RemoveScene(&scene);
}
void canceledTouchThroughEngine(Engine &engine, TestRuntime &runtime) {
  MouseOnlyScene scene(engine);
  runtime.nativeTouch = false;
  runtime.SetState(GameState::Gameplay);
  runtime.AddScene(&scene);

  auto down = finger(SDL_EVENT_FINGER_DOWN, .5f, .5f, 27);
  auto canceled = finger(SDL_EVENT_FINGER_CANCELED, .5f, .5f, 27);
  require(engine.Event(&down) == SDL_APP_CONTINUE &&
              engine.Event(&canceled) == SDL_APP_CONTINUE,
          "Engine accepts canceled touch through mouse-only runtime");
  require(scene.clicks == 0,
          "Canceled touch never synthesizes a mouse activation");

  auto interrupted = finger(SDL_EVENT_FINGER_DOWN, .5f, .5f, 28);
  require(engine.Event(&interrupted) == SDL_APP_CONTINUE,
          "Engine accepts touch before focus loss");
  SDL_Event focusLost{};
  focusLost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
  require(engine.Event(&focusLost) == SDL_APP_CONTINUE,
          "Engine handles focus loss during a touch press");
  require(scene.clicks == 0,
          "Focus loss releases touch without synthesizing a click");

  runtime.RemoveScene(&scene);
}
void continuousTouchThroughEngine(Engine &engine, TestRuntime &runtime) {
  RecordingScene scene(engine);
  runtime.nativeTouch = true;
  runtime.SetState(GameState::Gameplay);
  runtime.AddScene(&scene);
  auto down = finger(SDL_EVENT_FINGER_DOWN, .5f, .5f, 18);
  auto up = finger(SDL_EVENT_FINGER_UP, .5f, .5f, 18);
  require(engine.Event(&down) == SDL_APP_CONTINUE &&
              engine.Event(&up) == SDL_APP_CONTINUE,
          "Engine keeps a continuous-touch runtime active during a tap");
  require(scene.fingerDowns == 1 && scene.fingerUps == 1,
          "Continuous-touch runtimes receive the raw finger lifecycle");
  require(scene.clicks == 1,
          "A continuous-touch tap synthesizes exactly one mouse activation");
  runtime.RemoveScene(&scene);
  runtime.nativeTouch = false;
}
void settings(Engine &engine) {
  auto &menu = engine.GetSettingsMenu();
  const float original = engine.GetSettings().masterVolume;
  menu.open();
  menu.onEvent(key(SDLK_TAB)); // Sound page, selected master volume.
  menu.onEvent(pad(SDL_GAMEPAD_BUTTON_DPAD_LEFT));
  menu.onEvent(key(SDLK_END)); // Apply and save.
  menu.onEvent(pad(SDL_GAMEPAD_BUTTON_EAST));
  require(!menu.isOpen(),
          "Controller confirmation applies and closes settings");
  require(std::abs(engine.GetSettings().masterVolume -
                   std::max(0.f, original - .05f)) < .001f,
          "Controller left adjusts native settings sliders");
  menu.open();
  SDL_Event smoothWheel{};
  smoothWheel.type = SDL_EVENT_MOUSE_WHEEL;
  smoothWheel.wheel.y = -0.25f;
  require(menu.onEvent(smoothWheel),
          "Settings menu consumes fractional touchpad wheel deltas");
  menu.onEvent(pad(SDL_GAMEPAD_BUTTON_SOUTH));
  require(!menu.isOpen(), "Controller cancel closes settings");
}
void story(Engine &engine) {
  VNManager manager(engine);
  ScriptNode line;
  line.id = 0;
  line.text = "A line";
  line.nextNodeId = -1;
  manager.loadScript({line});
  manager.startScript();
  GetVNTextBoxRuntime(engine, "", "", 30).completeDialogue();
  manager.onEvent(pad(SDL_GAMEPAD_BUTTON_EAST));
  require(manager.isFinished(),
          "Raw controller confirms the generic VN script");
  manager.startScript();
  GetVNTextBoxRuntime(engine, "", "", 30).completeDialogue();
  manager.onEvent(finger(SDL_EVENT_FINGER_DOWN, .3f, .3f));
  auto down = release(250, 205);
  down.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  manager.onEvent(down);
  require(!manager.isFinished(),
          "Touch press waits for release before story advance");
  manager.onEvent(finger(SDL_EVENT_FINGER_MOTION, .3f, .1f));
  manager.onEvent(finger(SDL_EVENT_FINGER_UP, .3f, .1f));
  manager.onEvent(release(250, 205));
  require(!manager.isFinished(),
          "Touch scrolling cannot advance the generic VN story");
  manager.onEvent(finger(SDL_EVENT_FINGER_DOWN, .3f, .3f));
  manager.onEvent(finger(SDL_EVENT_FINGER_UP, .3f, .3f));
  manager.onEvent(release(250, 205));
  require(manager.isFinished(), "Touch tap advances the generic VN story once");
  SplashScreen splash(engine, {"first.png", "second.png"});
  splash.handleEvent(pad(SDL_GAMEPAD_BUTTON_EAST));
  require(!splash.finished(),
          "Splash controller confirmation advances only one item");
  splash.handleEvent(key(SDLK_RETURN));
  require(splash.finished(),
          "Keyboard and controller share splash confirmation");
}
void dialogs(Engine &engine) {
  std::vector<std::string> submitted;
  TextInputForm form(engine);
  form.configure(
      "Names", {{"First", "A", "A"}, {"Second", "B", "B"}},
      [&](const auto &values) {
        submitted = values;
        return std::string{};
      },
      [] {});
  form.onEvent(pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN));
  SDL_Event text{};
  text.type = SDL_EVENT_TEXT_INPUT;
  text.text.text = "!!";
  require(form.onEvent(text), "Text input is consumed by the focused form");
  auto repeatedBackspace = key(SDLK_BACKSPACE);
  repeatedBackspace.key.repeat = true;
  require(form.onEvent(repeatedBackspace),
          "Held backspace repeats inside multi-field text forms");
  form.onEvent(key(SDLK_KP_ENTER));
  require(
      submitted == std::vector<std::string>({"A", "B!"}),
      "Controller changes the text form field and submits its complete values");
  form.close();
  bool canceled = false;
  TextInputDialog dialog(
      engine, "Save", [](const auto &) {}, [&] { canceled = true; });
  dialog.onEvent(pad(SDL_GAMEPAD_BUTTON_SOUTH));
  require(canceled, "Controller cancel reaches the native text dialog");
  bool stoppedBeforeCallback = false;
  dialog.configure(
      "Save",
      [&](const auto &) {
        stoppedBeforeCallback = !SDL_TextInputActive(&engine.GetWindow());
        // A following dialog may start editing synchronously in this callback.
        SDL_StartTextInput(&engine.GetWindow());
      },
      [] {});
  dialog.update();
  dialog.onEvent(pad(SDL_GAMEPAD_BUTTON_EAST));
  require(stoppedBeforeCallback && SDL_TextInputActive(&engine.GetWindow()),
          "Submitting stops the old editor without stopping one opened by its "
          "callback");
  SDL_StopTextInput(&engine.GetWindow());
  TextBox box(engine);
  box.onEvent(pad(SDL_GAMEPAD_BUTTON_SOUTH));
  box.handleEvent(pad(SDL_GAMEPAD_BUTTON_BACK));
  require(box.menus == 1 && box.logs == 1,
          "Both textbox event APIs use native controller navigation");
}
void mouseThroughEngine(Engine &engine, TestRuntime &runtime) {
  RecordingScene scene(engine);
  runtime.SetState(GameState::Gameplay);
  runtime.AddScene(&scene);
  // Half-size output forces a non-identity letterbox transform: a click at
  // (300, 200) in window space must reach the 1280x720 Novel scene at
  // (600, 400), while wheel deltas stay untouched.
  SDL_SetWindowSize(&engine.GetWindow(), 640, 360);
  engine.Iterate();
  SDL_Event click{};
  click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  click.button.button = SDL_BUTTON_LEFT;
  click.button.down = true;
  click.button.x = 300;
  click.button.y = 200;
  engine.Event(&click);
  require(scene.clicks == 1 && scene.lastX == 600 && scene.lastY == 400,
          "A physical mouse click reaches the scene with logical coordinates");
  click.button.which = SDL_TOUCH_MOUSEID;
  engine.Event(&click);
  require(scene.clicks == 1, "SDL's touch-emulated click cannot activate twice");
  SDL_Event wheel{};
  wheel.type = SDL_EVENT_MOUSE_WHEEL;
  wheel.wheel.y = 2;
  wheel.wheel.mouse_x = 300;
  wheel.wheel.mouse_y = 200;
  engine.Event(&wheel);
  require(scene.wheelY == 2, "Wheel scroll deltas survive coordinate mapping");
  SDL_SetWindowSize(&engine.GetWindow(), 640, 480);
  engine.Iterate();
  auto motion = finger(SDL_EVENT_FINGER_MOTION, .5f, .5f);
  motion.tfinger.dx = .125f;
  motion.tfinger.dy = .125f;
  engine.Event(&motion);
  require(std::abs(scene.fingerX - .5f) < .001f &&
              std::abs(scene.fingerY - .5f) < .001f &&
              std::abs(scene.fingerDx - .125f) < .001f &&
              std::abs(scene.fingerDy - 1.f / 6.f) < .001f,
          "Letterboxed touch coordinates and normalized deltas agree");
  const auto fitted = UI::toFrame(motion, UI::fit({1280, 720}, {640, 480}));
  require(std::abs(fitted.tfinger.x - .5f) < .001f &&
              std::abs(fitted.tfinger.y - .5f) < .001f &&
              std::abs(fitted.tfinger.dx - .125f) < .001f &&
              std::abs(fitted.tfinger.dy - 1.f / 6.f) < .001f,
          "Fitted component maps raw touch and delta like mouse coordinates");
  TouchPointer pointer;
  SDL_Event synthetic{};
  auto press = finger(SDL_EVENT_FINGER_DOWN, .3f, .3f);
  require(!pointer.translate(press, engine.GetWindow(), synthetic, false),
          "Discrete touch does not send a premature mouse press");
  auto lift = finger(SDL_EVENT_FINGER_UP, .3f, .3f);
  require(!pointer.translate(lift, engine.GetWindow(), synthetic, true),
          "Switching touch modes cannot create an orphan mouse release");
  require(pointer.translate(press, engine.GetWindow(), synthetic, true) &&
              synthetic.type == SDL_EVENT_MOUSE_BUTTON_DOWN,
          "Continuous touch sends the initial press");
  auto lost = key(SDLK_UNKNOWN);
  lost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
  require(pointer.translate(lost, engine.GetWindow(), synthetic, false) &&
              synthetic.type == SDL_EVENT_MOUSE_BUTTON_UP &&
              synthetic.button.x < 0 && synthetic.button.y < 0,
          "Focus loss cancels a delivered pointer even after mode changes");
  int pointerWidth = 0, pointerHeight = 0;
  SDL_GetWindowSize(&engine.GetWindow(), &pointerWidth, &pointerHeight);
  const auto edgePress = finger(SDL_EVENT_FINGER_DOWN, 1.0f, 1.0f, 29);
  require(pointer.translate(edgePress, engine.GetWindow(), synthetic, true) &&
              synthetic.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
              synthetic.button.x < pointerWidth &&
              synthetic.button.y < pointerHeight,
          "TouchPointer keeps right/bottom edge presses inside the window");
  runtime.RemoveScene(&scene);
}
} // namespace
int main() {
  try {
    TestRuntime runtime;
    EngineOptions options;
    options.persistSettings = false;
    options.rendererOverride = "software";
    options.skipEngineSplash = true;
    Engine engine(runtime, options);
    choices(engine);
    touchChoiceThroughEngine(engine, runtime);
    touchTapForMouseOnlyRuntime(engine, runtime);
    canceledTouchThroughEngine(engine, runtime);
    continuousTouchThroughEngine(engine, runtime);
    settings(engine);
    dialogs(engine);
    story(engine);
    mouseThroughEngine(engine, runtime);
    std::cout << "Native controller and touch input passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
