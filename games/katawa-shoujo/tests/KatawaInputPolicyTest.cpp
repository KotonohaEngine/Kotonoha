#include <Ddlc/DdlcAssets.hpp>
#include <DdlcRuntime.hpp>
#include <Kotonoha/components/TouchActivation.hpp>
#include <Kotonoha/events/ControllerEvent.hpp>

#include <zlib.h>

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

SDL_Event fingerEvent(Uint32 type, SDL_FingerID id, float x, float y) {
  SDL_Event event{};
  event.type = type;
  event.tfinger.touchID = 1;
  event.tfinger.fingerID = id;
  event.tfinger.x = x;
  event.tfinger.y = y;
  return event;
}

SDL_Event touchMouseEvent(Uint32 type, float x, float y) {
  SDL_Event event{};
  event.type = type;
  event.button.which = SDL_TOUCH_MOUSEID;
  event.button.x = x;
  event.button.y = y;
  return event;
}

void testSharedInputPolicies() {
  {
    Kotonoha::TouchActivation activation;
    auto down = fingerEvent(SDL_EVENT_FINGER_DOWN, 1, 0.01f, 0.99f);
    auto up = fingerEvent(SDL_EVENT_FINGER_UP, 1, 0.01f, 0.99f);
    auto mouseUp = touchMouseEvent(SDL_EVENT_MOUSE_BUTTON_UP, 8, 712);
    require(activation.accept(down) && activation.accept(up) &&
                activation.accept(mouseUp),
            "A discrete tap at the lower-left edge must activate once");
  }
  {
    Kotonoha::TouchActivation activation;
    auto down = fingerEvent(SDL_EVENT_FINGER_DOWN, 1, 0.5f, 0.5f);
    auto drag = fingerEvent(SDL_EVENT_FINGER_MOTION, 1, 0.54f, 0.5f);
    auto up = fingerEvent(SDL_EVENT_FINGER_UP, 1, 0.54f, 0.5f);
    auto mouseUp = touchMouseEvent(SDL_EVENT_MOUSE_BUTTON_UP, 400, 360);
    activation.accept(down);
    activation.accept(drag);
    activation.accept(up);
    require(!activation.accept(mouseUp),
            "A scrolling touch must not activate its synthetic mouse click");
  }
  {
    Kotonoha::TouchActivation activation;
    auto first = fingerEvent(SDL_EVENT_FINGER_DOWN, 1, 0.4f, 0.5f);
    auto second = fingerEvent(SDL_EVENT_FINGER_DOWN, 2, 0.6f, 0.5f);
    auto firstUp = fingerEvent(SDL_EVENT_FINGER_UP, 1, 0.4f, 0.5f);
    auto secondUp = fingerEvent(SDL_EVENT_FINGER_UP, 2, 0.6f, 0.5f);
    auto mouseUp = touchMouseEvent(SDL_EVENT_MOUSE_BUTTON_UP, 640, 360);
    activation.accept(first);
    activation.accept(second);
    activation.accept(firstUp);
    activation.accept(secondUp);
    require(!activation.accept(mouseUp),
            "A two-finger gesture must not advance the story");
  }
  {
    const SDL_Event gamepadConfirm = [] {
      SDL_Event event{};
      event.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
      event.gbutton.button = SDL_GAMEPAD_BUTTON_EAST;
      return event;
    }();
    const auto mapped = Kotonoha::MapControllerEvent(gamepadConfirm);
    require(mapped.type == SDL_EVENT_KEY_DOWN && mapped.key.key == SDLK_RETURN,
            "Shared gamepad confirm must map to story advance");
  }
}

struct Pickle {
  Bytes bytes{0x80, 2};
  void byte(std::uint8_t value) { bytes.push_back(value); }
  void u32(std::uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8)
      byte(static_cast<std::uint8_t>(value >> shift));
  }
  void text(const std::string &value) {
    byte('X');
    u32(static_cast<std::uint32_t>(value.size()));
    bytes.insert(bytes.end(), value.begin(), value.end());
  }
};

Bytes syntheticScript() {
  Pickle pickle;
  pickle.byte('('); // root tuple
  pickle.byte('N'); // no version metadata
  pickle.byte('('); // label list
  pickle.byte('c'); // global renpy.ast.Label
  for (const char ch : std::string("renpy.ast\nLabel\n"))
    pickle.byte(static_cast<std::uint8_t>(ch));
  pickle.byte(')');
  pickle.byte(0x81); // NEWOBJ
  pickle.byte('}');  // state dictionary
  pickle.text("name");
  pickle.text("start");
  pickle.byte('s');
  pickle.text("block");
  pickle.byte('(');
  pickle.byte('l'); // empty statement list
  pickle.byte('s');
  pickle.text("parameters");
  pickle.byte('N');
  pickle.byte('s');
  pickle.text("linenumber");
  pickle.byte('K');
  pickle.byte(1);
  pickle.byte('s');
  pickle.byte('b'); // BUILD
  pickle.byte('l'); // labels
  pickle.byte('t'); // root tuple
  pickle.byte('.'); // STOP

  uLongf size = compressBound(static_cast<uLong>(pickle.bytes.size()));
  Bytes compressed(size);
  require(compress(compressed.data(), &size, pickle.bytes.data(),
                   static_cast<uLong>(pickle.bytes.size())) == Z_OK,
          "Compress synthetic Ren'Py script");
  compressed.resize(size);
  return compressed;
}

struct TempDirectory {
  std::filesystem::path path =
      std::filesystem::temp_directory_path() /
      ("kotonoha-katawa-input-" + std::to_string(SDL_GetPerformanceCounter()));
  TempDirectory() { std::filesystem::create_directories(path); }
  ~TempDirectory() {
    std::error_code error;
    std::filesystem::remove_all(path, error);
  }
};

} // namespace

int main() {
  try {
    testSharedInputPolicies();
    TempDirectory temp;
    const auto script = syntheticScript();
    {
      std::ofstream output(temp.path / "script-a1-monday.rpyc",
                           std::ios::binary);
      output.write(reinterpret_cast<const char *>(script.data()),
                   static_cast<std::streamsize>(script.size()));
      require(bool(output), "Write synthetic Katawa script");
    }

    auto assets = std::make_shared<Kotonoha::Providers::DdlcAssets>(temp.path);
    require(assets->isKatawa() && assets->script().hasLabel("start"),
            "Synthetic script is recognized as Katawa Shoujo");
    Ddlc::GameRuntime runtime(assets);
    require(!runtime.continuousTouch(),
            "Katawa uses discrete taps in the shared Ren'Py runtime");
    const SDL_Point viewport = runtime.viewport();
    require(viewport.x == 1280 && viewport.y == 720,
            "Katawa uses the shared Ren'Py presentation viewport");
    std::cout << "Katawa input policy passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Katawa input policy: " << error.what() << '\n';
    return 1;
  }
}
