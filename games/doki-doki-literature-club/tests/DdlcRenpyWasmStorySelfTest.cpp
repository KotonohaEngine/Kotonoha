#include <Ddlc/Runtime.hpp>
#ifdef KOTONOHA_KATAWA_WASM_STORY_TEST
#include <Ddlc/DdlcAssets.hpp>
#endif

#include <SDL3/SDL.h>
#include <emscripten.h>
#include <emscripten/html5.h>
#include <zlib.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
#ifdef KOTONOHA_KATAWA_WASM_STORY_TEST
constexpr const char *kTestName = "KatawaRenpyWasmStorySelfTest";
constexpr const char *kScriptName = "script-a1-monday.rpyc";
#else
constexpr const char *kTestName = "DdlcRenpyWasmStorySelfTest";
constexpr const char *kScriptName = "script.rpyc";
#endif
using Bytes = std::vector<uint8_t>;

struct Pickle {
  Bytes data{0x80, 2};
  void byte(uint8_t value) { data.push_back(value); }
  void u32(uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
      byte(uint8_t(value >> (8 * i)));
  }
  void text(const std::string &value) {
    byte('X');
    u32(uint32_t(value.size()));
    data.insert(data.end(), value.begin(), value.end());
  }
  void raw(const std::string &value) {
    data.insert(data.end(), value.begin(), value.end());
  }
};

using Emit = std::function<void(Pickle &)>;

Emit none() {
  return [](Pickle &p) { p.byte('N'); };
}
Emit text(std::string value) {
  return [value = std::move(value)](Pickle &p) { p.text(value); };
}
Emit list(std::vector<Emit> values, bool tuple = false) {
  return [values = std::move(values), tuple](Pickle &p) {
    p.byte('(');
    for (const auto &emit : values)
      emit(p);
    p.byte(tuple ? 't' : 'l');
  };
}
Emit object(std::string name,
            std::vector<std::pair<std::string, Emit>> properties) {
  return
      [name = std::move(name), properties = std::move(properties)](Pickle &p) {
        p.byte('c');
        p.raw("renpy.ast\n" + name + "\n");
        p.byte(')');
        p.byte(0x81);
        p.byte('}');
        for (const auto &property : properties) {
          p.text(property.first);
          property.second(p);
          p.byte('s');
        }
        p.byte('b');
      };
}
Emit ast(std::string name,
         std::vector<std::pair<std::string, Emit>> properties) {
  properties.emplace_back("linenumber", [](Pickle &p) {
    p.byte('K');
    p.byte(1);
  });
  return object(std::move(name), std::move(properties));
}
Emit compileLabel() {
  auto say = [](std::string line) {
    return ast("Say", {{"who", none()},
                       {"what", text(std::move(line))},
                       {"attributes", none()},
                       {"with_", none()}});
  };
  auto imageDefinition = [](const std::string &tag, const std::string &name,
                            const std::string &path) {
    return ast(
        "Image",
        {{"imgname", list({text(tag), text(name)})},
         {"atl", none()},
         {"code", object("PyCode", {{"source", text("\"" + path + "\"")}})}});
  };
  auto showImage = [](const std::string &tag, const std::string &name) {
    return ast("Show", {{"imspec", list({list({text(tag), text(name)}), none(),
                                         none(), list({})},
                                        true)},
                        {"atl", none()}});
  };
  auto option = [say, showImage](std::string caption, std::string image,
                                 std::string response) {
    auto ret = ast("Return", {{"expression", none()}});
    return list({text(std::move(caption)), none(),
                 list({showImage("bg", "shared"), showImage("bg", image),
                       say(std::move(response)), ret})},
                true);
  };
  auto menu =
      ast("Menu",
          {{"items",
            list({option("Left route", "left", "Left route reached"),
                  option("Right route", "right", "Right route reached")})}});
  auto init = ast(
      "Init",
      {{"priority", none()},
       {"block", list({imageDefinition("bg", "shared", "images/shared.png"),
                       imageDefinition("bg", "left", "images/left.png"),
                       imageDefinition("bg", "right", "images/right.png")})}});
  auto label =
      ast("Label", {{"name", text("start")},
                    {"block", list({say("Synthetic story started"), menu,
                                    say("Synthetic story completed")})},
                    {"parameters", none()}});
  return list({none(), list({init, label})}, true);
}

Bytes compiledScript() {
  Pickle pickle;
  compileLabel()(pickle);
  pickle.byte('.');
  uLongf size = compressBound(pickle.data.size());
  Bytes compressed(size);
  if (compress(compressed.data(), &size, pickle.data.data(),
               uLong(pickle.data.size())) != Z_OK)
    throw std::runtime_error("Cannot compress synthetic Ren'Py story");
  compressed.resize(size);
  return compressed;
}

struct TestBackend final : Ddlc::Backend {
  bool imageSize(const std::string &, int &width, int &height) override {
    width = height = 1;
    return true;
  }
  void textSize(const std::string &value, const Ddlc::TextStyle &style,
                float &width, float &height) override {
    width = float(value.size()) * style.size * 0.5f;
    height = style.size;
  }
};

struct StoryTest {
#ifdef KOTONOHA_KATAWA_WASM_STORY_TEST
  std::unique_ptr<Kotonoha::Providers::DdlcAssets> provider;
#endif
  Ddlc::Assets assets;
  Ddlc::Script script;
  TestBackend backend;
  std::unique_ptr<Ddlc::Vm> vm;
  bool started = false;
  bool reported = false;
  bool predictionChecked = false;
  bool branchSelected = false;
  bool touchSeen = false;
  std::string inputMode;
};

