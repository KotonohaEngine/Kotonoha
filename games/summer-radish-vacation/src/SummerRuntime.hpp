#pragma once
#include <Kotonoha/core/Runtime.hpp>
#include <SummerRadish/SummerAssets.hpp>
namespace SummerRadish {
class SummerRuntime final : public Kotonoha::Runtime {
  struct Impl;
  std::unique_ptr<Impl> impl;

public:
  explicit SummerRuntime(std::shared_ptr<Kotonoha::Providers::SummerAssets>,
                         std::string name = "Summer Radish Vacation!!",
                         std::string appId =
                             "me.hirameki.kotonoha.summerradishvacation");
  ~SummerRuntime() override;
  void shutdown();
  void initMenu(Kotonoha::Engine &) override;
  void initGameplay(Kotonoha::Engine &) override;
  void update() override;
  bool onEvent(Kotonoha::EventRef) override;
  void saveGame(const std::string &) override;
  void loadGame(const std::string &) override;
  Kotonoha::Translation::SourceTexts translationSources() const override;
  int translationRoute() const override;
  std::vector<std::string> activeTranslationKeys() const override;
  std::vector<Kotonoha::DebugAudioAsset> debugSceneAudio() override;
  std::string debugNode() const override;
  std::string nodeClockKey() const override;
  std::size_t predictivePosition() const override;
  std::optional<std::vector<std::string>> predictiveAssets() const override;
  std::vector<Kotonoha::DebugNode> debugNodes() const override;
  void debugJumpToNode(const std::string &) override;
  [[nodiscard]] bool isMeoOverlayOpen() const;
  // REA: icon.ico is the shell icon for both Summer Radish and MEO builds.
  Kotonoha::WindowIcon windowIcon() const override {
    return windowIconFor("icon.ico");
  }
  [[nodiscard]] bool continuousTouch() const override { return true; }
  SDL_Point viewport() const override { return {960, 720}; }
  SDL_FPoint sceneSize(const Kotonoha::Scene &) const override;
};
} // namespace SummerRadish
