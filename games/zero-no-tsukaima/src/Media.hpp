#pragma once

#include <Kotonoha/media/PcmPlayer.hpp>

#include <SDL3/SDL.h>

namespace ZeroNoTsukaima {

// A view of an asset-cache texture, used only within the current frame.
class Picture {
public:
  Picture() = default;
  explicit Picture(SDL_Texture &texture) : texture_(&texture) {}

  SDL_Texture *Source() const { return texture_; }
  explicit operator bool() const { return texture_ != nullptr; }
  float Width() const;
  float Height() const;
  bool Draw(SDL_Renderer *renderer, const SDL_FRect *src,
            const SDL_FRect *dst) const;

private:
  SDL_Texture *texture_ = nullptr;
};

using PcmPlayer = Kotonoha::PcmPlayer;

} // namespace ZeroNoTsukaima
