// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/localization/Encoding.hpp>
#include <Kotonoha/events/VideoSkipGesture.hpp>
#include <Kotonoha/media/upscaling/Upscaler.hpp>
#include <N2System/N2Runtime.hpp>
#include <N2System/NitroTitleScript.hpp>
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>

static void check(bool value, const char *name) {
  if (!value)
    throw std::runtime_error(name);
}

namespace {
class FakeAssets final : public Kotonoha::AssetProvider {
public:
  explicit FakeAssets(std::vector<std::string> paths)
      : paths_(std::move(paths)) {}
  std::string name() const override { return "fake"; }
protected:
  bool containsAsset(const std::string &path) const override {
    return std::find(paths_.begin(), paths_.end(), path) != paths_.end();
  }
  std::vector<unsigned char> readAsset(const std::string &) const override {
    return {};
  }
  std::vector<std::string> listAsset(const std::string &) const override {
    return paths_;
  }
private:
  std::vector<std::string> paths_;
};
} // namespace

int main() {
  try {
    {
      FakeAssets assets({"script/minigame_start.nps", "script/main.nps"});
      check(N2System::nitroTitleStartScript(assets) == "script/main.nps",
            "Nitro entry script must not select the minigame");
      check(N2System::nitroTitleScriptPath("MAP\\SCREEN.NPS") ==
                "MAP/SCREEN.NPS",
            "Nitro HREF must normalize separators");
    }

    // Menu/title loops must not swallow native choice navigation.
    check(!Kotonoha::VideoSkipGesture::capturesInput(true, true),
          "Looping title movie must not intercept input");
    check(Kotonoha::VideoSkipGesture::capturesInput(true, false),
          "Narrative movie must intercept input");
    check(!Kotonoha::VideoSkipGesture::capturesInput(false, false),
          "Inactive movie must not intercept input");

    Kotonoha::VideoSkipGesture gesture;
    SDL_Event pointer{};
    pointer.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    pointer.button.which = 0;
    pointer.button.button = SDL_BUTTON_LEFT;
    pointer.button.clicks = 1;
    pointer.button.x = 100;
    pointer.button.y = 100;
    check(!gesture.accept(pointer, 1000),
          "Single mouse click must not skip a movie");
    check(gesture.accept(pointer, 1100),
          "Double mouse click may skip a narrative movie");
    SDL_Event wheel{};
    wheel.type = SDL_EVENT_MOUSE_WHEEL;
    check(!gesture.accept(wheel, 1200), "Mouse wheel must never skip a movie");
    SDL_Event keyboard{};
    keyboard.type = SDL_EVENT_KEY_DOWN;
    keyboard.key.repeat = false;
    check(gesture.accept(keyboard, 1300),
          "Explicit keyboard press may skip a narrative movie");

    auto assets = std::make_shared<N2System::N2ArchiveAssets>();
    N2System::N2Runtime runtime(assets);

    check(runtime.assets() != nullptr, "N2Runtime assets initialized");

    const std::string script = "chapter main {\n"
                               "CreateTexture(\"native_bg\", 10, 12, 34, "
                               "\"cg/sys/title/bg.png\");\n"
                               "SetDialogue(\"Kurisu\", \"Mad scientist!\");\n"
                               "WaitKey();\n"
                               "Finish();\n"
                               "}\n";

    runtime.vm().loadScript(script, "main");
    runtime.update();

    const auto *nativeTexture =
        runtime.vm().sceneGraph().findEntity("native_bg");
    check(nativeTexture && nativeTexture->imagePath == "cg/sys/title/bg.png" &&
              nativeTexture->z == 10.0f && nativeTexture->x == 12.0f &&
              nativeTexture->y == 34.0f,
          "Nitroplus CreateTexture preserves path, priority, and position");
    check(runtime.dialogueSpeaker() == "Kurisu", "N2Runtime speaker match");
    check(runtime.dialogueText() == "Mad scientist!",
          "N2Runtime dialogue match");

    bool advanceResult = runtime.handleAdvanceAction();
    check(advanceResult, "N2Runtime handleAdvanceAction");

    runtime.update();
    check(runtime.vm().finished(), "N2Runtime script finished");

    std::cout << "All N2Runtime integration tests passed!\n";

    // Generic read-only boot diagnostic for other N2System titles. It reports
    // only engine state (script names, counters, choice counts); no retail text
    // is asserted or copied into the repository.
    if (const char *gameDir = std::getenv("KOTONOHA_N2SYSTEM_DIR");
        gameDir && std::filesystem::exists(std::filesystem::path(gameDir))) {
      auto diagAssets = std::make_shared<N2System::N2ArchiveAssets>(gameDir);
      const char *iniPath = diagAssets->contains("system/system.ini")
                                ? "system/system.ini"
                                : "system.ini";
      auto diagConfig = N2System::SystemIniConfig::parseUtf16Le(
          diagAssets->read(iniPath));
      std::cout << "[N2 diagnostic] ini=" << iniPath
                << " product=" << diagConfig.productName
                << " start=" << diagConfig.startScript
                << " viewport=" << diagConfig.width << "x"
                << diagConfig.height << "\n";
      const auto nsbPath = N2System::NsbScript::nssToNsbPath(
          diagConfig.startScript);
      std::cout << "[N2 diagnostic] nsb=" << nsbPath
                << " present=" << diagAssets->contains(nsbPath) << "\n";
      const auto allEntries = diagAssets->list();
      std::cout << "[N2 diagnostic] catalog=" << allEntries.size() << "\n";
      if (const char *dumpDir = std::getenv("KOTONOHA_N2_DUMP_DIR")) {
        const std::filesystem::path root(dumpDir);
        std::error_code ec;
        std::filesystem::create_directories(root, ec);
        for (const auto &name : allEntries) {
          if (name.size() < 4 ||
              name.compare(name.size() - 4, 4, ".nss") != 0)
            continue;
          const auto target = root / std::filesystem::path(name).filename();
          std::filesystem::create_directories(target.parent_path(), ec);
          const auto bytes = diagAssets->read(name);
          FILE *out = std::fopen(target.string().c_str(), "wb");
          if (!out) continue;
          if (!bytes.empty())
            std::fwrite(bytes.data(), 1, bytes.size(), out);
          std::fclose(out);
        }
      }
      std::size_t shown = 0;
      for (const auto &name : allEntries) {
        if (name.find("title") != std::string::npos && shown < 40) {
          std::cout << "[N2 diagnostic] title-name=" << name << "\n";
          ++shown;
        }
      }
      shown = 0;
      for (const auto &name : allEntries) {
        if (name.find("boot") == std::string::npos &&
            name.find(".nss") == std::string::npos &&
            name.find(".nsb") == std::string::npos)
          continue;
        if (shown++ >= 16) break;
        std::cout << "[N2 diagnostic] script-entry=" << name << "\n";
      }
      N2System::NsbVm diagVm;
      diagVm.setConfig(diagConfig);
      diagVm.setLoader([diagAssets](std::string_view path,
                                    std::vector<std::uint8_t> &nsb,
                                    std::vector<std::uint8_t> &map) -> bool {
        const auto nsbPath = N2System::NsbScript::nssToNsbPath(path);
        const auto mapPath = N2System::NsbScript::nssToMapPath(path);
        if (!diagAssets->contains(nsbPath))
          return false;
        nsb = diagAssets->read(nsbPath);
        map = diagAssets->contains(mapPath) ? diagAssets->read(mapPath)
                                            : std::vector<std::uint8_t>{};
        return true;
      });
      const bool booted = diagVm.boot(diagConfig.startScript, "chapter.main");
      std::cout << "[N2 diagnostic] boot=" << booted << "\n";
      for (int frame = 0; frame < 600; ++frame) {
        diagVm.update(0.1f);
        diagVm.step(4096);
        (void)diagVm.takePendingSaveAction();
        if (diagVm.waitingForKey() || diagVm.activeMovie().active)
          diagVm.advance();
      }
      std::cout << "[N2 diagnostic] script=" << diagVm.currentScriptPath()
                << " executed=" << diagVm.totalExecuted()
                << " entities=" << diagVm.sceneGraph().entities().size()
                << " choices=" << diagVm.activeChoices().size()
                << " dialogueBytes=" << diagVm.dialogueSystem().fullText().size()
                << "\n";

      {
        N2System::N2Runtime diagRuntime(diagAssets);
        Kotonoha::EngineOptions diagOpts;
        diagOpts.assets = diagAssets;
        Kotonoha::Engine diagEngine(diagRuntime, std::move(diagOpts));
        struct DiagGuard {
          N2System::N2Runtime &rt;
          ~DiagGuard() { rt.shutdown(); }
        } guard{diagRuntime};
        diagRuntime.finishEngineSplash();
        for (int frame = 0; frame < 600; ++frame) {
          diagRuntime.advanceStoryTime(0.1);
          diagRuntime.update();
          if (diagRuntime.vm().paused() &&
              !diagRuntime.vm().hasPendingChoice())
            diagRuntime.handleAdvanceAction();
        }
        std::cout << "[N2 runtime] chapter=" << diagRuntime.vm().currentChapter()
                  << " viewport=" << diagRuntime.viewport().x << "x"
                  << diagRuntime.viewport().y
                  << " choices=" << diagRuntime.vm().pendingChoiceOptions().size()
                  << " dialogueBytes=" << diagRuntime.dialogueText().size()
                  << " entities="
                  << diagRuntime.vm().sceneGraph().entities().size() << "\n";
        for (const auto &name : diagRuntime.vm().sceneGraph().renderOrder()) {
          const auto *entity =
              diagRuntime.vm().sceneGraph().findEntity(name);
          if (!entity)
            continue;
          bool imageDecodes = false;
          std::string imageDecodeError;
          std::string imageHeader;
          int minAlpha = 255;
          int maxAlpha = 0;
          if (!entity->imagePath.empty() &&
              diagAssets->contains(entity->imagePath)) {
            try {
              const auto imageBytes = diagAssets->read(entity->imagePath);
              for (std::size_t i = 0;
                   i < std::min<std::size_t>(8, imageBytes.size()); ++i) {
                if (i)
                  imageHeader += ' ';
                constexpr char hex[] = "0123456789abcdef";
                imageHeader += hex[imageBytes[i] >> 4];
                imageHeader += hex[imageBytes[i] & 0x0f];
              }
              auto decodedSurface = diagAssets->loadSurface(entity->imagePath);
              imageDecodes = static_cast<bool>(decodedSurface);
              if (decodedSurface) {
                Kotonoha::SurfacePtr rgba(
                    SDL_ConvertSurface(decodedSurface.get(),
                                       SDL_PIXELFORMAT_RGBA32));
                if (rgba && SDL_LockSurface(rgba.get())) {
                  const auto *pixels =
                      static_cast<const std::uint8_t *>(rgba->pixels);
                  for (int row = 0; row < rgba->h; ++row) {
                    for (int col = 0; col < rgba->w; ++col) {
                      const int alpha =
                          pixels[row * rgba->pitch + col * 4 + 3];
                      minAlpha = std::min(minAlpha, alpha);
                      maxAlpha = std::max(maxAlpha, alpha);
                    }
                  }
                  SDL_UnlockSurface(rgba.get());
                }
                if (std::getenv("KOTONOHA_N2_RENDER_PROBE")) {
                  Kotonoha::SurfacePtr target(
                      SDL_CreateSurface(1024, 576, SDL_PIXELFORMAT_RGBA32));
                  Kotonoha::RendererPtr renderer(
                      target ? SDL_CreateSoftwareRenderer(target.get())
                             : nullptr);
                  check(static_cast<bool>(renderer),
                        "Create software renderer for N2 render probe");
                  SDL_SetRenderDrawColor(renderer.get(), 0, 0, 0, 255);
                  check(SDL_RenderClear(renderer.get()),
                        "Clear N2 software render probe");
                  auto &texture =
                      diagAssets->textureForFrame(*renderer,
                                                  entity->imagePath);
                  float textureW = 0.0f;
                  float textureH = 0.0f;
                  check(SDL_GetTextureSize(&texture, &textureW, &textureH),
                        "Read N2 probe texture size");
                  const SDL_FRect destination{0.0f, 0.0f, 1024.0f, 576.0f};
                  check(Kotonoha::RenderUpscaledTexture(
                            renderer.get(), &texture, nullptr, &destination),
                        "Render N2 probe texture");
                  SDL_RenderPresent(renderer.get());
                  Kotonoha::SurfacePtr rendered(
                      SDL_ConvertSurface(target.get(),
                                         SDL_PIXELFORMAT_RGBA32));
                  check(static_cast<bool>(rendered) &&
                            SDL_LockSurface(rendered.get()),
                        "Read N2 software render probe pixels");
                  const auto *pixels =
                      static_cast<const std::uint8_t *>(rendered->pixels);
                  std::size_t nonBlack = 0;
                  for (int row = 0; row < rendered->h; ++row) {
                    for (int col = 0; col < rendered->w; ++col) {
                      const auto *pixel =
                          pixels + row * rendered->pitch + col * 4;
                      if (pixel[0] || pixel[1] || pixel[2])
                        ++nonBlack;
                    }
                  }
                  SDL_UnlockSurface(rendered.get());
                  std::cout << "[N2 render probe] texture=" << textureW << "x"
                            << textureH << " nonBlackPixels=" << nonBlack
                            << "\n";
                  check(nonBlack > 0,
                        "N2 software renderer must display title image");
                }
                if (const char *dumpPath =
                        std::getenv("KOTONOHA_N2_IMAGE_DUMP")) {
                  SDL_SaveBMP(decodedSurface.get(), dumpPath);
                }
              }
              if (!imageDecodes)
                imageDecodeError = "decoder returned null";
            } catch (const std::exception &error) {
              imageDecodeError = error.what();
            }
          }
          std::cout << "[N2 runtime] entity=" << entity->name
                    << " type=" << static_cast<unsigned>(entity->type)
                    << " visible=" << entity->visible
                    << " image=" << entity->imagePath
                    << " xywh=" << entity->x << "," << entity->y << ","
                    << entity->width << "," << entity->height
                    << " scale=" << entity->scaleX << "," << entity->scaleY
                    << " opacity=" << entity->opacity
                    << " clip=" << entity->hasClipRect << ":"
                    << entity->clipX << "," << entity->clipY << ","
                    << entity->clipW << "," << entity->clipH
                    << " pixelAlpha=" << minAlpha << "-" << maxAlpha
                    << " imageDecodes=" << imageDecodes
                    << " imageError=" << imageDecodeError
                    << " imageHeader=" << imageHeader
                    << " imagePresent="
                    << (!entity->imagePath.empty() &&
                        diagAssets->contains(entity->imagePath))
                    << " imagePresentCp932="
                    << (!entity->imagePath.empty() &&
                        diagAssets->contains(
                            Kotonoha::Utf8ToCp932(entity->imagePath)))
                    << "\n";
        }
      }
    }

    if (const char *sgDir = std::getenv("KOTONOHA_STEINSGATE_DIR");
        sgDir &&
        std::filesystem::exists(std::filesystem::path(sgDir) / "nss.npa")) {
      std::cout << "[Steins;Gate] Mounting " << sgDir << "...\n";
      auto sgAssets = std::make_shared<N2System::N2ArchiveAssets>(sgDir);
      check(sgAssets->contains("system/system.ini"), "SG system.ini missing");
      check(sgAssets->contains("nss/0_boot.nsb"), "SG 0_boot.nsb missing");
      check(sgAssets->contains("cg/bg/bg01a.jpg"), "SG bg01a.jpg missing");
      check(sgAssets->contains("sound/bgm/bgm03.ogg"), "SG bgm03.ogg missing");
      check(sgAssets->contains("voice/oka_0102.ogg"),
            "SG oka_0102.ogg missing");
      check(sgAssets->contains("dx/title.ngs"), "SG dx/title.ngs missing");
      check(sgAssets->contains("Droid Sans Fallback.ttf"), "SG font missing");

      // Verify O(1) seekable streaming on voice.npa and loose dx/title.ngs
      auto voiceStream = sgAssets->openStream("voice/oka_0102.ogg");
      check(voiceStream != nullptr && voiceStream->size() > 1000,
            "SG voice stream failed");
      std::uint8_t oggHdr[4] = {};
      check(voiceStream->read(oggHdr, 4) == 4 && oggHdr[0] == 'O' &&
                oggHdr[1] == 'g' && oggHdr[2] == 'g' && oggHdr[3] == 'S',
            "SG voice stream OggS magic mismatch");

      auto movieStream = sgAssets->openStream("dx/title.ngs");
      check(movieStream != nullptr && movieStream->size() > 100000,
            "SG movie stream failed");
      std::uint8_t mpegHdr[4] = {};
      check(movieStream->read(mpegHdr, 4) == 4 && mpegHdr[0] == 0x00 &&
                mpegHdr[1] == 0x00 && mpegHdr[2] == 0x01 && mpegHdr[3] == 0xBA,
            "SG movie stream MPEG-PS magic mismatch");

      // Verify viewport detection
      N2System::N2Runtime sgRuntime(sgAssets);
      const auto vp = sgRuntime.viewport();
      check(vp.x == 1024 && vp.y == 576, "SG viewport must be 1024x576");

      // Boot NsbVm on system/system.ini -> nss/0_boot.nss
      auto cfg = N2System::SystemIniConfig::parseUtf16Le(
          sgAssets->read("system/system.ini"));
      check(cfg.productName == "STEINS;GATE", "SG productName mismatch");
      check(cfg.startScript == "nss/0_boot.nss", "SG startScript mismatch");

      N2System::NsbVm vm;
      vm.setConfig(cfg);
      vm.setLoader([sgAssets](std::string_view p,
                              std::vector<std::uint8_t> &nsb,
                              std::vector<std::uint8_t> &map) -> bool {
        const auto nsbPath = N2System::NsbScript::nssToNsbPath(p);
        const auto mapPath = N2System::NsbScript::nssToMapPath(p);
        if (!sgAssets->contains(nsbPath))
          return false;
        nsb = sgAssets->read(nsbPath);
        map = sgAssets->contains(mapPath) ? sgAssets->read(mapPath)
                                          : std::vector<std::uint8_t>{};
        return true;
      });
      check(vm.boot(cfg.startScript, "chapter.main"),
            "SG 0_boot.nsb boot failed");

      // Step through boot splash / title setup (advancing waits/movies)
      for (int frame = 0; frame < 600 && !vm.waitingForChoice(); ++frame) {
        vm.update(0.1f);
        vm.step(4096);
        // Native Save/DeleteSaveFile opcodes are deferred so the runtime can
        // persist state without invalidating the active call stack. The
        // standalone VM must drain them too or boot stalls at 0_boot.
        (void)vm.takePendingSaveAction();
        if (vm.waitingForKey() || vm.activeMovie().active)
          vm.advance();
      }
      std::cout << "[Steins;Gate] After 0_boot: script="
                << vm.currentScriptPath() << " executed=" << vm.totalExecuted()
                << " entities=" << vm.sceneGraph().entities().size()
                << " choices=" << vm.activeChoices().size() << "\n";
      for (const auto &c : vm.activeChoices())
        std::cout << "  choice: " << c << "\n";
      check(vm.totalExecuted() > 50, "SG 0_boot did not execute bytecode");
      check(vm.currentScriptPath() == "nss/sys_title.nsb",
            "SG 0_boot did not reach sys_title.nsb");
      check(!vm.activeChoices().empty(), "SG title screen has no choices");

      // Click New Game ("タイトル開始") from the title screen!
      vm.triggerChoice("タイトル開始");
      for (int frame = 0; frame < 300; ++frame) {
        vm.update(0.1f);
        vm.step(4096);
        (void)vm.takePendingSaveAction();
        if (!vm.dialogueSystem().fullText().empty())
          break;
        if (vm.waitingForKey() || vm.activeMovie().active)
          vm.advance();
      }
      std::cout << "[Steins;Gate] After New Game: script="
                << vm.currentScriptPath() << " line=" << vm.currentLine()
                << " executed=" << vm.totalExecuted()
                << " waitKey=" << vm.waitingForKey()
                << " waitChoice=" << vm.waitingForChoice()
                << " finished=" << vm.finished() << " text='"
                << vm.dialogueSystem().fullText().substr(0, 60)
                << "' entities=" << vm.sceneGraph().entities().size() << "\n";

      // Now verify prologue sg01_01.nsb executes to real dialogue + voice
      check(vm.jumpToScript("nss/sg01_01.nsb", "scene.sg01_01.nss"),
            "SG jumpToScript sg01_01 failed");
      for (int frame = 0; frame < 300; ++frame) {
        vm.update(0.1f);
        vm.step(4096);
        // Deferred Save/DeleteSaveFile opcodes stall step() until drained;
        // mirror N2Runtime::update() in this standalone VM loop too.
        (void)vm.takePendingSaveAction();
        if (!vm.dialogueSystem().fullText().empty())
          break;
        if (vm.waitingForKey() || vm.activeMovie().active)
          vm.advance();
      }
      std::cout << "[Steins;Gate] sg01_01 script=" << vm.currentScriptPath()
                << " line=" << vm.currentLine()
                << " waitKey=" << vm.waitingForKey()
                << " waitChoice=" << vm.waitingForChoice()
                << " finished=" << vm.finished() << " speaker='"
                << vm.dialogueSystem().speaker() << "' voice='"
                << vm.dialogueSystem().voicePath() << "' text='"
                << vm.dialogueSystem().fullText().substr(0, 60) << "'\n";
      check(!vm.dialogueSystem().fullText().empty(),
            "SG sg01_01 did not produce dialogue");
      check(!vm.dialogueSystem().voicePath().empty(),
            "SG sg01_01 did not trigger voice");

      // Headless Engine-backed title menu input test (hover, keyboard, gamepad,
      // click -> sg01_01 prologue dialogue -> advance).
      {
        N2System::N2Runtime engineRuntime(sgAssets);
        Kotonoha::EngineOptions opts;
        opts.assets = sgAssets;
        opts.skipEngineSplash = true;
        Kotonoha::Engine engine(engineRuntime, std::move(opts));
        struct ShutdownGuard {
          N2System::N2Runtime &rt;
          ~ShutdownGuard() { rt.shutdown(); }
        } guard{engineRuntime};

        auto *nvm = engineRuntime.nsbVm();
        check(nvm != nullptr, "Engine-backed N2Runtime must activate NsbVm");

        for (int frame = 0; frame < 600 && !nvm->waitingForChoice(); ++frame) {
          engineRuntime.advanceStoryTime(0.1);
          engineRuntime.update();
          if (nvm->waitingForKey() || nvm->activeMovie().active)
            engineRuntime.handleAdvanceAction();
        }
        check(nvm->currentScriptPath() == "nss/sys_title.nsb",
              "Engine-backed SG must reach sys_title.nsb");
        check(nvm->waitingForChoice() && nvm->activeChoices().size() == 5,
              "Engine-backed SG title menu must expose 5 choices");

        const auto retailSave =
            std::filesystem::temp_directory_path() /
            ("kotonoha-sg-retail-" +
             std::to_string(SDL_GetPerformanceCounter()) + ".n2sv");
        engineRuntime.saveGame(retailSave.string());
        std::error_code saveError;
        check(std::filesystem::is_regular_file(retailSave, saveError) &&
                  !saveError && std::filesystem::file_size(retailSave,
                                                           saveError) > 0 &&
                  !saveError,
              "Engine-backed SG title choice did not write a save");
        const auto titleSnapshot = nvm->saveState();
        std::cout << "[Steins;Gate] Save checkpoint: variables="
                  << titleSnapshot.integers.size() + titleSnapshot.strings.size()
                  << " runtimeBytes=" << titleSnapshot.runtimeBlob.size()
                  << "\n";
        std::string snapshotError;
        if (!nvm->loadState(titleSnapshot, &snapshotError))
          throw std::runtime_error(
              "In-memory SG title snapshot failed: " + snapshotError);
        check(nvm->waitingForChoice() && nvm->activeChoices().size() == 5,
              "In-memory SG title snapshot did not restore its five choices");
        nvm->triggerChoiceIndex(0);
        nvm->step(4096);
        check(!nvm->waitingForChoice(),
              "Selecting an SG title choice did not leave the choice wait");
        engineRuntime.loadGame(retailSave.string());
        check(nvm->currentScriptPath() == "nss/sys_title.nsb" &&
                  nvm->waitingForChoice() && nvm->activeChoices().size() == 5,
              "Loading the SG title save did not restore its five choices");
        std::filesystem::remove(retailSave, saveError);
        check(!saveError, "Could not remove the temporary SG retail save");

        // The original has a single BGM channel that starts on the title and
        // is reused in gameplay. InitBGM creates dozens of muted entities;
        // SoundPlay must actually start one at audible volume.
        const auto &titleBgm = nvm->audioSystem().bgmChannel();
        std::cout << "[Steins;Gate] Title BGM: playing="
                  << titleBgm.isPlaying << " path='" << titleBgm.assetPath
                  << "' vol=" << titleBgm.volume << "\n";
        check(titleBgm.isPlaying && !titleBgm.assetPath.empty() &&
                  titleBgm.volume > 0.01f,
              "SG title BGM must be started at audible volume");

        // Render one frame so textures & hover rendering path are exercised.
        check(engine.Iterate() == SDL_APP_CONTINUE,
              "Engine iterate on SG title screen must succeed");

        // Hover Load button (888, 97), navigate via keyboard + gamepad back to
        // Start (888, 37), then click Start in 1024x576 logical coordinates.
        SDL_Event hover{};
        hover.type = SDL_EVENT_MOUSE_MOTION;
        hover.motion.x = 920.0f;
        hover.motion.y = 110.0f;
        check(engineRuntime.onEvent(hover),
              "Mouse hover on SG Load button must be handled");

        SDL_Event keyUp{};
        keyUp.type = SDL_EVENT_KEY_DOWN;
        keyUp.key.key = SDLK_UP;
        keyUp.key.down = true;
        check(engineRuntime.onEvent(keyUp),
              "Keyboard Up on SG title menu must be handled");

        SDL_Event padDown{};
        padDown.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        padDown.gbutton.button = SDL_GAMEPAD_BUTTON_DPAD_DOWN;
        padDown.gbutton.down = true;
        check(engineRuntime.onEvent(padDown),
              "Gamepad D-pad Down on SG title menu must be handled");

        SDL_Event padUp{};
        padUp.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        padUp.gbutton.button = SDL_GAMEPAD_BUTTON_DPAD_UP;
        padUp.gbutton.down = true;
        check(engineRuntime.onEvent(padUp),
              "Gamepad D-pad Up on SG title menu must be handled");

        SDL_Event clickStart{};
        clickStart.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        clickStart.button.button = SDL_BUTTON_LEFT;
        clickStart.button.down = true;
        clickStart.button.x = 920.0f;
        clickStart.button.y = 50.0f;
        check(engineRuntime.onEvent(clickStart),
              "Left click on SG Start button must trigger New Game");

        // sg00_01.nsb requests dx/prologue01.ngs / prologue02.ngs via
        // CreateMovieSG + Request(Play) and waits with MovieWaitSG. The
        // narrative movie must be non-looping and must not be skipped by the
        // generic advance path used below.
        bool sawPrologueMovie = false;
        for (int frame = 0; frame < 120; ++frame) {
          engineRuntime.advanceStoryTime(0.1);
          engineRuntime.update();
          const auto &mov = nvm->activeMovie();
          if (mov.active && mov.path.find("prologue") != std::string::npos) {
            sawPrologueMovie = true;
            check(!mov.loop,
                  "SG prologue movie must be non-looping so MovieWaitSG ends");
            break;
          }
        }
        std::cout << "[Steins;Gate] Post-Start movie: sawPrologue="
                  << sawPrologueMovie << " path='" << nvm->activeMovie().path
                  << "'\n";
        check(sawPrologueMovie,
              "SG post-Start prologue .ngs movie must be requested");

        // CreateMovieSG passes the priority by parameter name. If it is not
        // resolved to 9900, BGBUF1 (BG_BLACK.jpg, z=100) paints over the movie
        // and the intro becomes a black screen.
        const auto *movieEntity = nvm->sceneGraph().findEntity("ムービー");
        const auto *blackBackground = nvm->sceneGraph().findEntity("BGBUF1");
        check(movieEntity && blackBackground &&
                  movieEntity->z > blackBackground->z,
              "SG prologue movie must render above the black background");

        for (int frame = 0; frame < 400; ++frame) {
          engineRuntime.advanceStoryTime(0.1);
          engineRuntime.update();
          if (!engineRuntime.dialogueText().empty())
            break;
          // A real run pumps MediaPlayer::update() from the render callback
          // until the movie drains. This headless test has no render loop, so
          // simulate the decoder reaching EOF after the intro was observed.
          if (nvm->activeMovie().active && !nvm->activeMovie().loop)
            nvm->notifyMovieFinished(nvm->activeMovie().entityName);
          if (nvm->waitingForKey())
            engineRuntime.handleAdvanceAction();
        }
        const std::string firstLine = engineRuntime.dialogueText();
        check(!firstLine.empty(),
              "Selecting Start on SG title menu must enter sg01_01 prologue "
              "with visible dialogue");

        const auto dialogueSave =
            std::filesystem::temp_directory_path() /
            ("kotonoha-sg-dialogue-" +
             std::to_string(SDL_GetPerformanceCounter()) + ".n2sv");
        const auto dialogueScript = nvm->currentScriptPath();
        const auto dialogueLine = nvm->currentLine();
        const auto dialogueSpeaker = nvm->dialogueSystem().speaker();
        engineRuntime.saveGame(dialogueSave.string());
        std::error_code dialogueSaveError;
        check(std::filesystem::is_regular_file(dialogueSave, dialogueSaveError) &&
                  !dialogueSaveError &&
                  std::filesystem::file_size(dialogueSave, dialogueSaveError) > 0 &&
                  !dialogueSaveError,
              "SG prologue dialogue checkpoint was not written");

        // Advance dialogue with Enter and verify dialogue progresses.
        SDL_Event enter{};
        enter.type = SDL_EVENT_KEY_DOWN;
        enter.key.key = SDLK_RETURN;
        enter.key.down = true;
        bool advanced = false;
        for (int attempt = 0; attempt < 20 && !advanced; ++attempt) {
          engineRuntime.onEvent(enter);
          for (int f = 0; f < 10; ++f) {
            engineRuntime.advanceStoryTime(0.1);
            engineRuntime.update();
          }
          if (engineRuntime.dialogueText() != firstLine)
            advanced = true;
        }
        check(advanced,
              "Pressing Enter must advance SG sg01_01 prologue dialogue");
        engineRuntime.loadGame(dialogueSave.string());
        check(nvm->currentScriptPath() == dialogueScript &&
                  nvm->currentLine() == dialogueLine &&
                  engineRuntime.dialogueText() == firstLine &&
                  nvm->dialogueSystem().speaker() == dialogueSpeaker,
              "Loading SG prologue dialogue save did not restore checkpoint");
        std::filesystem::remove(dialogueSave, dialogueSaveError);
        check(!dialogueSaveError,
              "Could not remove the temporary SG dialogue save");

        // Continue the retail prologue until its first in-story choice. This
        // is a bounded interactive progression probe: movies are
        // completed deterministically in the headless run, and key waits are
        // advanced just as a player would advance dialogue or finish a
        // blocking entity animation.
        std::string previousDialogue = engineRuntime.dialogueText();
        size_t progressedDialogues = 0;
        bool attemptedPhoneCall = false;
        bool requestedPhoneCall = false;
        const auto executedBeforeProgress = nvm->totalExecuted();
        for (int frame = 0; frame < 60000 && !nvm->waitingForChoice();
             ++frame) {
          engineRuntime.advanceStoryTime(0.1);
          engineRuntime.update();
          if (!attemptedPhoneCall &&
              engineRuntime.dialogueText().find(
                  "I check my pants and coat pockets.") != std::string::npos) {
            attemptedPhoneCall = true;
            SDL_Event callPhone{};
            callPhone.type = SDL_EVENT_KEY_DOWN;
            callPhone.key.key = SDLK_P;
            callPhone.key.down = true;
            requestedPhoneCall = engineRuntime.onEvent(callPhone);
          }
          if (nvm->activeMovie().active && !nvm->activeMovie().loop)
            nvm->notifyMovieFinished(nvm->activeMovie().entityName);
          if (nvm->addressBookPickerActive())
            engineRuntime.onEvent(enter);
          const auto waitState = nvm->debugWaitState();
          if (nvm->waitingForKey() ||
              waitState.find("entity-animation") != std::string::npos)
            engineRuntime.handleAdvanceAction();
          const auto currentDialogue = engineRuntime.dialogueText();
          if (!currentDialogue.empty() && currentDialogue != previousDialogue) {
            previousDialogue = currentDialogue;
            ++progressedDialogues;
          }
        }
        std::uint64_t unsupportedHits = 0;
        std::vector<std::pair<std::uint16_t, std::uint64_t>> unsupportedSummary;
        for (const auto &[opcode, unsupported] : nvm->unsupportedOpcodes()) {
          unsupportedHits += unsupported.hits;
          unsupportedSummary.emplace_back(opcode, unsupported.hits);
        }
        std::sort(unsupportedSummary.begin(), unsupportedSummary.end(),
                  [](const auto &a, const auto &b) {
                    return a.second > b.second;
                  });
        std::cout << "[Steins;Gate] Prologue progress: script="
                  << nvm->currentScriptPath() << " line=" << nvm->currentLine()
                  << " dialogueChanges=" << progressedDialogues
                  << " choices=" << nvm->activeChoices().size()
                  << " instructions="
                  << nvm->totalExecuted() - executedBeforeProgress
                  << " phoneCallInput=" << requestedPhoneCall
                  << " waitingForKey=" << nvm->waitingForKey()
                  << " movieActive=" << nvm->activeMovie().active
                  << " finished=" << nvm->finished()
                  << " threads=" << nvm->threadCount()
                  << " unsupportedOpcodes=" << nvm->unsupportedOpcodes().size()
                  << " unsupportedHits=" << unsupportedHits
                  << " waits=" << nvm->debugWaitState() << "\n";
        if (sgAssets->contains("nss/macrosys2.nsb")) {
          const auto scriptBytes = sgAssets->read("nss/macrosys2.nsb");
          const auto mapBytes = sgAssets->contains("nss/macrosys2.map")
                                    ? sgAssets->read("nss/macrosys2.map")
                                    : std::vector<std::uint8_t>{};
          const auto macroScript = N2System::NsbScript::parse(
              "nss/macrosys2.nss", scriptBytes, mapBytes);
          const auto &instructions = macroScript.instructions();
          for (std::size_t pc = 0; pc < instructions.size(); ++pc) {
            const auto &instruction = instructions[pc];
            const auto stalledLine = nvm->currentLine();
            if (instruction.line + 16 < stalledLine ||
                instruction.line > stalledLine + 16)
              continue;
            std::cout << "[Steins;Gate] Stalled-thread context pc=" << pc
                      << " line=" << instruction.line << " op=0x"
                      << std::hex << instruction.opcode << std::dec << " args=";
            for (const auto &arg : instruction.args)
              std::cout << "[" << arg << "]";
            std::cout << "\n";
          }
          if (const auto *cursor = nvm->findVar("$SW_PHONE_ADRMENUCUR")) {
            std::cout << "[Steins;Gate] Phone address-menu cursor="
                      << cursor->asInt() << " value=" << cursor->asString()
                      << "\n";
          } else {
            std::cout << "[Steins;Gate] Phone address-menu cursor=<unset>\n";
          }
          std::cout << "[Steins;Gate] Phone picker active="
                    << nvm->addressBookPickerActive()
                    << " contacts=" << nvm->phoneState().addressBook.size()
                    << " target="
                    << (nvm->findVar("$LR_TARGET_PhID")
                            ? nvm->findVar("$LR_TARGET_PhID")->asString()
                            : std::string("<unset>"))
                    << " selected="
                    << (nvm->findVar("$SW_PHONE_ADRCURCNO")
                            ? nvm->findVar("$SW_PHONE_ADRCURCNO")->asString()
                            : std::string("<unset>"))
                    << "\n";
          for (std::size_t functionPc = 0; functionPc < instructions.size();
               ++functionPc) {
            const auto &declaration = instructions[functionPc];
            if (declaration.opcode != 0x097 || declaration.args.empty() ||
                declaration.args.front() !=
                    "function.macrosys2_SELECT_ADDRESSBOOK")
              continue;
            for (std::size_t bodyPc = functionPc + 1;
                 bodyPc < instructions.size() &&
                 instructions[bodyPc].opcode != 0x0d7;
                 ++bodyPc) {
              const auto &instruction = instructions[bodyPc];
              if (instruction.opcode == 0x0ce && !instruction.args.empty())
                std::cout << "[Steins;Gate] Address-book helper call line="
                          << instruction.line << " target="
                          << instruction.args.front() << "\n";
            }
            break;
          }
          for (std::size_t pc = 0; pc < instructions.size(); ++pc) {
            if (instructions[pc].opcode != 0x0fa ||
                instructions[pc].line != 693)
              continue;
            const auto first = pc > 6 ? pc - 6 : 0;
            const auto last = std::min(instructions.size(), pc + 7);
            for (auto contextPc = first; contextPc < last; ++contextPc) {
              const auto &instruction = instructions[contextPc];
              std::cout << "[Steins;Gate] Opcode context pc=" << contextPc
                        << " line=" << instruction.line << " op=0x"
                        << std::hex << instruction.opcode << std::dec
                        << " argc=" << instruction.args.size() << "\n";
              if (contextPc == pc - 2 && instruction.opcode == 0x097) {
                std::cout << "[Steins;Gate] Opcode owner symbol="
                          << (instruction.args.empty()
                                  ? "<missing>"
                                  : instruction.args.front())
                          << "\n";
              }
            }
          }
        }
        for (const auto &assetPath : sgAssets->listAsset("nss/")) {
          if (assetPath.size() < 4 ||
              assetPath.substr(assetPath.size() - 4) != ".nsb")
            continue;
          const auto mapPath = assetPath.substr(0, assetPath.size() - 4) + ".map";
          const auto script = N2System::NsbScript::parse(
              assetPath,
              sgAssets->read(assetPath),
              sgAssets->contains(mapPath) ? sgAssets->read(mapPath)
                                          : std::vector<std::uint8_t>{});
          std::string owner;
          std::size_t addressBookSites = 0;
          std::size_t phoneAssetReferences = 0;
          const auto &instructions = script.instructions();
          for (const auto &instruction : instructions) {
            if ((instruction.opcode == 0x094 || instruction.opcode == 0x097) &&
                !instruction.args.empty())
              owner = instruction.args.front();
            for (const auto &arg : instruction.args) {
              std::string foldedArg = arg;
              std::transform(foldedArg.begin(), foldedArg.end(),
                             foldedArg.begin(), [](unsigned char c) {
                               return static_cast<char>(std::tolower(c));
                             });
              if (foldedArg.find("cg/sys/phone/") != std::string::npos ||
                  foldedArg.find("pacg") != std::string::npos ||
                  foldedArg.find("pwcg") != std::string::npos) {
                if (phoneAssetReferences++ < 120) {
                  std::cout << "[Steins;Gate] Phone script reference script="
                            << assetPath << " line=" << instruction.line
                            << " owner=" << owner << " op=0x" << std::hex
                            << instruction.opcode << std::dec << " asset="
                            << arg << "\n";
                  if (assetPath == "nss/macrosys2.nsb") {
                    const auto pc = static_cast<std::size_t>(
                        &instruction - instructions.data());
                    const auto first = pc > 10 ? pc - 10 : 0;
                    const auto last = std::min(instructions.size(), pc + 11);
                    for (auto contextPc = first; contextPc < last;
                         ++contextPc) {
                      const auto &context = instructions[contextPc];
                      std::cout << "[Steins;Gate] Phone function context pc="
                                << contextPc << " line=" << context.line
                                << " op=0x" << std::hex << context.opcode
                                << std::dec << " args=";
                      for (const auto &contextArg : context.args)
                        std::cout << "[" << contextArg << "]";
                      std::cout << "\n";
                    }
                  }
                }
              }
            }
            if (instruction.opcode == 0x0ce && !instruction.args.empty() &&
                instruction.args.front().find("SELECT_ADDRESSBOOK") !=
                    std::string::npos) {
              std::cout << "[Steins;Gate] Address-book call site script="
                        << assetPath << " line=" << instruction.line
                        << " owner=" << owner << " target="
                        << instruction.args.front() << " argc="
                        << instruction.args.size() - 1 << "\n";
              if (addressBookSites++ < 2) {
                const auto pc = static_cast<std::size_t>(
                    &instruction - instructions.data());
                const auto first = pc > 5 ? pc - 5 : 0;
                const auto last = std::min(instructions.size(), pc + 6);
                for (auto contextPc = first; contextPc < last; ++contextPc) {
                  const auto &context = instructions[contextPc];
                  std::cout << "[Steins;Gate] Address-book context "
                            << assetPath << " pc=" << contextPc << " line="
                            << context.line << " op=0x" << std::hex
                            << context.opcode << std::dec << " args=";
                  for (const auto &arg : context.args)
                    std::cout << "[" << arg << "]";
                  std::cout << "\n";
                }
              }
            }
          }
        }
        for (const auto &assetPath : sgAssets->listAsset("")) {
          std::string folded = assetPath;
          std::transform(folded.begin(), folded.end(), folded.begin(),
                         [](unsigned char c) {
                           return static_cast<char>(std::tolower(c));
                         });
          if (folded.find("phone") != std::string::npos ||
              folded.find("address") != std::string::npos ||
              folded.find("mail") != std::string::npos) {
            std::cout << "[Steins;Gate] Phone-related asset " << assetPath
                      << "\n";
          }
        }
        for (std::size_t i = 0;
             i < std::min<std::size_t>(unsupportedSummary.size(), 8); ++i) {
          const auto &entry =
              nvm->unsupportedOpcodes().at(unsupportedSummary[i].first);
          std::cout << "[Steins;Gate] Unsupported opcode "
                    << unsupportedSummary[i].first << " hits="
                    << unsupportedSummary[i].second << " argc="
                    << entry.argumentCount << " line=" << entry.line
                    << " script=" << entry.module
                    << "\n";
        }
        if (!nvm->waitingForChoice())
          std::cout << "[Steins;Gate] Main thread recent instructions:\n"
                    << nvm->debugRecentInstructions(0) << "\n";
        check(nvm->waitingForChoice(),
              "SG retail progression did not reach its first in-story choice");

        // The runtime and Engine share the provider. Verify shutdown
        // destroys the native font atlas and its cached SDL textures while
        // the Engine renderer is still alive, including repeated teardown.
        engineRuntime.shutdown();
        check(sgAssets->cachedTextures() == 0,
              "N2System shutdown must release provider GPU textures");
        engineRuntime.shutdown();
        check(TTF_WasInit() > 0,
              "Engine UI must remain TTF-initialized during N2 teardown");
      }

      std::cout << "[Steins;Gate] Retail verification PASSED!\n";
    }
    return 0;
  } catch (const std::exception &e) {
    std::cerr << "N2SystemTest error: " << e.what() << "\n";
    return 1;
  }
}
