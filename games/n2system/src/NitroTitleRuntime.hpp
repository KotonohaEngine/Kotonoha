// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/Runtime.hpp>
#include <Kotonoha/core/SDL.hpp>
#include <Kotonoha/core/UI.hpp>
#include <Kotonoha/media/MediaPlayer.hpp>
#include <NitroPak/NpsRuntime.hpp>
#include <NitroPak/NpsScript.hpp>
#include <N2System/NitroTitleScript.hpp>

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

  void init(Kotonoha::Engine &engine) override {
    Kotonoha::Runtime::init(engine);
    initGameplay(engine);
    SetState(Kotonoha::GameState::Gameplay);
  }

  void initGameplay(Kotonoha::Engine &engine) override {
    engine_ = &engine;
    texture_ = nullptr;
    currentBgm_.clear();
    externalLoads_ = 0;
    dialogue_.clear();
    choices_.clear();
    choosing_ = false;
    selected_ = 0;
    waitUntilNs_ = SDL_GetTicksNS();
    try {
      const std::string start = N2System::nitroTitleStartScript(
          engine.GetAssets());
      if (!start.empty()) {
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
    if (!choosing_ || event.type != SDL_EVENT_KEY_DOWN || event.key.repeat)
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
    choosing_ = false;
    choices_.clear();
    if (!destination.empty())
      SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS jumped to %s",
                  destination.c_str());
    waitUntilNs_ = SDL_GetTicksNS();
  }

  void renderGameplay(Kotonoha::RendererRef renderer, float) override {
    if (bgm_.isOpen())
      bgm_.update(renderer);
    if (texture_)
      SDL_RenderTexture(&renderer, texture_, nullptr, nullptr);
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
                    step.parameter.c_str(), texture_ ? "loaded" : "missing");
        waitFor(0.4);
        return;
      case NitroPak::NpsRuntime::StepKind::Clear:
        texture_ = nullptr;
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

  // Borrowed from the shared AssetProvider cache; never owned or destroyed
  // here (the engine owns texture lifetime for every port).
  SDL_Texture *findBackground(const std::string &name) const {
    for (const auto &candidate :
         {"cg/" + name + ".jpg", "cg/" + name + ".png",
          "cg/title/" + name + ".jpg", "cg/title/" + name + ".png",
          "cg/title/" + name, "cg/" + name}) {
      try {
        if (engine_->GetAssets().contains(candidate)) {
          const auto bytes = engine_->GetAssets().read(candidate);
          return &engine_->GetAssets().texture(engine_->GetRenderer(),
                                               candidate);
        }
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
          return &engine_->GetAssets().texture(engine_->GetRenderer(), path);
        } catch (...) {
        }
      }
    }
    return nullptr;
  }

  Kotonoha::Engine *engine_ = nullptr;
  NitroPak::NpsRuntime script_;
  std::vector<NitroPak::NpsCommand> choices_;
  std::size_t selected_ = 0;
  std::size_t choiceCounter_ = 0;
  std::size_t externalLoads_ = 0;
  bool choosing_ = false;
  std::uint64_t waitUntilNs_ = 0;
  std::uint64_t choiceUntilNs_ = 0;
  SDL_Texture *texture_ = nullptr;
  Kotonoha::MediaPlayer bgm_;
  std::string currentBgm_;
  std::string dialogue_;
};
