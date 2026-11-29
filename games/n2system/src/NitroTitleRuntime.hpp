// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/Runtime.hpp>
#include <Kotonoha/core/SDL.hpp>
#include <NitroPak/NpsScript.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// NitroSystem presentation path: plays the authored NPS command stream from
// the PAK archives through the shared SDL3 engine lifecycle. No retail EXE is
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
    commands_.clear();
    markers_.clear();
    choices_.clear();
    choosing_ = false;
    selected_ = 0;
    index_ = 0;
    waitUntilNs_ = SDL_GetTicksNS();
    try {
      const auto bytes = engine.GetAssets().read("script/minigame_start.nps");
      commands_ = NitroPak::parseNps(
          std::string(bytes.begin(), bytes.end()));
    } catch (...) {
      commands_.clear();
    }
    for (std::size_t i = 0; i < commands_.size(); ++i) {
      const auto &command = commands_[i];
      if (command.tag == "marker") {
        const auto name = command.attributes.find("name");
        if (name != command.attributes.end())
          markers_[name->second] = i + 1;
      }
    }
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS commands=%zu markers=%zu",
                commands_.size(), markers_.size());
    advance();
  }

  void update() override {
    if (!engine_ || index_ >= commands_.size())
      return;
    if (choosing_) {
      // Headless QA hook: auto-select the highlighted option after a short
      // delay. Normal gameplay still requires a real key event.
      if (std::getenv("KOTONOHA_NPS_AUTOSELECT") &&
          SDL_GetTicksNS() >= choiceUntilNs_)
        selectChoice();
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
    const auto href = choices_[selected_].attributes.find("href");
    const auto label = choices_[selected_].attributes.find("text");
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS selected: %s -> %s",
                label == choices_[selected_].attributes.end()
                    ? ""
                    : label->second.c_str(),
                href == choices_[selected_].attributes.end()
                    ? ""
                    : href->second.c_str());
    const std::string destination =
        href == choices_[selected_].attributes.end() ? std::string{}
                                                     : href->second;
    choosing_ = false;
    choices_.clear();
    const auto marker = markers_.find(destination);
    if (marker != markers_.end()) {
      index_ = marker->second;
      SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS jumped to %s",
                  destination.c_str());
    }
    waitUntilNs_ = SDL_GetTicksNS();
  }

  void renderGameplay(Kotonoha::RendererRef renderer, float) override {
    if (texture_)
      SDL_RenderTexture(&renderer, texture_, nullptr, nullptr);
    if (!choosing_)
      return;
    for (std::size_t i = 0; i < choices_.size(); ++i) {
      SDL_FRect box{80.0f, 500.0f + float(i) * 34.0f, 640.0f, 28.0f};
      const bool active = i == selected_;
      SDL_SetRenderDrawColor(&renderer, active ? 90 : 30, active ? 70 : 30,
                             active ? 160 : 60, 220);
      SDL_RenderFillRect(&renderer, &box);
    }
    SDL_SetRenderDrawColor(&renderer, 0, 0, 0, 255);
  }

private:
  void advance() {
    while (engine_ && index_ < commands_.size()) {
      const auto &command = commands_[index_++];
      const auto waitFor = [this](double seconds) {
        constexpr std::uint64_t kNsPerSecond = 1000000000ull;
        const auto capped = std::min(seconds, 2.0);
        waitUntilNs_ = SDL_GetTicksNS() +
                       static_cast<std::uint64_t>(capped * kNsPerSecond);
      };
      if (command.tag == "background" || command.tag == "bg") {
        const auto it = command.attributes.find("src");
        if (it != command.attributes.end())
          texture_ = findBackground(it->second);
        waitFor(0.4);
        return;
      }
      if (command.tag == "clear") {
        texture_ = nullptr;
        waitFor(0.1);
        return;
      }
      // NPS TIME values are frame counts at 60 Hz, not seconds.
      const auto frames = [&](double fallback) {
        const auto it = command.attributes.find("time");
        if (it == command.attributes.end())
          return fallback;
        try {
          return std::stod(it->second) / 60.0;
        } catch (...) {
          return fallback;
        }
      };
      if (command.tag == "wipe" || command.tag == "bgm") {
        waitFor(frames(0.1));
        return;
      }
      if (command.tag == "wait") {
        waitFor(frames(0.2));
        return;
      }
      if (command.tag == "choice") {
        for (std::size_t i = index_ - 1; i < commands_.size() &&
                                        commands_[i].tag == "choice"; ++i) {
          choices_.push_back(commands_[i]);
          ++index_;
        }
        choosing_ = true;
        selected_ = 0;
        choiceUntilNs_ = SDL_GetTicksNS() + 300000000ull;
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS choices=%zu",
                    choices_.size());
        return;
      }
      if (command.tag == "marker")
        continue;
      if (!command.text.empty())
        continue;
    }
  }

  SDL_Texture *findBackground(const std::string &name) const {
    for (const auto &candidate :
         {"cg/title/" + name, "cg/" + name, "cg/bg/" + name}) {
      try {
        return &engine_->GetAssets().texture(engine_->GetRenderer(), candidate);
      } catch (...) {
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
  std::vector<NitroPak::NpsCommand> commands_;
  std::unordered_map<std::string, std::size_t> markers_;
  std::vector<NitroPak::NpsCommand> choices_;
  std::size_t selected_ = 0;
  bool choosing_ = false;
  std::size_t index_ = 0;
  std::uint64_t waitUntilNs_ = 0;
  std::uint64_t choiceUntilNs_ = 0;
  SDL_Texture *texture_ = nullptr;
};
