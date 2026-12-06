#include "Media.hpp"
#include <Kotonoha/media/upscaling/Upscaler.hpp>

namespace ZeroNoTsukaima {

float Picture::Width() const {
  float w = 0;
  if (texture_)
    SDL_GetTextureSize(texture_, &w, nullptr);
  return w;
}

float Picture::Height() const {
  float h = 0;
  if (texture_)
    SDL_GetTextureSize(texture_, nullptr, &h);
  return h;
}

bool Picture::Draw(SDL_Renderer *renderer, const SDL_FRect *src,
                   const SDL_FRect *dst) const {
  return texture_ &&
         Kotonoha::RenderUpscaledTexture(renderer, texture_, src, dst);
}

} // namespace ZeroNoTsukaima