bool acceptInteraction(StoryTest &test) {
  const auto &interaction = test.vm->interaction();
  if (interaction.k == Ddlc::Interaction::K::Say ||
      interaction.k == Ddlc::Interaction::K::Pause ||
      interaction.k == Ddlc::Interaction::K::Transition) {
    test.vm->resume();
    return true;
  }
  if (interaction.k != Ddlc::Interaction::K::Menu)
    return false;
  test.predictionChecked = test.vm->predictiveAssets() ==
                           std::vector<std::string>{"images/shared.png"};
  if (!test.predictionChecked || interaction.items.empty() ||
      interaction.items.front().text != "Left route") {
    std::cerr << kTestName << ": selective prediction failed\n";
    return false;
  }
  test.branchSelected = true;
  test.vm->resume(interaction.items.front().value);
  return true;
}

EM_BOOL handleBrowserKey(int, const EmscriptenKeyboardEvent *event,
                         void *context) {
  auto &test = *static_cast<StoryTest *>(context);
  const std::string key = event->key;
  if (!test.vm || !test.started || test.reported ||
      (key != " " && key != "Enter"))
    return EM_FALSE;

  test.inputMode = "keyboard";
  return acceptInteraction(test) ? EM_TRUE : EM_FALSE;
}

EM_BOOL handleBrowserMouse(int, const EmscriptenMouseEvent *, void *context) {
  auto &test = *static_cast<StoryTest *>(context);
  if (!test.vm || !test.started || test.reported || test.touchSeen)
    return EM_FALSE;
  test.inputMode = "mouse";
  return acceptInteraction(test) ? EM_TRUE : EM_FALSE;
}

EM_BOOL handleBrowserTouch(int, const EmscriptenTouchEvent *, void *context) {
  auto &test = *static_cast<StoryTest *>(context);
  if (!test.vm || !test.started || test.reported)
    return EM_FALSE;
  test.inputMode = "touch";
  test.touchSeen = true;
  (void)acceptInteraction(test);
  // Emscripten's touch listener may be passive in some browsers. Do not ask
  // it to preventDefault; ignore the compatibility mouse event explicitly.
  return EM_FALSE;
}

void runStory(void *context) {
  auto &test = *static_cast<StoryTest *>(context);
  if (!test.started) {
    test.started = true;
    test.vm->start("start");
    test.vm->pump();
    return;
  }
  if (test.vm->finished() && !test.reported) {
    test.reported = true;
    if (test.vm->errors.empty()) {
      if (!test.predictionChecked || !test.branchSelected ||
          test.inputMode.empty()) {
        std::cerr << kTestName
                  << ": missing prediction or "
                     "selected branch or browser input evidence\n";
      } else {
        std::cout << kTestName
                  << ": synthetic story, selective "
                     "prediction, and "
                  << test.inputMode << " input completed\n"
                  << std::flush;
      }
    } else {
      std::cerr << kTestName << ": VM error=" << test.vm->errors.front()
                << '\n';
    }
    emscripten_cancel_main_loop();
  }
}
} // namespace

int main() {
  try {
    const std::filesystem::path gameDir = "/tmp/kotonoha-renpy-wasm-story";
    std::filesystem::create_directories(gameDir);
    std::filesystem::create_directories(gameDir / "images");
    for (const char *name : {"shared.png", "left.png", "right.png"}) {
      std::ofstream image(gameDir / "images" / name, std::ios::binary);
      image << "synthetic";
    }
    const auto bytes = compiledScript();
    std::ofstream output(gameDir / kScriptName, std::ios::binary);
    output.write(reinterpret_cast<const char *>(bytes.data()),
                 std::streamsize(bytes.size()));
    output.close();
    if (!output)
      throw std::runtime_error("Cannot write synthetic story fixture");

    static StoryTest test;
#ifdef KOTONOHA_KATAWA_WASM_STORY_TEST
    test.provider = std::make_unique<Kotonoha::Providers::DdlcAssets>(gameDir);
    if (!test.provider->isKatawa() ||
        !test.provider->script().hasLabel("start"))
      throw std::runtime_error(
          "Katawa provider did not identify/load synthetic story");
#endif
    if (!test.assets.open(gameDir.string()))
      throw std::runtime_error("Cannot open synthetic Ren'Py fixture assets");
    std::string error;
    if (!test.script.load(test.assets, &error))
      throw std::runtime_error("Cannot parse synthetic Ren'Py story: " + error);
    test.vm =
        std::make_unique<Ddlc::Vm>(test.assets, test.script, test.backend);
    test.vm->init("");
    if (!test.vm->errors.empty())
      throw std::runtime_error("Cannot initialize synthetic Ren'Py VM: " +
                               test.vm->errors.front());

    std::cout << kTestName << ": awaiting browser input\n" << std::flush;
    emscripten_set_keydown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, &test, true,
                                    handleBrowserKey);
    emscripten_set_mousedown_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, &test,
                                      true, handleBrowserMouse);
    emscripten_set_touchstart_callback(EMSCRIPTEN_EVENT_TARGET_WINDOW, &test,
                                       true, handleBrowserTouch);
    emscripten_set_main_loop_arg(runStory, &test, 0, 1);
    return 0;
  } catch (const std::exception &error) {
    std::cerr << kTestName << ": " << error.what() << '\n';
    return 1;
  }
}
