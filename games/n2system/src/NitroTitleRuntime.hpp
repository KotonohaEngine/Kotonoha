// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/Runtime.hpp>
#include <Kotonoha/core/SDL.hpp>
#include <Kotonoha/core/UI.hpp>
#include <Kotonoha/media/MediaPlayer.hpp>
#include <NitroPak/NpsRuntime.hpp>
#include <NitroPak/NpsScript.hpp>
#include <NitroPak/NitroPakAssets.hpp>
#include <N2System/NitroTitleScript.hpp>
#include <N2System/NitroTitleInput.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

// NitroSystem presentation path: plays the authored NPS command stream from
// the PAK archives through the shared SDL3 engine lifecycle. The script state
// machine is the shared, engine-neutral NitroPak::NpsRuntime. No retail EXE is
// involved and no game data is versioned here.
class NitroTitleRuntime final : public Kotonoha::Runtime {
public:
  NitroTitleRuntime()
      : Runtime("Kaigen's Ambition", "0.1.0",
                "me.hirameki.kotonoha.nitrops") {}

  SDL_Point viewport() const override { return {800, 600}; }

  std::string predictiveNode() const override {
    return scriptPath_.empty()
               ? std::string{}
               : scriptPath_ + " | cursor " + std::to_string(script_.cursor());
  }
  std::size_t predictivePosition() const override { return script_.cursor(); }
  std::optional<std::vector<std::string>> predictiveAssets() const override {
    if (!engine_)
      return std::vector<std::string>{};
    const auto nextBackground = script_.nextPredictableBackground();
    if (!nextBackground)
      return std::vector<std::string>{};
    const auto *assets =
        dynamic_cast<const NitroPak::NitroPakAssets *>(&engine_->GetAssets());
    if (!assets)
      return std::vector<std::string>{};

    const std::vector<std::string> candidates = {
        "cg/" + *nextBackground + ".jpg",
        "cg/" + *nextBackground + ".png",
        "cg/title/" + *nextBackground + ".jpg",
        "cg/title/" + *nextBackground + ".png",
        "cg/title/" + *nextBackground,
        "cg/" + *nextBackground};
    for (const auto &candidate : candidates) {
      if (!engine_->GetAssets().contains(candidate))
        continue;
      const auto range = assets->rangeForAsset(candidate);
      if (range)
        return std::vector<std::string>{Kotonoha::Runtime::predictiveRange(
            range->archivePath, range->offset, range->length)};
    }
    return std::vector<std::string>{};
  }

  void init(Kotonoha::Engine &engine) override {
    Kotonoha::Runtime::init(engine);
    initGameplay(engine);
    SetState(Kotonoha::GameState::Gameplay);
  }

