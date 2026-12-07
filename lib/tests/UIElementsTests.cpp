// The UI owns a tree of interactive elements. Input is routed against the
// tree declared by the previous frame, so pointer, touch, keyboard and
// mapped gamepad all resolve to the same element IDs.
#include <Kotonoha/core/UI.hpp>

#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void require(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

Kotonoha::UI::ElementOptions item(const std::string &key,
                                  bool focusable = true) {
  Kotonoha::UI::ElementOptions options;
  options.key = key;
  options.focusable = focusable;
  return options;
}

SDL_Event key(SDL_Keycode code, SDL_Keymod mod = SDL_KMOD_NONE) {
  SDL_Event event{};
  event.type = SDL_EVENT_KEY_DOWN;
  event.key.key = code;
  event.key.mod = mod;
  event.key.down = true;
  return event;
}

SDL_Event pointer(Uint32 type, float x, float y,
                  SDL_MouseID which = 0) {
  SDL_Event event{};
  event.type = type;
  event.button.button = SDL_BUTTON_LEFT;
  event.button.which = which;
  event.button.x = x;
  event.button.y = y;
  event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
  return event;
}

SDL_Event motion(float x, float y) {
  SDL_Event event{};
  event.type = SDL_EVENT_MOUSE_MOTION;
  event.motion.x = x;
  event.motion.y = y;
  return event;
}

SDL_Event finger(Uint32 type, SDL_FingerID id, float x, float y) {
  SDL_Event event{};
  event.type = type;
  event.tfinger.touchID = 7;
  event.tfinger.fingerID = id;
  event.tfinger.x = x;
  event.tfinger.y = y;
  return event;
}

SDL_Event pad(SDL_GamepadButton button) {
  SDL_Event event{};
  event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
  event.gbutton.button = button;
  event.gbutton.down = true;
  return event;
}

void declareMenu(Kotonoha::UI &ui, bool reverse = false,
                 bool modal = true) {
  ui.beginElements();
  Kotonoha::UI::ElementScope menu(ui, "menu", {0, 0, 400, 300});
  {
    Kotonoha::UI::ElementOptions modalOptions;
    modalOptions.modal = modal;
    Kotonoha::UI::ElementScope panel(ui, "panel", {10, 10, 300, 200},
                                     modalOptions);
    if (reverse) {
      ui.element({20, 60, 200, 40}, item("second"));
      ui.element({20, 10, 200, 40}, item("first"));
    } else {
      ui.element({20, 10, 200, 40}, item("first"));
      ui.element({20, 60, 200, 40}, item("second"));
    }
  }
  Kotonoha::UI::ElementScope hud(ui, "hud");
  ui.element({500, 500, 100, 40}, item("outside"));
  ui.endElements();
}

void testHierarchy() {
  Kotonoha::UI ui;
  declareMenu(ui);
  const auto &elements = ui.elements();
  require(elements.size() == 6, "scope and elements are all declared");
  const auto *menu = ui.findElement(elements[0].id);
  const auto *panel = ui.findElement(elements[1].id);
  const auto *first = ui.findElement(elements[2].id);
  require(menu && panel && first, "declared elements are addressable");
  require(first->parent == panel->id, "items are children of their panel");
  require(panel->parent == menu->id, "nested scopes keep the parent chain");
  require(first->path == "/menu/panel/first", "the scope path is stable");
  require(Kotonoha::UI::elementId(first->path) == first->id,
          "IDs derive from the scope path");
}

Kotonoha::UI::Interaction declareItem(Kotonoha::UI &ui,
                                      const std::string &key,
                                      SDL_FRect rect) {
  ui.beginElements();
  Kotonoha::UI::ElementScope menu(ui, "menu", {0, 0, 400, 300});
  Kotonoha::UI::ElementOptions modalOptions;
  modalOptions.modal = true;
  Kotonoha::UI::ElementScope panel(ui, "panel", {10, 10, 300, 200},
                                   modalOptions);
  const auto interaction = ui.element(rect, item(key));
  ui.endElements();
  return interaction;
}

void testKeyboardNavigationAndActivation() {
  Kotonoha::UI ui;
  declareMenu(ui);
  require(ui.routeEvent(key(SDLK_DOWN)), "Down navigates focus");
  require(ui.focusedElement() != 0, "first focusable receives focus");
  const auto first = ui.focusedElement();
  require(ui.routeEvent(key(SDLK_DOWN)), "Down moves to the next element");
  const auto second = ui.focusedElement();
  require(second != first, "focus advanced");
  require(ui.routeEvent(key(SDLK_TAB)), "Tab wraps focus");
  require(ui.focusedElement() == first, "Tab wraps to the first element");
  require(ui.routeEvent(key(SDLK_UP)), "Up wraps backwards");
  require(ui.focusedElement() == second, "Up wraps to the last element");

  declareMenu(ui);
  ui.focusElement(second);
  require(ui.routeEvent(key(SDLK_RETURN)), "Enter activates the focused item");
  // Widgets are declared by the next frame and consume the queued activation
  // before endElements() drops whatever nobody claimed.
  const auto interaction = declareItem(ui, "second", {20, 60, 200, 40});
  require(interaction.activated, "activation is delivered to its widget");
  require(!ui.consumeActivation(second), "activation is one-shot");
}

