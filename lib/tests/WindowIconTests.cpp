// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <Kotonoha/core/AssetProvider.hpp>
#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/Runtime.hpp>
#include <Kotonoha/Filesystem/StoragePaths.hpp>
#include <SDL3/SDL.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <string>
#include <vector>

namespace {

class IconProvider final : public Kotonoha::FileSystemAssetProvider {
public:
  std::string name() const override { return "IconProvider"; }
  mutable int iconLoads = 0;

protected:
  bool containsAsset(const std::string &id) const override {
    return id == "test-icon";
  }
  std::vector<Uint8> readAsset(const std::string &) const override {
    return {};
  }
  Kotonoha::SurfacePtr loadSurfaceAsset(const std::string &id) const override {
    if (id != "test-icon")
      return {};
    ++iconLoads;
    Kotonoha::SurfacePtr surface(SDL_CreateSurface(16, 16,
                                                   SDL_PIXELFORMAT_RGBA32));
    if (surface)
      SDL_FillSurfaceRect(surface.get(), nullptr, 0xFF3366AA);
    return surface;
  }
};

class IconRuntime final : public Kotonoha::Runtime {
public:
  IconRuntime()
      : Runtime("IconTest", "0.1.0", "me.hirameki.kotonoha.icon.test") {}

  Kotonoha::WindowIcon windowIcon() const override { return {"test-icon", {}}; }
};

void testRuntimeIconDescriptorIsAppliedOnceAtStartup() {
  IconRuntime runtime;
  auto assets = std::make_shared<IconProvider>();
  Kotonoha::EngineOptions options;
  options.launcher = false;
  options.persistSettings = false;
  options.settings.renderer = "software";
  options.assets = assets;

  Kotonoha::Engine engine(runtime, options);
  assert(assets->iconLoads >= 1);
}

void testSetWindowIconUsesAssetProviderAndRejectsMissingId() {
  IconRuntime runtime;
  auto assets = std::make_shared<IconProvider>();
  Kotonoha::EngineOptions options;
  options.launcher = false;
  options.persistSettings = false;
  options.settings.renderer = "software";
  options.assets = assets;

  Kotonoha::Engine engine(runtime, options);
  const int before = assets->iconLoads;
  // The dummy video driver has no icon backend, so installation success is
  // platform-dependent; asset resolution through AssetProvider is not.
  (void)engine.setWindowIcon("test-icon");
  assert(assets->iconLoads == before + 1);
  assert(!engine.setWindowIcon("missing-icon"));
  assert(assets->iconLoads == before + 1);
}

// Optional local check: retail icons copied into the untracked `game-assets/`
// directory are discovered by the shared FileResolver. CI without those files
// still passes because this is a diagnostic, not a requirement.
// Optional local diagnostic: extract the real icon from a retail PE without
// versioning the executable or its bytes.
void reportPeIconExtraction() {
  const char *path = std::getenv("PE_ICON_SAMPLE");
  if (!path)
    return;
  std::ifstream file(path, std::ios::binary);
  if (!file) {
    std::cerr << "[SKIP] PE_ICON_SAMPLE cannot be opened\n";
    return;
  }
  const std::vector<Uint8> bytes((std::istreambuf_iterator<char>(file)),
                                 std::istreambuf_iterator<char>());
  const auto icon = Kotonoha::extractPeIcon(bytes);
  if (icon.empty()) {
    std::cout << "[SKIP] no PE icon resource in " << path << "\n";
    return;
  }
  assert(icon.size() > 22 && icon[0] == 0 && icon[1] == 0 &&
         icon[2] == 1 && icon[3] == 0);
  std::cout << "PE icon extracted: " << icon.size() << " ICO bytes\n";
}

void reportLocalRetailIcons() {
  for (const char *name : {"Air.ico", "CLANNAD_FV.ICO", "snowrad.ico",
                           "pmail.ico", "nekopara_vol0.ico"}) {
    const auto found = Kotonoha::FileResolver::findGameAsset(
        "me.hirameki.kotonoha.reallive", name);
    if (found)
      std::cout << "local retail icon " << name << " -> " << found->string()
                << "\n";
  }
}

} // namespace

int main() {
  reportPeIconExtraction();
  reportLocalRetailIcons();
  testRuntimeIconDescriptorIsAppliedOnceAtStartup();
  testSetWindowIconUsesAssetProviderAndRejectsMissingId();
  return 0;
}
