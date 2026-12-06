// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/Runtime.hpp>
#include <SDL3/SDL.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <string>

namespace {

class MockRuntime final : public Kotonoha::Runtime {
public:
  MockRuntime(std::string runtimeName, bool generic, std::string metaTitle = {})
      : Runtime(std::move(runtimeName), "0.1.0", "me.hirameki.kotonoha.test"),
        generic_(generic), title_(std::move(metaTitle)) {}

  std::string gameTitle() const override { return title_; }
  bool hasGenericRuntimeName() const override { return generic_; }

  void setDynamicTitle(std::string next) { title_ = std::move(next); }

private:
  bool generic_ = false;
  std::string title_;
};

void testGameTitleFromPath() {
  using Kotonoha::gameTitleFromPath;
  assert(gameTitleFromPath("/Users/test/Games/AIR") == "AIR");
  assert(gameTitleFromPath("/Users/test/Games/AIR/") == "AIR");
  assert(gameTitleFromPath("/Users/test/Games/AIR/files") == "AIR");
  assert(gameTitleFromPath("/Users/test/Games/MyVN/game/") == "MyVN");
  assert(gameTitleFromPath("/Users/test/Games/ZeroNoTsukaima.iso") ==
         "ZeroNoTsukaima");
  assert(gameTitleFromPath("C:\\Games\\CLANNAD\\kineticdata\\") == "CLANNAD");
  assert(gameTitleFromPath("/Games/沙耶の唄/data") == "沙耶の唄");
  assert(gameTitleFromPath("https://example.com/AIR/data") == "");
  assert(gameTitleFromPath("http://localhost:3000/game") == "");
  assert(gameTitleFromPath("") == "");
}

void testGenericRuntimeUsesLauncherTitleThenMetadataAndSubtitle() {
  MockRuntime runtime("LucaSystem", true);
  Kotonoha::EngineOptions options;
  options.launcher = false;
  options.persistSettings = false;
  options.skipEngineSplash = true;
  options.gameTitle = "AIR";
  options.settings.renderer = "software";

  Kotonoha::Engine engine(runtime, options);
  assert(engine.gameTitle() == "AIR");
  assert(engine.windowTitle() == "AIR");
  assert(std::string(SDL_GetWindowTitle(&engine.GetWindow())) == "AIR");
  assert(std::string(SDL_GetAppMetadataProperty(
             SDL_PROP_APP_METADATA_NAME_STRING)) == "AIR");

  // Runtime-discovered metadata overrides the folder/launcher title on Iterate.
  runtime.setDynamicTitle("AIR Full Voice");
  engine.Iterate();
  assert(engine.gameTitle() == "AIR Full Voice");
  assert(engine.windowTitle() == "AIR Full Voice");
  assert(std::string(SDL_GetWindowTitle(&engine.GetWindow())) ==
         "AIR Full Voice");
  assert(std::string(SDL_GetAppMetadataProperty(
             SDL_PROP_APP_METADATA_NAME_STRING)) == "AIR Full Voice");

  // Window subtitle (e.g. RealLive date/chapter) keeps base gameTitle clean.
  engine.setWindowSubtitle("17 de Julho (Seg)");
  assert(engine.gameTitle() == "AIR Full Voice");
  assert(engine.windowTitle() == "AIR Full Voice — 17 de Julho (Seg)");
  assert(std::string(SDL_GetWindowTitle(&engine.GetWindow())) ==
         "AIR Full Voice — 17 de Julho (Seg)");

  // Explicit script title overrides runtime metadata while preserving subtitle.
  engine.setGameTitle("AIR (Steam)");
  assert(engine.gameTitle() == "AIR (Steam)");
  assert(engine.windowTitle() == "AIR (Steam) — 17 de Julho (Seg)");
  assert(std::string(SDL_GetWindowTitle(&engine.GetWindow())) ==
         "AIR (Steam) — 17 de Julho (Seg)");
}

void testSingleGameRuntimePreservesCanonicalTitleOverFolderName() {
  MockRuntime runtime("School Days HQ", false);
  Kotonoha::EngineOptions options;
  options.launcher = false;
  options.persistSettings = false;
  options.skipEngineSplash = true;
  options.gameTitle = "sdhq_backup_v102";
  options.settings.renderer = "software";

  Kotonoha::Engine engine(runtime, options);
  assert(engine.gameTitle() == "School Days HQ");
  assert(std::string(SDL_GetWindowTitle(&engine.GetWindow())) ==
         "School Days HQ");

  // Explicit runtime upgrades (such as Zero no Tsukaima EditionTitle) still
  // update the window bar and app metadata.
  engine.setGameTitle("Zero no Tsukaima: Shouakuma to Shunpuu no Concerto");
  assert(engine.gameTitle() ==
         "Zero no Tsukaima: Shouakuma to Shunpuu no Concerto");
  assert(std::string(SDL_GetWindowTitle(&engine.GetWindow())) ==
         "Zero no Tsukaima: Shouakuma to Shunpuu no Concerto");
}

void testInitialMetadataTitleBeforeWindowCreation() {
  MockRuntime runtime("REALLIVE", true, "CLANNAD");
  Kotonoha::EngineOptions options;
  options.launcher = false;
  options.persistSettings = false;
  options.skipEngineSplash = true;
  options.gameTitle = "clannad_folder";
  options.settings.renderer = "software";

  Kotonoha::Engine engine(runtime, options);
  assert(engine.gameTitle() == "CLANNAD");
  assert(std::string(SDL_GetWindowTitle(&engine.GetWindow())) == "CLANNAD");
}

} // namespace

int main() {
  testGameTitleFromPath();
  testGenericRuntimeUsesLauncherTitleThenMetadataAndSubtitle();
  testSingleGameRuntimePreservesCanonicalTitleOverFolderName();
  testInitialMetadataTitleBeforeWindowCreation();
  return 0;
}