  void initGameplay(Kotonoha::Engine &engine) override {
    engine_ = &engine;
    texture_ = {};
    currentBgm_.clear();
    scriptPath_.clear();
    externalLoads_ = 0;
    dialogue_.clear();
    choices_.clear();
    choosing_ = false;
    selected_ = 0;
    testSelectionCount_ = 0;
    testBackgroundLookupCount_ = 0;
    waitUntilNs_ = SDL_GetTicksNS();
    try {
      const std::string start = N2System::nitroTitleStartScript(
          engine.GetAssets());
      if (!start.empty()) {
        scriptPath_ = start;
        const auto bytes = engine.GetAssets().read(start);
        script_.load(NitroPak::parseNps(
            std::string(bytes.begin(), bytes.end())));
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS entry: %s",
                    start.c_str());
      } else {
        script_.load({});
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "NPS runtime: no entry script found");
      }
    } catch (...) {
      script_.load({});
    }
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS runtime loaded");
    advance();
  }

  void update() override {
    if (!engine_)
      return;
    if (choosing_) {
      // Headless QA hook: auto-select the highlighted option after a short
      // delay. Normal gameplay still requires a real key event.
      const char *forced = std::getenv("KOTONOHA_NPS_CHOICE");
      if ((forced || std::getenv("KOTONOHA_NPS_AUTOSELECT")) &&
          SDL_GetTicksNS() >= choiceUntilNs_) {
        if (forced && !choices_.empty()) {
          const std::string value(forced);
          std::size_t target = 0;
          if (value == "cycle") {
            target = choiceCounter_ % choices_.size();
            ++choiceCounter_;
          } else {
            try {
              target = static_cast<std::size_t>(std::stoul(value)) %
                       choices_.size();
            } catch (...) {
              target = 0;
            }
          }
          selected_ = target;
        }
        selectChoice();
      }
      return;
    }
    if (SDL_GetTicksNS() >= waitUntilNs_)
      advance();
  }

  bool onEvent(Kotonoha::EventRef event) override {
    if (!choosing_)
      return false;
    if (const auto choice =
            N2System::nitroTitleChoiceAt(event, choices_.size())) {
      selected_ = *choice;
      selectChoice();
      return true;
    }
    if (event.type != SDL_EVENT_KEY_DOWN || event.key.repeat)
      return false;
    const auto key = event.key.key;
    if (key == SDLK_DOWN || key == SDLK_UP) {
      if (!choices_.empty()) {
        const auto delta = key == SDLK_DOWN ? 1 : -1;
        selected_ = (selected_ + delta + choices_.size()) % choices_.size();
      }
      return true;
    }
    if (key == SDLK_RETURN || key == SDLK_SPACE || key == SDLK_KP_ENTER) {
      selectChoice();
      return true;
    }
    return false;
  }

  void selectChoice() {
    if (!choosing_ || choices_.empty())
      return;
    const auto label = choices_[selected_].attributes.find("text");
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS selected: %s",
                label == choices_[selected_].attributes.end()
                    ? ""
                    : label->second.c_str());
    const auto destination = script_.select(selected_);
    ++testSelectionCount_;
    choosing_ = false;
    choices_.clear();
    if (!destination.empty())
      SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS jumped to %s",
                  destination.c_str());
    waitUntilNs_ = SDL_GetTicksNS();
  }

#if defined(__EMSCRIPTEN__) && defined(KOTONOHA_WEB_SELFTEST)
  bool testChoosing() const noexcept { return choosing_; }
  unsigned testSelectionCount() const noexcept { return testSelectionCount_; }
  unsigned testBackgroundLookupCount() const noexcept {
    return testBackgroundLookupCount_;
  }
#endif

  void renderGameplay(Kotonoha::RendererRef renderer, float) override {
    if (bgm_.isOpen())
      bgm_.update(renderer);
    if (auto *texture = texture_.get())
      SDL_RenderTexture(&renderer, texture, nullptr, nullptr);
    if (!dialogue_.empty())
      engine_->GetVNUI().text(renderer, dialogue_, 48.0f, 430.0f, 704.0f);
    if (!choosing_)
      return;
    for (std::size_t i = 0; i < choices_.size(); ++i) {
      SDL_FRect box{80.0f, 500.0f + float(i) * 34.0f, 640.0f, 28.0f};
      const bool active = i == selected_;
      SDL_SetRenderDrawColor(&renderer, active ? 90 : 30, active ? 70 : 30,
                             active ? 160 : 60, 220);
      SDL_RenderFillRect(&renderer, &box);
      const auto text = choices_[i].attributes.find("text");
      if (text != choices_[i].attributes.end())
        engine_->GetVNUI().text(renderer, text->second, 88.0f,
                                502.0f + float(i) * 34.0f, 620.0f);
    }
    SDL_SetRenderDrawColor(&renderer, 0, 0, 0, 255);
  }

