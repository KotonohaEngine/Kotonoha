// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/Runtime.hpp>
#include <Kotonoha/core/SDL.hpp>
#include <NitroPak/NpsScript.hpp>

#include <algorithm>
#include <cstdint>
#include <string>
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
    index_ = 0;
    waitUntilNs_ = SDL_GetTicksNS();
    try {
      const auto bytes = engine.GetAssets().read("script/minigame_start.nps");
      commands_ = NitroPak::parseNps(
          std::string(bytes.begin(), bytes.end()));
    } catch (...) {
      commands_.clear();
    }
    SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "NPS commands=%zu",
                commands_.size());
    advance();
  }

  void update() override {
    if (!engine_ || index_ >= commands_.size())
      return;
    if (SDL_GetTicksNS() >= waitUntilNs_)
      advance();
  }

  void renderGameplay(Kotonoha::RendererRef renderer, float) override {
    if (texture_)
      SDL_RenderTexture(&renderer, texture_, nullptr, nullptr);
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
        const auto text = command.attributes.find("text");
        if (text != command.attributes.end())
          SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                      "NPS choice: %s", text->second.c_str());
        waitFor(0.5);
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
  std::size_t index_ = 0;
  std::uint64_t waitUntilNs_ = 0;
  SDL_Texture *texture_ = nullptr;
};
