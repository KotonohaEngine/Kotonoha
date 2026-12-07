#include <SummerRadish/SummerAssets.hpp>
#include <SummerRuntime.hpp>

#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/Scene.hpp>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;

void require(bool value, const char *message) {
  if (!value)
    throw std::runtime_error(message);
}

void appendU32(Bytes &bytes, std::uint32_t value) {
  for (unsigned shift = 0; shift < 32; shift += 8)
    bytes.push_back(static_cast<std::uint8_t>(value >> shift));
}

Bytes meoPackEntry(const std::string &name, const std::string &contents) {
  require(name.size() < 256 && name.size() * 2 + 10 < 256,
          "Synthetic CMP directory entry must fit in one literal block");
  Bytes directory(10 + name.size() * 2, 0);
  directory[4] = static_cast<std::uint8_t>(name.size());
  for (std::size_t i = 0; i < name.size(); ++i)
    directory[10 + i * 2] = static_cast<std::uint8_t>(name[i]);

  Bytes pack(contents.begin(), contents.end());
  appendU32(pack, static_cast<std::uint32_t>(directory.size()));
  pack.push_back(static_cast<std::uint8_t>(directory.size() - 1));
  pack.insert(pack.end(), directory.begin(), directory.end());
  pack.insert(pack.end(), {'P', 'A', 'C', 'K'});
  appendU32(pack, static_cast<std::uint32_t>(contents.size()));
  return pack;
}

struct TempDirectory {
  std::filesystem::path path =
      std::filesystem::temp_directory_path() /
      ("kotonoha-meo-input-" + std::to_string(SDL_GetPerformanceCounter()));
  TempDirectory() { std::filesystem::create_directories(path / "PACKS"); }
  ~TempDirectory() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

void writePack(const std::filesystem::path &path, const std::string &entry,
               const std::string &contents) {
  const auto bytes = meoPackEntry(entry, contents);
  std::ofstream output(path, std::ios::binary);
  output.write(reinterpret_cast<const char *>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
  require(bool(output), "Write synthetic MEO CMP pack");
}

struct SavePathScope {
  std::string previous;
  bool existed = false;
  explicit SavePathScope(const std::filesystem::path &path) {
    if (const char *old = SDL_getenv("SUMMER_SAVE_DIR")) {
      previous = old;
      existed = true;
    }
    require(SDL_setenv_unsafe("SUMMER_SAVE_DIR", path.string().c_str(), 1) == 0,
            "Set isolated Summer save path");
  }
  ~SavePathScope() {
    if (existed)
      SDL_setenv_unsafe("SUMMER_SAVE_DIR", previous.c_str(), 1);
    else
      SDL_unsetenv_unsafe("SUMMER_SAVE_DIR");
  }
};

class InputProbe final : public Kotonoha::Scene {
public:
  int keys = 0;
  int physicalMouseDowns = 0;
  int touchMouseDowns = 0;
  int touchMouseUps = 0;
  int fingerDowns = 0;
  int fingerUps = 0;

  explicit InputProbe(Kotonoha::Engine &engine) : Scene(engine) {}
  bool capturesInput() const override { return true; }
  bool handleEvent(Kotonoha::EventRef event) override {
    if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_Q)
      ++keys;
    else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
      if (event.button.which == SDL_TOUCH_MOUSEID)
        ++touchMouseDowns;
      else
        ++physicalMouseDowns;
    } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
               event.button.which == SDL_TOUCH_MOUSEID) {
      ++touchMouseUps;
    } else if (event.type == SDL_EVENT_FINGER_DOWN) {
      ++fingerDowns;
    } else if (event.type == SDL_EVENT_FINGER_UP) {
      ++fingerUps;
    }
    return true;
  }
};

SDL_Event finger(Uint32 type) {
  SDL_Event event{};
  event.type = type;
  event.tfinger.touchID = 23;
  event.tfinger.fingerID = 7;
  event.tfinger.x = .5f;
  event.tfinger.y = .5f;
  return event;
}
} // namespace

int main() {
  try {
    TempDirectory temp;
    SavePathScope savePath(temp.path / "save");
    writePack(temp.path / "PACKS" / "INI.CMP", "CONFIG.INI", "");
    writePack(temp.path / "PACKS" / "SCRIPT.CMP", "A-00.XML", "<meo/>");
    writePack(temp.path / "PACKS" / "GRAPHIC.CMP", "DUMMY.TXT", "x");
    writePack(temp.path / "PACKS" / "SOUND.CMP", "DUMMY.TXT", "x");

    auto assets =
        std::make_shared<Kotonoha::Providers::SummerAssets>(temp.path);
    require(assets->name() == "MEO CMP",
            "Synthetic assets are identified as the MEO layout");
    SummerRadish::SummerRuntime runtime(assets, "Miss Each Other",
                                        "me.hirameki.kotonoha.meo");
    require(runtime.continuousTouch(),
            "MEO inherits the shared Summer runtime's continuous pointer mode");
    const SDL_Point viewport = runtime.viewport();
    require(viewport.x == 960 && viewport.y == 720,
            "MEO uses the shared Summer runtime viewport");
    runtime.SetState(Kotonoha::GameState::Gameplay);

    Kotonoha::EngineOptions options;
    options.assets = assets;
    options.persistSettings = false;
    options.rendererOverride = "software";
    options.skipEngineSplash = true;
    Kotonoha::Engine engine(runtime, options);
    runtime.ClearScenes();
    runtime.SetState(Kotonoha::GameState::Gameplay);
    runtime.initGameplay(engine);
    InputProbe probe(engine);
    runtime.AddScene(&probe, Kotonoha::GameState::Gameplay);

    SDL_Event key{};
    key.type = SDL_EVENT_KEY_DOWN;
    key.key.key = SDLK_Q;
    require(engine.Event(&key) == SDL_APP_CONTINUE && probe.keys == 1,
            "Keyboard events traverse MEO through the Engine");

    SDL_Event mouse{};
    mouse.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    mouse.button.button = SDL_BUTTON_LEFT;
    mouse.button.down = true;
    mouse.button.x = 400;
    mouse.button.y = 300;
    require(engine.Event(&mouse) == SDL_APP_CONTINUE &&
                probe.physicalMouseDowns == 1,
            "Physical mouse events traverse MEO through the Engine");

    auto down = finger(SDL_EVENT_FINGER_DOWN);
    auto up = finger(SDL_EVENT_FINGER_UP);
    require(engine.Event(&down) == SDL_APP_CONTINUE &&
                engine.Event(&up) == SDL_APP_CONTINUE,
            "Touch lifecycle traverses MEO through the Engine");
    require(probe.fingerDowns == 1 && probe.fingerUps == 1,
            "MEO receives raw finger down and up events");
    require(probe.touchMouseDowns == 1 && probe.touchMouseUps == 1,
            "MEO continuous touch emits one balanced pointer lifecycle");

    runtime.RemoveScene(&probe);
    runtime.shutdown();
    std::cout << "MEO input routing passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "MEO input routing: " << error.what() << '\n';
    return 1;
  }
}