private:
  void waitFor(double seconds) {
    constexpr std::uint64_t kNsPerSecond = 1000000000ull;
    const auto capped = std::min(seconds, 2.0);
    waitUntilNs_ = SDL_GetTicksNS() +
                   static_cast<std::uint64_t>(capped * kNsPerSecond);
  }

  // NPS TIME values are frame counts at 60 Hz, not seconds.
  double frames(const std::string &value, double fallback) const {
    if (value.empty())
      return fallback;
    try {
      return std::stod(value) / 60.0;
    } catch (...) {
      return fallback;
    }
  }

  void advance() {
    while (engine_) {
      const auto step = script_.advance();
      switch (step.kind) {
      case NitroPak::NpsRuntime::StepKind::End:
        return;
      case NitroPak::NpsRuntime::StepKind::Background:
        texture_ = findBackground(step.parameter);
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS background %s: %s",
                    step.parameter.c_str(),
                    texture_.get() ? "loaded" : "missing");
        waitFor(0.4);
        return;
      case NitroPak::NpsRuntime::StepKind::Clear:
        texture_ = {};
        dialogue_.clear();
        waitFor(0.1);
        return;
      case NitroPak::NpsRuntime::StepKind::Transition:
        waitFor(0.1);
        return;
      case NitroPak::NpsRuntime::StepKind::Bgm: {
        const std::string id = "sound/" + step.parameter + ".ogg";
        if (!step.parameter.empty() && id != currentBgm_ &&
            engine_->GetAssets().contains(id)) {
          try {
            bgm_.open(engine_->GetAssets(), id, true, "bgm");
            if (bgm_.isOpen()) {
              currentBgm_ = id;
              SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS bgm: %s",
                          id.c_str());
            }
          } catch (...) {
          }
        }
        waitFor(0.1);
        return;
      }
      case NitroPak::NpsRuntime::StepKind::External: {
        if (externalLoads_ >= 16) {
          waitFor(0.1);
          return;
        }
        const std::string path = N2System::nitroTitleScriptPath(step.parameter);
        if (!engine_->GetAssets().contains(path)) {
          waitFor(0.1);
          return;
        }
        try {
          const auto bytes = engine_->GetAssets().read(path);
          script_.load(NitroPak::parseNps(
              std::string(bytes.begin(), bytes.end())));
          scriptPath_ = path;
          ++externalLoads_;
          SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS external: %s",
                      path.c_str());
          continue;
        } catch (...) {
          waitFor(0.1);
          return;
        }
      }
      case NitroPak::NpsRuntime::StepKind::Wait:
        waitFor(frames(step.parameter, 0.2));
        return;
      case NitroPak::NpsRuntime::StepKind::Choice:
        choices_ = script_.choices();
        choosing_ = true;
        selected_ = 0;
        choiceUntilNs_ = SDL_GetTicksNS() + 300000000ull;
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS choices=%zu",
                    choices_.size());
        for (std::size_t i = 0; i < choices_.size(); ++i) {
          const auto text = choices_[i].attributes.find("text");
          SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS option[%zu]=%s", i,
                      text == choices_[i].attributes.end()
                          ? ""
                          : text->second.c_str());
        }
        return;
      case NitroPak::NpsRuntime::StepKind::Text:
        dialogue_ = step.text;
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS text: %s",
                    dialogue_.c_str());
        waitFor(std::getenv("KOTONOHA_NPS_AUTOSELECT") ? 0.05 : 1.5);
        return;
      }
    }
  }

  Kotonoha::AssetProvider::TextureLease
  findBackground(const std::string &name) const {
#if defined(__EMSCRIPTEN__) && defined(KOTONOHA_WEB_SELFTEST)
    ++testBackgroundLookupCount_;
#endif
    for (const auto &candidate :
         {"cg/" + name + ".jpg", "cg/" + name + ".png",
          "cg/title/" + name + ".jpg", "cg/title/" + name + ".png",
          "cg/title/" + name, "cg/" + name}) {
      try {
        if (engine_->GetAssets().contains(candidate))
          return engine_->GetAssets().leaseTexture(engine_->GetRenderer(),
                                                   candidate);
      } catch (const std::exception &error) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "NPS texture %s: %s",
                    candidate.c_str(), error.what());
      }
    }
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(c); });
    for (const auto &path : engine_->GetAssets().list("cg/")) {
      const auto leaf = path.substr(path.find_last_of('/') + 1);
      if (leaf.find(lower) != std::string::npos) {
        try {
          return engine_->GetAssets().leaseTexture(engine_->GetRenderer(),
                                                   path);
        } catch (...) {
        }
      }
    }
    return {};
  }

  Kotonoha::Engine *engine_ = nullptr;
  NitroPak::NpsRuntime script_;
  std::vector<NitroPak::NpsCommand> choices_;
  std::size_t selected_ = 0;
  std::size_t choiceCounter_ = 0;
  unsigned testSelectionCount_ = 0;
  mutable unsigned testBackgroundLookupCount_ = 0;
  std::size_t externalLoads_ = 0;
  std::string scriptPath_;
  bool choosing_ = false;
  std::uint64_t waitUntilNs_ = 0;
  std::uint64_t choiceUntilNs_ = 0;
  Kotonoha::AssetProvider::TextureLease texture_;
  Kotonoha::MediaPlayer bgm_;
  std::string currentBgm_;
  std::string dialogue_;
};
