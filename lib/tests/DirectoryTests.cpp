#include <Kotonoha/Filesystem/StoragePaths.hpp>
#include <Kotonoha/core/AssetOverlay.hpp>
#include <Kotonoha/core/AssetProvider.hpp>
#include <Kotonoha/core/Settings.hpp>
#include <Kotonoha/integrations/RichPresence.hpp>
#include <SDL3/SDL.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace Kotonoha;
namespace fs = std::filesystem;

void require(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

bool contains(const std::vector<fs::path> &paths, const fs::path &path) {
  return std::find(paths.begin(), paths.end(), path) != paths.end();
}

struct Fixture {
  fs::path previous = fs::current_path();
  fs::path root;
  Fixture() {
    root =
        fs::temp_directory_path() /
        ("kotonoha-directories-" + std::to_string(SDL_GetPerformanceCounter()));
    fs::create_directories(root);
    // temp_directory_path() pode expor o symlink /var do macOS; canonicamos
    // para que os caminhos resolvidos pelo engine (via current_path) coincidam.
    root = fs::canonical(root);
  }
  ~Fixture() {
    std::error_code error;
    fs::current_path(previous, error);
    fs::remove_all(root, error);
  }
};

void layouts(const fs::path &root) {
  StorageLocations locations;
  locations.packageIdentifier = "com.example.game";
  locations.resources = root / "App.app/Contents/Resources";
  locations.workingDirectory = root / "source";
  for (const auto &base :
       {root / "AppData/Roaming", root / "Library/Application Support",
        root / ".local/share"}) {
    locations.userData = base;
    auto layout = directoryLayout(locations, "amagami");
    const auto expectedDocs = base / "Kotonoha" / locations.packageIdentifier;
    require(layout.documents == expectedDocs,
            "Desktop Documents root excludes the save directory");
    require(layout.saves == expectedDocs / "save",
            "Every desktop uses the package's singular save directory");
    require(layout.engineAssets.front() == locations.resources / "assets",
            "Bundle engine assets take precedence over the working directory");
    require(layout.gameAssets.front() == locations.resources / "game-assets",
            "Bundle game assets have their own root");
    require(directoryLayout(locations).saves == layout.saves,
            "An omitted source-game slug does not change save identity");
    require(contains(layout.gameAssets,
                     locations.workingDirectory / "games/amagami/game-assets"),
            "Source-tree game assets");
  }

  locations.userData = root / "AppData/Roaming";
  locations.packageIdentifier.clear();
  const auto noIdentity = directoryLayout(locations, "amagami");
  require(noIdentity.documents.empty() && noIdentity.saves.empty(),
          "Missing package ID cannot share the desktop Documents root");
  locations.packageIdentifier = "com.example.game";
  locations.userData.clear();
  const auto noUserRoot = directoryLayout(locations, "amagami");
  require(noUserRoot.documents.empty() && noUserRoot.saves.empty(),
          "Missing user root cannot create relative desktop save paths");

  locations.platform = StoragePlatform::Android;
  locations.resources = root / "data/data/com.example.game/files";
  locations.privateGameAssets = root / "data/data/com.example.game/game_assets";
  locations.obb = root / "Android/obb/com.example.game";
  locations.userData = root / "Android/data/com.example.game/files";
  const auto android = directoryLayout(locations);
  require(android.engineAssets ==
              std::vector<fs::path>{locations.resources / "assets"},
          "Android engine assets only use private files/assets");
  require(contains(android.gameAssets, locations.privateGameAssets) &&
              contains(android.gameAssets, locations.obb) &&
              contains(android.gameAssets, locations.obb / "game_assets"),
          "Android accepts private game_assets and OBB data");
  require(android.saves == locations.userData / "save",
          "Android saves use external app data, not internal APK resources");
  for (const auto &base :
       {locations.resources, locations.privateGameAssets.parent_path(),
        locations.userData, locations.obb})
    require(
        contains(referenceCandidates(android, "overlay2"), base / "overlay2"),
        "Named overlays can live in internal data, files, external data or "
        "OBB");
  require(!contains(android.references, locations.workingDirectory),
          "Mobile lookups do not depend on process working directory");

  locations.platform = StoragePlatform::IOS;
  locations.resources = root / "Application/App.app";
  locations.userData = root / "Application/Documents";
  locations.obb.clear();
  locations.privateGameAssets.clear();
  auto ios = directoryLayout(locations);
  require(ios.documents == locations.userData,
          "iOS Documents root excludes the save directory");
  require(ios.saves == locations.userData / "save",
          "iOS saves are namespaced inside Files-accessible Documents");
  require(contains(ios.engineAssets, locations.resources / "assets") &&
              contains(ios.engineAssets, locations.userData / "assets") &&
              contains(ios.gameAssets, locations.userData / "game_assets"),
          "iOS supports both bundled and Documents assets");
  locations.packageIdentifier.clear();
  require(directoryLayout(locations).saves.empty(),
          "Missing metadata cannot silently create a game-name save directory");
}

void legacyMigration(const fs::path &root) {
  StorageLocations locations;
  locations.platform = StoragePlatform::Desktop;
  locations.resources = root / "resources";
  locations.userData = root / "legacy-migration";
  locations.packageIdentifier = "org.kotonoha.example";
  auto legacy = locations;
  legacy.packageIdentifier = "me.hirameki.kotonoha";
  const auto oldRoot = directoryLayout(legacy).documents;
  const auto newRoot = directoryLayout(locations).documents;
  fs::create_directories(oldRoot / "save");
  std::ofstream(oldRoot / "settings.json") << "legacy settings";
  std::ofstream(oldRoot / "save" / "slot.vn") << "legacy save";
  require(migrateLegacyDocuments(locations, legacy.packageIdentifier),
          "Existing legacy Documents move to corrected bundle identifier");
  require(fs::exists(newRoot / "settings.json") &&
              fs::exists(newRoot / "save" / "slot.vn") && !fs::exists(oldRoot),
          "Migrated settings and saves remain intact");
  fs::create_directories(oldRoot);
  std::ofstream(oldRoot / "settings.json") << "old";
  require(!migrateLegacyDocuments(locations, legacy.packageIdentifier) &&
              fs::exists(newRoot / "save" / "slot.vn") &&
              fs::exists(oldRoot / "settings.json"),
          "Migration never overwrites or deletes a newer directory");

  // Both mobile layouts are OS-scoped: changing a logical app identifier must
  // not rename an iOS Documents or Android/data directory.
  for (auto platform : {StoragePlatform::IOS, StoragePlatform::Android}) {
    locations.platform = platform;
    locations.userData = root / "mobile-documents";
    require(!migrateLegacyDocuments(locations, legacy.packageIdentifier),
            "Mobile OS-managed Documents layout must remain untouched");
  }
}

void relocation(Fixture &fixture) {
  fs::current_path(fixture.root);
  fs::create_directories("overlay2");
  std::ofstream("overlay2/scene.txt") << "translated";
  EngineSettings settings;
  settings.assetOverlays.emplace("overlay2",
                                 (fixture.root / "overlay2").string());
  settings.assetOverlayName = "overlay2";
  settings.translationPath = (fixture.root / "translation.json").string();
  settings.fontPath = (fixture.root / "custom.ttf").string();
  settings.vnFontPath = (fixture.root / "dialogue.ttf").string();
  settings.upscaling.shaderFiles =
      UpscaleShaderFileList({(fixture.root / "first.glsl").string(),
                             (fixture.root / "second.glsl").string()});
  const auto config = fixture.root / "settings.json";
  settings.save(config.string());
  auto restored = EngineSettings::load(config.string());
  const auto overlay2Absolute = (fixture.root / "overlay2").string();
  require(restored.assetOverlays.at("overlay2") == overlay2Absolute,
          "Settings store the overlay as name -> absolute path");
  require(restored.assetOverlayName == "overlay2",
          "Settings store the selected overlay name");
  require(restored.assetOverlayPath == overlay2Absolute,
          "Resolved overlay path is the persisted absolute");
  require(
      restored.translationPath == "translation.json" &&
          restored.fontPath == "custom.ttf" &&
          restored.vnFontPath == "dialogue.ttf" &&
          UpscaleShaderFiles(restored.upscaling.shaderFiles) ==
              std::vector<std::string>{"first.glsl", "second.glsl"},
      "Translations, fonts and ordered shaders also persist portable names");
  fs::create_directory("relocated");
  fs::rename("overlay2", "relocated/overlay2");
  // The persisted absolute no longer exists; without a matching name-based
  // candidate the overlay resolves to nothing.
  auto relocated = EngineSettings::load(config.string());
  require(relocated.assetOverlayPath.empty(),
          "A missing absolute overlay with no name candidate resolves empty");
  // Restore the overlay under a name-based candidate location and it resolves
  // by name.
  fs::create_directories("overlay2");
  std::ofstream("overlay2/scene.txt") << "translated";
  auto foundByName = EngineSettings::load(config.string());
  require(foundByName.assetOverlayPath == (fixture.root / "overlay2").string(),
          "The overlay name resolves through the standard folder search");
  AssetOverlay moved(foundByName.assetOverlayPath);
  require(!moved.resolve("scene.txt").empty(),
          "The name-resolved overlay still reads its assets");
  require(FileResolver::referenceName("C:\\old-machine\\overlay2\\") ==
              "overlay2",
          "Windows reference names are still portable to other platforms");

  fs::create_directory("overlay");
  std::ofstream("overlay/default.txt") << "auto";
  require(!AssetOverlay().resolve("default.txt").empty(),
          "Default overlay is discovered automatically");
  require(AssetOverlay("overlay2").resolve("default.txt").empty(),
          "Explicit overlay replaces automatic overlay selection");
  FileSystemAssetProvider provider;
  provider.setOverlay({});
  require(provider.overlayPath("default.txt").empty(),
          "Explicitly clearing an overlay disables it");

  fs::create_directories("game_assets/MyGame");
  std::ofstream("game_assets/MyGame/disc.iso") << "fixture";
  const auto candidates = FileResolver::candidates("MyGame");
  require(contains(candidates, fixture.root / "game_assets/MyGame"),
          "Launcher game directories use the same named-reference resolver");
  fs::create_directories("assets");
  std::ofstream("assets/directory-test.txt") << "engine";
  std::ofstream("game_assets/directory-test.txt") << "game";
  require(FileResolver::findAsset("assets/directory-test.txt") ==
                  fixture.root / "assets/directory-test.txt" &&
              FileResolver::findAsset("game_assets/directory-test.txt") ==
                  fixture.root / "game_assets/directory-test.txt",
          "Explicit asset mounts do not mix engine and game files with the "
          "same name");
  require(!gameAssetDirectory().empty(),
          "Empty game argument is valid before a launcher opens");
  require(saveDirectory().filename() == "save" &&
              saveDirectory().parent_path().filename() ==
                  "org.kotonoha.directories" &&
              saveDirectory().parent_path().parent_path().filename() ==
                  "Kotonoha",
          "Runtime save directory uses metadata and the singular save folder");
  fs::create_directories("assets/fonts");
  std::ofstream("assets/fonts/OFL.txt") << "font license";
  std::ofstream("assets/fonts/invalid.ttf") << "not a font";
  require(!FileResolver::isFontFile("assets/fonts/OFL.txt") &&
              !FileResolver::isFontFile("assets/fonts/invalid.ttf") &&
              FileResolver::isFontFile(FileResolver::font()),
          "Font catalog requires a supported extension and a font signature");
  const auto &fonts = FileResolver::getFontMap();
  require(!fonts.count("OFL.txt") && !fonts.count("invalid.ttf"),
          "Licenses and invalid files are not registered as memory fonts");

  // A font shipped with mixed-case extension must be found when a port uses
  // an extensionless or lowercase key (School Days typography does this).
  const auto reference = FileResolver::loadFontMemory(defaultFontName());
  require(!reference.empty(), "Default font bytes are available");
  const auto mixedCase = fs::path("assets/fonts/KotonohaCaseTest.TTF");
  {
    std::ofstream file(mixedCase, std::ios::binary);
    file.write(reinterpret_cast<const char *>(reference.data()),
               static_cast<std::streamsize>(reference.size()));
  }
  require(FileResolver::loadFontMemory("KotonohaCaseTest") == reference &&
              FileResolver::loadFontMemory("kotonohacasetest.ttf") == reference,
          "Font lookup ignores extension and letter case");
}
void sharedPresencePreferenceIsolation(const fs::path &root) {
  auto *env = SDL_GetEnvironment();
  require(env != nullptr, "SDL environment is available");
  const fs::path sharedRoot = root / "shared-user-data";
  const fs::path isolatedProfile = root / "isolated-profile";
  struct EnvGuard {
    SDL_Environment *env;
    ~EnvGuard() {
      SDL_UnsetEnvironmentVariable(env, "KOTONOHA_SHARED_DATA_DIR");
      SDL_UnsetEnvironmentVariable(env, "KOTONOHA_USER_DATA_DIR");
    }
  } guard{env};

  SDL_SetEnvironmentVariable(env, "KOTONOHA_SHARED_DATA_DIR",
                             sharedRoot.string().c_str(), true);
  SDL_SetEnvironmentVariable(env, "KOTONOHA_USER_DATA_DIR",
                             isolatedProfile.string().c_str(), true);

  const auto sharedDocs = sharedDocumentsDirectory("me.hirameki.kotonoha");
  const auto isolatedDocs = documentsDirectory("me.hirameki.kotonoha");
  require(sharedDocs == sharedRoot / "Kotonoha" / "me.hirameki.kotonoha",
          "Shared documents ignore per-game KOTONOHA_USER_DATA_DIR isolation");
  require(isolatedDocs == isolatedProfile,
          "Isolated profile root is used directly without a nested package");
  StorageLocations isolated;
  isolated.platform = StoragePlatform::Desktop;
  isolated.resources = root / "resources";
  isolated.userData = isolatedProfile;
  isolated.packageIdentifier = "me.hirameki.kotonoha.n2system";
  isolated.isolatedUserData = true;
  require(directoryLayout(isolated).documents == isolatedProfile &&
              directoryLayout(isolated).saves ==
                  isolatedProfile / "save",
          "Profiled game Documents and saves stay in the profile root");
  require(!Integrations::richPresencePreferenceEnabled(),
          "Missing shared Discord preference defaults to off");

  Integrations::setRichPresencePreference(true);
  require(Integrations::richPresencePreferenceEnabled(),
          "Shared Discord preference stays visible under save isolation");
  require(Integrations::richPresenceActive(),
          "Active Discord preference reflects shared opt-in");

  Integrations::setRichPresencePreference(false);
  require(!Integrations::richPresencePreferenceEnabled(),
          "Disabling shared Discord preference takes effect immediately");
}
} // namespace

int main() {
  try {
    SDL_SetAppMetadata("Directory tests", "1", "org.kotonoha.directories");
    Fixture fixture;
    layouts(fixture.root);
    legacyMigration(fixture.root);
    relocation(fixture);
    sharedPresencePreferenceIsolation(fixture.root);
    std::cout << "Directory layouts, references and relocation passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
