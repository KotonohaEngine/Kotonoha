#include <Kotonoha/components/GameMenu.hpp>
#include <Kotonoha/core/UI.hpp>
#include <Kotonoha/events/ControllerEvent.hpp>

namespace Kotonoha {

GameMenu::GameMenu(Engine &engineRef) : Scene(engineRef) { isOpen = true; }

std::string GameMenu::itemLabel(int index) const {
  static const char *labels[]{"New Game", "Load Game", "Settings", "Quit Game"};
  return index >= 0 && index < 4 ? labels[index] : "";
}

SDL_FRect GameMenu::itemRect(int index) const {
  return {460, 250.0f + index * 60, 360, 48};
}

void GameMenu::activate(int index) {
  if (index == 0) {
    engine.GetRuntime().SetState(GameState::Gameplay);
    engine.GetRuntime().init(engine);
  } else if (index == 1) {
    if (onResumeCb)
      onResumeCb();
    else
      SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "No load handler registered");
  } else if (index == 2) {
    if (onSettingsCb)
      onSettingsCb();
    else
      engine.openSettings();
  } else if (index == 3) {
    if (onQuitCb)
      onQuitCb();
    else {
      SDL_Event quit{};
      quit.type = SDL_EVENT_QUIT;
      SDL_PushEvent(&quit);
    }
  }
}

bool GameMenu::onEvent(EventRef rawEvent) {
  if (!isVisible())
    return false;
  const auto event = MapControllerEvent(rawEvent);
  if (!touchActivation.accept(event))
    return true;
  const int count = itemCount();
  if (count <= 0)
    return false;
  // Keyboard and gamepad (mapped to keys by MapControllerEvent) keep the
  // authored menu semantics: confirm activates the current selection even
  // when the element tree is one frame stale after a state change.
  if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
    if (event.key.key == SDLK_DOWN)
      selected = (selected + 1) % count;
    else if (event.key.key == SDLK_UP)
      selected = (selected + count - 1) % count;
    else if (event.key.key == SDLK_RETURN || event.key.key == SDLK_SPACE ||
             event.key.key == SDLK_KP_ENTER) {
      activate(selected);
      return true;
    }
    return true;
  }
  // Pointer and touch resolve through the UI element tree.
  if (event.type != SDL_EVENT_MOUSE_MOTION &&
      event.type != SDL_EVENT_MOUSE_BUTTON_DOWN &&
      event.type != SDL_EVENT_MOUSE_BUTTON_UP)
    return false;
  auto &ui = engine.GetUI();
  ui.routeEvent(event);
  for (int i = 0; i < count; ++i)
    if (i < static_cast<int>(itemElementIds.size()) &&
        ui.consumeActivation(itemElementIds[static_cast<size_t>(i)])) {
      selected = i;
      activate(i);
      return true;
    }
  for (int i = 0; i < static_cast<int>(itemElementIds.size()); ++i)
    if (itemElementIds[static_cast<size_t>(i)] == ui.focusedElement())
      selected = i;
  return false;
}

void GameMenu::update() {}

void GameMenu::render(RendererRef renderer, float) {
  if (!isVisible())
    return;
  auto &ui = engine.GetUI();
  ui.backdrop(renderer);
  renderTitle(renderer);
  UI::ElementFrame frame(ui);
  UI::ElementOptions panelOptions;
  panelOptions.modal = true;
  UI::ElementScope menu(ui, "game-menu", {440, 150, 400, 340},
                        panelOptions);
  itemElementIds.clear();
  for (int i = 0; i < itemCount(); ++i) {
    UI::ElementOptions itemOptions;
    itemOptions.key = "item" + std::to_string(i);
    itemOptions.label = itemLabel(i);
    itemOptions.focusable = true;
    itemOptions.autofocus = selected == i;
    itemElementIds.push_back(ui.element(itemRect(i), itemOptions).id);
    renderItem(renderer, i, selected == i);
  }
}

void GameMenu::renderTitle(RendererRef renderer) {
  engine.GetUI().text(renderer, "Kotonoha", 460, 170, 360,
                      {255, 215, 100, 255});
}

void GameMenu::renderItem(RendererRef renderer, int index, bool focused) {
  engine.GetUI().button(renderer, itemRect(index), itemLabel(index), focused);
}

GameMenu &GetGameMenuRuntime(Engine &engineRef) {
  auto &menu = engineRef.sharedScene<GameMenu>();
  return menu;
}

} // namespace Kotonoha