void testModalIsolation() {
  Kotonoha::UI ui;
  declareMenu(ui);
  ui.routeEvent(motion(550, 520));
  require(ui.hoveredElement() == 0,
          "a modal subtree blocks hover on elements behind it");
  ui.routeEvent(pointer(SDL_EVENT_MOUSE_BUTTON_DOWN, 550, 520));
  require(ui.focusedElement() == 0,
          "a modal subtree blocks pointer focus behind it");
  ui.routeEvent(motion(30, 30));
  require(ui.hoveredElement() != 0, "elements inside the modal stay active");
}

void testPointerAndTouch() {
  Kotonoha::UI ui;
  declareMenu(ui);
  require(ui.routeEvent(motion(30, 30)), "mouse motion hits the first item");
  const auto first = ui.hoveredElement();
  require(ui.routeEvent(pointer(SDL_EVENT_MOUSE_BUTTON_DOWN, 30, 30)),
          "mouse down is captured");
  require(ui.focusedElement() == first, "mouse down focuses the item");
  require(declareItem(ui, "first", {20, 10, 200, 40}).activated,
          "a mouse click activates on press");

  declareMenu(ui); // Rebuild the full menu before the touch down hit test.
  ui.routeEvent(
      pointer(SDL_EVENT_MOUSE_BUTTON_DOWN, 30, 70, SDL_TOUCH_MOUSEID));
  require(!declareItem(ui, "second", {20, 60, 200, 40}).activated,
          "touch waits for the release before activating");
  ui.routeEvent(
      pointer(SDL_EVENT_MOUSE_BUTTON_UP, 30, 70, SDL_TOUCH_MOUSEID));
  require(declareItem(ui, "second", {20, 60, 200, 40}).activated,
          "touch activates on release");

  declareMenu(ui);
  require(ui.routeEvent(finger(SDL_EVENT_FINGER_DOWN, 1, 0.075f, 0.233f),
                        0, {400, 300}),
          "normalized finger-down hits the second menu item");
  const bool fingerUpHandled =
      ui.routeEvent(finger(SDL_EVENT_FINGER_UP, 1, 0.075f, 0.233f), 0,
                    {400, 300});
  require(fingerUpHandled &&
              ui.consumeActivation(
                  Kotonoha::UI::elementId("/menu/panel/second")),
          "direct finger tap activates on release");

  declareMenu(ui);
  ui.routeEvent(finger(SDL_EVENT_FINGER_DOWN, 2, 0.075f, 0.233f), 0,
                {400, 300});
  ui.routeEvent(finger(SDL_EVENT_FINGER_DOWN, 3, 0.1f, 0.25f), 0,
                {400, 300});
  ui.routeEvent(finger(SDL_EVENT_FINGER_UP, 2, 0.075f, 0.233f), 0,
                {400, 300});
  require(!ui.consumeActivation(
              Kotonoha::UI::elementId("/menu/panel/second")),
          "a second finger cancels button activation");
  ui.routeEvent(finger(SDL_EVENT_FINGER_UP, 3, 0.1f, 0.25f), 0,
                {400, 300});

  declareMenu(ui);
  ui.routeEvent(finger(SDL_EVENT_FINGER_DOWN, 6, 0.075f, 0.233f), 0,
                {400, 300});
  ui.routeEvent(finger(SDL_EVENT_FINGER_DOWN, 7, 0.1f, 0.25f), 0,
                {400, 300});
  ui.routeEvent(finger(SDL_EVENT_FINGER_UP, 6, 0.075f, 0.233f), 0,
                {400, 300});
  ui.routeEvent(finger(SDL_EVENT_FINGER_DOWN, 8, 0.075f, 0.1f), 0,
                {400, 300});
  ui.routeEvent(finger(SDL_EVENT_FINGER_UP, 8, 0.075f, 0.1f), 0,
                {400, 300});
  require(!ui.consumeActivation(
              Kotonoha::UI::elementId("/menu/panel/first")),
          "a third finger cannot activate while a canceled gesture remains active");
  ui.routeEvent(finger(SDL_EVENT_FINGER_UP, 7, 0.1f, 0.25f), 0,
                {400, 300});
  ui.routeEvent(finger(SDL_EVENT_FINGER_DOWN, 9, 0.075f, 0.233f), 0,
                {400, 300});
  ui.routeEvent(finger(SDL_EVENT_FINGER_UP, 9, 0.075f, 0.233f), 0,
                {400, 300});
  require(ui.consumeActivation(
              Kotonoha::UI::elementId("/menu/panel/second")),
          "single-finger taps resume after all canceled contacts end");

  declareMenu(ui);
  ui.routeEvent(finger(SDL_EVENT_FINGER_DOWN, 4, 0.075f, 0.233f), 0,
                {400, 300});
  ui.routeEvent(finger(SDL_EVENT_FINGER_MOTION, 4, 0.075f, 0.4f), 0,
                {400, 300});
  ui.routeEvent(finger(SDL_EVENT_FINGER_UP, 4, 0.075f, 0.4f), 0,
                {400, 300});
  require(!ui.consumeActivation(
              Kotonoha::UI::elementId("/menu/panel/second")),
          "dragging a touch outside a button cancels the tap");

  declareMenu(ui);
  ui.routeEvent(finger(SDL_EVENT_FINGER_DOWN, 10, 0.075f, 0.233f), 0,
                {400, 300});
  SDL_Event focusLost{};
  focusLost.type = SDL_EVENT_WINDOW_FOCUS_LOST;
  ui.routeEvent(focusLost);
  ui.routeEvent(finger(SDL_EVENT_FINGER_DOWN, 11, 0.075f, 0.233f), 0,
                {400, 300});
  ui.routeEvent(finger(SDL_EVENT_FINGER_UP, 11, 0.075f, 0.233f), 0,
                {400, 300});
  require(ui.consumeActivation(
              Kotonoha::UI::elementId("/menu/panel/second")),
          "focus loss clears stale contacts so later taps work");
}

