#pragma once
#include <Kotonoha/core/Runtime.hpp>
#include <RealLive/RealLiveAssets.hpp>
#include <cstdint>
namespace RealLive {
class RealLiveRuntime final : public Kotonoha::Runtime {
  struct Impl;
  std::unique_ptr<Impl> impl;

public:
  struct RenderStats {
    uint64_t filteredPatterns = 0;
    uint64_t filteredDCFrames = 0;
    uint64_t filteredSceneFrames = 0;
    uint64_t textureUploads = 0;
    uint64_t originalImageUploads = 0;
    uint64_t gpuFrames = 0;
    uint64_t softwareEffectFrames = 0;
  };
  explicit RealLiveRuntime(std::shared_ptr<Kotonoha::Providers::RealLiveAssets>,
                           int scene = -1);
  ~RealLiveRuntime() override;
  void shutdown();
  bool continuousTouch() const override { return true; }
  // REA: classic AIR uses Air.ico; CLANNAD_FV ships CLANNAD_FV.ICO. Both are
  // resolved from the user's local game assets by the shared engine helper.
  Kotonoha::WindowIcon windowIcon() const override {
    return windowIconFor(gameTitle().find("CLANNAD") != std::string::npos
                             ? "CLANNAD_FV.ICO"
                             : "Air.ico");
  }
  std::string diagnostic() const override;
  std::string gameTitle() const override;
  bool hasGenericRuntimeName() const override { return true; }
  int debugMouseCursor() const;
  RenderStats renderStats() const;
  void initMenu(Kotonoha::Engine &) override;
  void initGameplay(Kotonoha::Engine &) override;
  void update() override;
  bool onEvent(Kotonoha::EventRef) override;
  void saveGame(const std::string &) override;
  void loadGame(const std::string &) override;
  Kotonoha::Translation::SourceTexts translationSources() const override;
  std::vector<std::string> activeTranslationKeys() const override;
  int translationRoute() const override;
  std::string nodeClockKey() const override;
  std::size_t predictivePosition() const override;
  std::optional<std::vector<std::string>> predictiveAssets() const override;
  std::vector<int> translationRoutes() const override;
  std::vector<std::string> translationTexts(int route) const override;
  std::string debugNode() const override;
  std::vector<Kotonoha::DebugNode> debugNodes() const override;
  std::vector<Kotonoha::DebugAudioAsset> debugSceneAudio() override;
  std::optional<Kotonoha::AudioClip>
  debugOriginalAudio(const std::string &) override;
  void debugJumpToNode(const std::string &) override;
  void debugRestartScene() override;
  bool debugStep();
  SDL_Point viewport() const override { return {960, 720}; }
  SDL_FPoint sceneSize(const Kotonoha::Scene &) const override;
};
} // namespace RealLive
