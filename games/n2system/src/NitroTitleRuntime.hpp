// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/Runtime.hpp>
#include <Kotonoha/core/SDL.hpp>

// Minimal presentation path for NitroSystem v3 PAK titles: shows the authored
// title artwork from the archives using the shared SDL3 engine lifecycle.
// Native .nps script execution is intentionally not claimed here.
class NitroTitleRuntime final : public Kotonoha::Runtime {
public:
  NitroTitleRuntime()
      : Runtime("Kaigen's Ambition", "0.1.0",
                "me.hirameki.kotonoha.nitrops") {}

  SDL_Point viewport() const override { return {800, 600}; }

  void initGameplay(Kotonoha::Engine &engine) override {
    try {
      texture_ = &engine.GetAssets().texture(engine.GetRenderer(),
                                             "cg/title/main_title.png");
    } catch (...) {
      texture_ = nullptr;
    }
  }

  void renderGameplay(Kotonoha::RendererRef renderer, float) override {
    if (texture_)
      SDL_RenderTexture(&renderer, texture_, nullptr, nullptr);
  }

private:
  SDL_Texture *texture_ = nullptr;
};