void testGamepadMapping() {
  Kotonoha::UI ui;
  declareMenu(ui);
  require(ui.routeEvent(pad(SDL_GAMEPAD_BUTTON_DPAD_DOWN)),
          "the D-pad navigates focus through the mapped key event");
  const auto first = ui.focusedElement();
  require(first != 0, "D-pad sets focus");
  require(ui.routeEvent(pad(SDL_GAMEPAD_BUTTON_EAST)),
          "the east face button activates");
  require(declareItem(ui, "first", {20, 10, 200, 40}).activated,
          "gamepad activation reaches the focused widget");
}

void testIdentityStability() {
  Kotonoha::UI ui;
  declareMenu(ui, false);
  const auto forward = ui.elements();
  declareMenu(ui, true);
  const auto reverse = ui.elements();
  require(forward[2].id == reverse[3].id,
          "the same key keeps its ID when declaration order changes");
  require(forward[3].id == reverse[2].id,
          "IDs follow keys, not positions");
  require(forward[2].id != forward[3].id, "distinct keys have distinct IDs");
}

void testDuplicateKeys() {
  Kotonoha::UI ui;
  ui.beginElements();
  const auto first = ui.element({0, 0, 10, 10}, item("item"));
  const auto second = ui.element({0, 10, 10, 10}, item("item"));
  ui.endElements();
  require(first.id != second.id, "duplicate sibling keys stay distinct");
  require(ui.findElement(first.id)->path == "/item",
          "the first duplicate keeps the plain path");
  require(ui.findElement(second.id)->path == "/item#2",
          "later duplicates get an ordinal suffix");
}

void testDisabledElement() {
  Kotonoha::UI ui;
  auto disabled = item("disabled");
  disabled.enabled = false;
  ui.beginElements();
  ui.element({0, 0, 100, 40}, disabled);
  ui.element({0, 50, 100, 40}, item("enabled"));
  ui.endElements();
  ui.routeEvent(motion(50, 20));
  require(ui.hoveredElement() == 0, "disabled elements cannot be hovered");
  require(ui.routeEvent(key(SDLK_DOWN)), "navigation skips disabled items");
  require(ui.focusedElement() == ui.elements()[1].id,
          "the enabled element receives focus");
}

void testCoordinateSpaces() {
  Kotonoha::UI ui;
  ui.beginElements();
  Kotonoha::UI::ElementOptions wide;
  wide.key = "wide";
  wide.focusable = true;
  const auto wideId = ui.element({10, 10, 100, 40}, wide).id;
  Kotonoha::UI::ElementOptions port;
  port.key = "port";
  port.focusable = true;
  port.space = 1; // A 640x448 port viewport, declared later.
  const auto portId = ui.element({10, 10, 100, 40}, port).id;
  ui.endElements();
  ui.routeEvent(motion(20, 20));
  require(ui.hoveredElement() == wideId,
          "space 0 must ignore overlapping elements from another space");
  ui.routeEvent(pointer(SDL_EVENT_MOUSE_BUTTON_DOWN, 20, 20), 1);
  require(ui.focusedElement() == portId,
          "space 1 must hit only the port element");
}

} // namespace

int main() {
  try {
    testHierarchy();
    testKeyboardNavigationAndActivation();
    testModalIsolation();
    testPointerAndTouch();
    testGamepadMapping();
    testIdentityStability();
    testDuplicateKeys();
    testDisabledElement();
    testCoordinateSpaces();
  } catch (const std::exception &error) {
    std::cerr << "FAILED: " << error.what() << '\n';
    return 1;
  }
  std::cout << "UI element tests passed\n";
  return 0;
}


