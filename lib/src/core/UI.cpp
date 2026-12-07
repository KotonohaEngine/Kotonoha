#include <Kotonoha/Filesystem/StoragePaths.hpp>
#include <Kotonoha/core/UI.hpp>
#include <Kotonoha/events/ControllerEvent.hpp>
#include <Kotonoha/localization/Translation.hpp>
#include <Kotonoha/media/upscaling/Upscaler.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <utility>

namespace Kotonoha {

namespace {
std::atomic<std::uint64_t> nextUiInstance{1};
}

std::size_t utf8Prefix(const std::string &text, std::size_t characters) {
  std::size_t i = 0;
  while (i < text.size() && characters > 0) {
    ++i;
    while (i < text.size() &&
           (static_cast<unsigned char>(text[i]) & 0xc0) == 0x80)
      ++i;
    --characters;
  }
  return i;
}

void eraseLastCharacter(std::string &text) {
  if (text.empty())
    return;
  std::size_t i = text.size() - 1;
  while (i > 0 && (static_cast<unsigned char>(text[i]) & 0xc0) == 0x80)
    --i;
  text.erase(i);
}

UI::UI(const std::string &fontPath)
    : instanceId_(nextUiInstance.fetch_add(1, std::memory_order_relaxed)) {
  try {
    fontData = FileResolver::loadFontMemory(fontPath);
    if (fontData.empty()) {
      fontData = FileResolver::loadFontMemory("");
    }
    if (!fontData.empty()) {
      Kotonoha::IOStreamPtr io{
          SDL_IOFromConstMem(fontData.data(), fontData.size())};
      if (io) {
        font.reset(TTF_OpenFontIO(io.release(), true, 24));
      }
    }
  } catch (const std::exception &error) {
    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "UI font memory load error: %s",
                error.what());
  }
  if (!font) {
    throw std::runtime_error(std::string("Cannot open font via memory: ") +
                             SDL_GetError());
  }
}

UI::UI(std::vector<uint8_t> bytes)
    : fontData(std::move(bytes)),
      instanceId_(nextUiInstance.fetch_add(1, std::memory_order_relaxed)) {
  if (fontData.empty())
    throw std::invalid_argument("UI font data cannot be empty");
  IOStreamPtr stream(SDL_IOFromConstMem(fontData.data(), fontData.size()));
  if (stream)
    font.reset(TTF_OpenFontIO(stream.release(), true, 24));
  if (!font)
    throw std::runtime_error(std::string("Cannot load game UI font: ") +
                             SDL_GetError());
}

UI::~UI() { releaseRendererResources(); }

void UI::releaseRendererResources() {
  // Destroy glyph text before the corresponding fonts and atlas.
  cache.clear();
  cacheOrder.clear();
  rasterFonts.clear();
  textEngine.reset();
  textRenderer = nullptr;
}

void UI::setPixelDensity(float value) {
  if (!std::isfinite(value) || value <= 0)
    throw std::invalid_argument("UI pixel density must be positive and finite");
  if (density == value)
    return;
  if (!TTF_SetFontSize(font.get(), 24 * value))
    throw std::runtime_error(SDL_GetError());
  density = value;
}

SDL_FPoint UI::viewSize(RendererRef renderer) {
  int w = 0, h = 0;
  SDL_RendererLogicalPresentation presentation;
  if (!SDL_GetRenderLogicalPresentation(&renderer, &w, &h, &presentation))
    throw std::runtime_error(SDL_GetError());
  if (presentation == SDL_LOGICAL_PRESENTATION_DISABLED &&
      !SDL_GetRenderOutputSize(&renderer, &w, &h))
    throw std::runtime_error(SDL_GetError());
  return {static_cast<float>(w), static_cast<float>(h)};
}

float UI::rasterDensity(RendererRef renderer) {
  float x = 1, y = 1;
  SDL_GetRenderScale(&renderer, &x, &y);
  int w = 0, h = 0;
  SDL_RendererLogicalPresentation mode;
  SDL_GetRenderLogicalPresentation(&renderer, &w, &h, &mode);
  if (mode != SDL_LOGICAL_PRESENTATION_DISABLED && w > 0 && h > 0) {
    SDL_FRect area{};
    if (SDL_GetRenderLogicalPresentationRect(&renderer, &area)) {
      x *= area.w / w;
      y *= area.h / h;
    }
  }
  return std::max(1.0f, std::max(std::abs(x), std::abs(y)));
}

float UI::text(RendererRef renderer, const std::string &value, float x, float y,
               float wrap, SDL_Color color) {
  return textSized(renderer, value, x, y, wrap, 24, color);
}
float UI::textSized(RendererRef renderer, const std::string &original, float x,
                    float y, float wrap, float fontSize, SDL_Color color) {
  const auto value = translation ? translation->text(-1, original) : original;
  if (value.empty())
    return 0;
  const float raster = rasterDensity(renderer);
  const int pixels = std::max(1, static_cast<int>(std::ceil(wrap * raster)));
  const std::string key = std::to_string(fontSize) + ":" +
                          std::to_string(raster) + ":" +
                          std::to_string(pixels) + ":" + value;

  // SDL_ttf draws atlas glyphs through the SDL renderer. OpenGL/OpenGL ES
  // renderers therefore compose text on the GPU; other backends remain native.
  if (textRenderer != &renderer) {
    releaseRendererResources();
    textRenderer = &renderer;
    textEngine.reset(TTF_CreateRendererTextEngine(textRenderer));
    if (!textEngine)
      SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                  "SDL_ttf glyph atlas unavailable (%s); using surfaces",
                  SDL_GetError());
  }

  auto found = cache.find(key);
  if (found != cache.end()) {
    // Promote to the back so this is a real LRU, not a FIFO.
    cacheOrder.erase(std::remove(cacheOrder.begin(), cacheOrder.end(), key),
                     cacheOrder.end());
    cacheOrder.push_back(key);
  } else {
    // Evict just the oldest shaped line instead of wiping every TTF_Text in
    // the atlas (which produced a large frame-time spike at the 512 limit).
    if (cache.size() >= 512 && !cacheOrder.empty()) {
      const std::string oldest = std::move(cacheOrder.front());
      cacheOrder.pop_front();
      cache.erase(oldest);
    }
    CachedText entry;
    if (textEngine) {
      // Dedicated fonts per size avoid invalidating every atlas glyph on
      // TTF_SetFontSize; cache the font as well as the shaped TTF_Text.
      const std::string sizeKey = std::to_string(fontSize * raster);
      auto sized = rasterFonts.find(sizeKey);
      if (sized == rasterFonts.end()) {
        if (rasterFonts.size() >= 64) {
          cache.clear(); // Text objects must die before their fonts.
          cacheOrder.clear();
          rasterFonts.clear();
          sized = rasterFonts.end();
        }
        IOStreamPtr io(SDL_IOFromConstMem(fontData.data(), fontData.size()));
        if (io) {
          FontPtr created(
              TTF_OpenFontIO(io.release(), true, fontSize * raster));
          if (created)
            sized = rasterFonts.emplace(sizeKey, std::move(created)).first;
        }
      }
      if (sized != rasterFonts.end()) {
        entry.glyphText.reset(TTF_CreateText(textEngine.get(),
                                             sized->second.get(), value.c_str(),
                                             value.size()));
        int width = 0, height = 0;
        if (entry.glyphText &&
            TTF_SetTextWrapWidth(entry.glyphText.get(), pixels) &&
            TTF_GetTextSize(entry.glyphText.get(), &width, &height)) {
          entry.width = static_cast<float>(width) / raster;
          entry.height = static_cast<float>(height) / raster;
        } else {
          entry.glyphText.reset();
        }
      }
    }
    if (!entry.glyphText) {
      // Compatibility fallback: rasterize the whole phrase once.
      const auto oldSize = TTF_GetFontSize(font.get());
      const float targetSize = fontSize * raster;
      const bool sizeChanged = std::abs(targetSize - oldSize) > 0.01f;
      struct RestoreSize {
        TTF_Font *font;
        float size;
        bool restore;
        ~RestoreSize() {
          if (restore)
            TTF_SetFontSize(font, size);
        }
      } restore{font.get(), oldSize, sizeChanged};
      if (sizeChanged && !TTF_SetFontSize(font.get(), targetSize))
        throw std::runtime_error(SDL_GetError());
      SurfacePtr surface{TTF_RenderText_Blended_Wrapped(
          font.get(), value.c_str(), value.size(), {255, 255, 255, 255},
          pixels)};
      if (!surface || !MarkTTFTextRaster(*surface))
        throw std::runtime_error(SDL_GetError());
      entry.texture.reset(
          SDL_CreateTextureFromSurface(&renderer, surface.get()));
      if (!entry.texture || !MarkTTFTextRaster(*entry.texture))
        throw std::runtime_error(SDL_GetError());
      entry.width = static_cast<float>(surface->w) / raster;
      entry.height = static_cast<float>(surface->h) / raster;
    }
    found = cache.emplace(key, std::move(entry)).first;
    cacheOrder.push_back(key);
  }

  auto &entry = found->second;
  if (entry.glyphText) {
    if (entry.tint.r != color.r || entry.tint.g != color.g ||
        entry.tint.b != color.b || entry.tint.a != color.a) {
      if (!TTF_SetTextColor(entry.glyphText.get(), color.r, color.g, color.b,
                            color.a))
        throw std::runtime_error(SDL_GetError());
      entry.tint = color;
    }
    if (std::abs(raster - 1.0f) < 1e-4f) {
      if (!TTF_DrawRendererText(entry.glyphText.get(), x, y))
        throw std::runtime_error(SDL_GetError());
    } else {
      // SDL3 scales both the active viewport and clip rect by the render scale.
      // Scale them by `raster` alongside dividing render scale by `raster` so
      // HiDPI atlas glyphs render at 1:1 physical pixels without shifting or
      // clipping text inside FrameScope or clipped components (e.g. VNTextBox).
      float scaleX = 1.0f, scaleY = 1.0f;
      if (!SDL_GetRenderScale(&renderer, &scaleX, &scaleY))
        throw std::runtime_error(SDL_GetError());
      const bool viewportSet = SDL_RenderViewportSet(&renderer);
      const bool clipEnabled = SDL_RenderClipEnabled(&renderer);
      SDL_Rect viewport{}, clip{};
      if (viewportSet && !SDL_GetRenderViewport(&renderer, &viewport))
        throw std::runtime_error(SDL_GetError());
      if (clipEnabled && !SDL_GetRenderClipRect(&renderer, &clip))
        throw std::runtime_error(SDL_GetError());

      struct RestoreRenderState {
        SDL_Renderer *r;
        float sx, sy;
        bool hadViewport, hadClip;
        SDL_Rect vp, cl;
        bool &restored;
        ~RestoreRenderState() {
          if (!SDL_SetRenderScale(r, sx, sy))
            restored = false;
          if (hadViewport && !SDL_SetRenderViewport(r, &vp))
            restored = false;
          if (hadClip && !SDL_SetRenderClipRect(r, &cl))
            restored = false;
        }
      };

      bool drawn = false;
      bool restored = true;
      {
        RestoreRenderState guard{&renderer,   scaleX,   scaleY, viewportSet,
                                 clipEnabled, viewport, clip,   restored};
        float drawX = x * raster;
        float drawY = y * raster;
        if (!SDL_SetRenderScale(&renderer, scaleX / raster, scaleY / raster))
          throw std::runtime_error(SDL_GetError());
        if (viewportSet) {
          const SDL_Rect scaledViewport{
              static_cast<int>(std::lround(viewport.x * raster)),
              static_cast<int>(std::lround(viewport.y * raster)),
              static_cast<int>(std::ceil(viewport.w * raster)),
              static_cast<int>(std::ceil(viewport.h * raster))};
          drawX += viewport.x * raster - static_cast<float>(scaledViewport.x);
          drawY += viewport.y * raster - static_cast<float>(scaledViewport.y);
          if (!SDL_SetRenderViewport(&renderer, &scaledViewport))
            throw std::runtime_error(SDL_GetError());
        }
        if (clipEnabled) {
          const int clipX = static_cast<int>(std::floor(clip.x * raster));
          const int clipY = static_cast<int>(std::floor(clip.y * raster));
          const int clipRight =
              static_cast<int>(std::ceil((clip.x + clip.w) * raster));
          const int clipBottom =
              static_cast<int>(std::ceil((clip.y + clip.h) * raster));
          const SDL_Rect scaledClip{clipX, clipY,
                                    std::max(0, clipRight - clipX),
                                    std::max(0, clipBottom - clipY)};
          if (!SDL_SetRenderClipRect(&renderer, &scaledClip))
            throw std::runtime_error(SDL_GetError());
        }
        drawn = TTF_DrawRendererText(entry.glyphText.get(), drawX, drawY);
      }
      if (!drawn || !restored)
        throw std::runtime_error(SDL_GetError());
    }
  } else {
    SDL_SetTextureColorMod(entry.texture.get(), color.r, color.g, color.b);
    SDL_SetTextureAlphaMod(entry.texture.get(), color.a);
    const SDL_FRect destination{x, y, entry.width, entry.height};
    if (!SDL_RenderTexture(&renderer, entry.texture.get(), nullptr,
                           &destination))
      throw std::runtime_error(SDL_GetError());
  }
  return entry.height;
}

float UI::textHeight(RendererRef renderer, const std::string &original,
                     float wrap) {
  // Measure text on the CPU. Rendering it off-screen created GPU textures for
  // every historical dialogue line and caused cache churn while scrolling.
  const auto value = translation ? translation->text(-1, original) : original;
  if (value.empty())
    return 0.0f;
  const float raster = rasterDensity(renderer);
  const int pixels = std::max(1, static_cast<int>(std::ceil(wrap * raster)));
  const float oldSize = TTF_GetFontSize(font.get());
  const float targetSize = 24.0f * raster;
  const bool sizeChanged = std::abs(targetSize - oldSize) > 0.01f;
  struct RestoreSize {
    TTF_Font *font;
    float size;
    bool restore;
    ~RestoreSize() {
      if (restore)
        TTF_SetFontSize(font, size);
    }
  } restore{font.get(), oldSize, sizeChanged};
  if (sizeChanged && !TTF_SetFontSize(font.get(), targetSize))
    throw std::runtime_error(SDL_GetError());
  int width = 0, height = 0;
  if (!TTF_GetStringSizeWrapped(font.get(), value.c_str(), value.size(), pixels,
                                &width, &height))
    throw std::runtime_error(SDL_GetError());
  return static_cast<float>(height) / raster;
}

SDL_FPoint UI::textSize(const std::string &value, float width) const {
  return measureSized(value, width, 24);
}
float UI::textWidth(const std::string &original, float fontSize) const {
  const auto value = translation ? translation->text(-1, original) : original;
  if (value.empty())
    return 0.0f;
  const float oldSize = TTF_GetFontSize(font.get());
  const float targetSize = fontSize * density;
  const bool sizeChanged = std::abs(targetSize - oldSize) > 0.01f;
  struct RestoreSize {
    TTF_Font *font;
    float size;
    bool restore;
    ~RestoreSize() {
      if (restore)
        TTF_SetFontSize(font, size);
    }
  } restore{font.get(), oldSize, sizeChanged};
  if (sizeChanged && !TTF_SetFontSize(font.get(), targetSize))
    throw std::runtime_error(SDL_GetError());
  int width = 0, height = 0;
  if (!TTF_GetStringSize(font.get(), value.c_str(), value.size(), &width,
                         &height))
    throw std::runtime_error(SDL_GetError());
  return static_cast<float>(width) / density;
}

SDL_FPoint UI::measureSized(const std::string &original, float width,
                            float fontSize) const {
  const auto value = translation ? translation->text(-1, original) : original;
  const float oldSize = TTF_GetFontSize(font.get());
  const float targetSize = fontSize * density;
  const bool sizeChanged = std::abs(targetSize - oldSize) > 0.01f;
  struct RestoreSize {
    TTF_Font *font;
    float size;
    bool restore;
    ~RestoreSize() {
      if (restore)
        TTF_SetFontSize(font, size);
    }
  } restore{font.get(), oldSize, sizeChanged};
  if (sizeChanged && !TTF_SetFontSize(font.get(), targetSize))
    throw std::runtime_error(SDL_GetError());
  if (value.empty())
    return {0, 0};
  int w = 0, h = 0;
  if (!TTF_GetStringSizeWrapped(
          font.get(), value.c_str(), value.size(),
          std::max(1, static_cast<int>(std::ceil(width * density))), &w, &h))
    throw std::runtime_error(SDL_GetError());
  return {w / density, h / density};
}

void UI::panel(RendererRef renderer, SDL_FRect rect, SDL_Color color) {
  SDL_SetRenderDrawBlendMode(&renderer, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(&renderer, color.r, color.g, color.b, color.a);
  SDL_RenderFillRect(&renderer, &rect);
}

void UI::backdrop(RendererRef renderer, SDL_Color color) {
  float scaleX = 1, scaleY = 1;
  SDL_Rect viewport{}, clip{};
  const bool viewportSet = SDL_RenderViewportSet(&renderer);
  const bool clipEnabled = SDL_RenderClipEnabled(&renderer);
  SDL_GetRenderScale(&renderer, &scaleX, &scaleY);
  SDL_GetRenderViewport(&renderer, &viewport);
  SDL_GetRenderClipRect(&renderer, &clip);

  SDL_SetRenderClipRect(&renderer, nullptr);
  SDL_SetRenderViewport(&renderer, nullptr);
  SDL_SetRenderScale(&renderer, 1, 1);
  SDL_SetRenderDrawBlendMode(&renderer, SDL_BLENDMODE_BLEND);
  SDL_SetRenderDrawColor(&renderer, color.r, color.g, color.b, color.a);
  SDL_RenderFillRect(&renderer, nullptr);

  SDL_SetRenderScale(&renderer, scaleX, scaleY);
  SDL_SetRenderViewport(&renderer, viewportSet ? &viewport : nullptr);
  SDL_SetRenderClipRect(&renderer, clipEnabled ? &clip : nullptr);
}

void UI::button(RendererRef renderer, SDL_FRect rect, const std::string &label,
                bool selected) {
  panel(renderer, rect,
        selected ? SDL_Color{65, 75, 110, 255} : SDL_Color{36, 41, 60, 250});
  text(renderer, label, rect.x + 12, rect.y + 9, rect.w - 24);
}

SDL_FRect UI::centered(float w, float h) {
  return {(width - w) / 2, (height - h) / 2, w, h};
}

UI::Frame UI::fit(SDL_FPoint content, SDL_Point viewport) {
  const float scale = std::min(viewport.x / content.x, viewport.y / content.y);
  return {scale, (viewport.x - content.x * scale) / 2,
          (viewport.y - content.y * scale) / 2, content.x, content.y};
}

SDL_Event UI::toFrame(const SDL_Event &event, Frame frame) {
  if (frame.identity())
    return event;
  SDL_Event out = event;
  const auto map = [&](float &x, float &y) {
    x = (x - frame.x) / frame.scale;
    y = (y - frame.y) / frame.scale;
  };
  switch (event.type) {
  case SDL_EVENT_MOUSE_MOTION:
    map(out.motion.x, out.motion.y);
    out.motion.xrel /= frame.scale;
    out.motion.yrel /= frame.scale;
    break;
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_UP:
    map(out.button.x, out.button.y);
    break;
  case SDL_EVENT_MOUSE_WHEEL:
    map(out.wheel.mouse_x, out.wheel.mouse_y);
    break;
  case SDL_EVENT_FINGER_DOWN:
  case SDL_EVENT_FINGER_UP:
  case SDL_EVENT_FINGER_MOTION:
  case SDL_EVENT_FINGER_CANCELED: {
    // Finger positions are normalized to the containing viewport. Preserve
    // that convention when converting into a fitted component frame.
    const float viewportW = frame.width * frame.scale + 2 * frame.x;
    const float viewportH = frame.height * frame.scale + 2 * frame.y;
    if (frame.width <= 0 || frame.height <= 0 || frame.scale <= 0)
      break;
    float x = out.tfinger.x * viewportW;
    float y = out.tfinger.y * viewportH;
    map(x, y);
    out.tfinger.x = x / frame.width;
    out.tfinger.y = y / frame.height;
    out.tfinger.dx *= viewportW / (frame.scale * frame.width);
    out.tfinger.dy *= viewportH / (frame.scale * frame.height);
    break;
  }
  default:
    break;
  }
  return out;
}

// The viewport is expressed in scaled units: pixel = viewport * scale.
UI::FrameScope::FrameScope(RendererRef target, Frame frame) {
  if (frame.identity())
    return;
  renderer = &target;
  SDL_SetRenderScale(renderer, frame.scale, frame.scale);
  const SDL_Rect view{static_cast<int>(frame.x / frame.scale + 0.5f),
                      static_cast<int>(frame.y / frame.scale + 0.5f),
                      static_cast<int>(frame.width + 0.5f),
                      static_cast<int>(frame.height + 0.5f)};
  SDL_SetRenderViewport(renderer, &view);
}

UI::FrameScope::~FrameScope() {
  if (!renderer)
    return;
  SDL_SetRenderClipRect(renderer, nullptr);
  SDL_SetRenderViewport(renderer, nullptr);
  SDL_SetRenderScale(renderer, 1, 1);
}

bool UI::clicked(EventRef event, SDL_FRect rect) {
  if (event.type != SDL_EVENT_MOUSE_BUTTON_DOWN &&
      event.type != SDL_EVENT_MOUSE_BUTTON_UP)
    return false;
  const auto activation = event.button.which == SDL_TOUCH_MOUSEID
                              ? SDL_EVENT_MOUSE_BUTTON_UP
                              : SDL_EVENT_MOUSE_BUTTON_DOWN;
  if (event.type != activation || event.button.button != SDL_BUTTON_LEFT)
    return false;
  const SDL_FPoint point{event.button.x, event.button.y};
  return SDL_PointInRectFloat(&point, &rect);
}

namespace {

// An element is active when it is visible and either no modal element exists
// or it lives inside the topmost modal subtree.
bool ActiveElement(const std::vector<UI::Element> &elements, size_t index) {
  if (index >= elements.size() || !elements[index].visible)
    return false;
  size_t modal = elements.size();
  for (size_t i = 0; i < elements.size(); ++i)
    if (elements[i].modal && elements[i].visible)
      modal = i;
  if (modal == elements.size())
    return true;
  if (index == modal)
    return true;
  UI::ElementId parent = elements[index].parent;
  while (parent != 0) {
    if (parent == elements[modal].id)
      return true;
    size_t found = elements.size();
    for (size_t i = 0; i < elements.size(); ++i)
      if (elements[i].id == parent) {
        found = i;
        break;
      }
    if (found == elements.size())
      return false;
    parent = elements[found].parent;
  }
  return false;
}

} // namespace

UI::ElementId UI::elementId(const std::string &path) {
  // FNV-1a keeps ids stable across runs and platforms.
  std::uint64_t hash = UINT64_C(1469598103934665603);
  for (unsigned char byte : path) {
    hash ^= byte;
    hash *= UINT64_C(1099511628211);
  }
  return hash == 0 ? 1 : hash;
}

void UI::beginElements() {
  elements_.clear();
  elementStack_.clear();
  pathCounts_.clear();
  elementsBegan_ = true;
}

void UI::endElements() {
  elementsBegan_ = false;
  // Activations are one-shot: a widget that was never declared again must
  // not fire on a later frame. The pressed element survives: touch activates
  // on the release, which arrives in a later event loop iteration.
  pendingActivations_.clear();
}

void UI::clearElements() {
  elements_.clear();
  elementStack_.clear();
  pathCounts_.clear();
  pendingActivations_.clear();
  focusedElement_ = hoveredElement_ = pressedElement_ = 0;
  elementsBegan_ = false;
}

UI::Interaction UI::element(SDL_FRect rect) {
  return element(rect, ElementOptions{});
}

UI::Interaction UI::element(SDL_FRect rect, ElementOptions options) {
  if (!elementsBegan_)
    beginElements();
  Element entry;
  entry.parent = elementStack_.empty() ? 0 : elementStack_.back();
  const Element *parent = findElement(entry.parent);
  const std::string parentPath = parent ? parent->path : std::string();
  const std::string key = options.key.empty() ? "element" : options.key;
  const int ordinal = ++pathCounts_[parentPath + '\x1f' + key];
  entry.path = parentPath + '/' + key;
  if (ordinal > 1)
    entry.path += "#" + std::to_string(ordinal);
  entry.id = elementId(entry.path);
  entry.rect = rect;
  entry.label = std::move(options.label);
  entry.focusable = options.focusable;
  entry.enabled = options.enabled;
  entry.visible = options.visible;
  entry.modal = options.modal;
  entry.space = options.space;
  elements_.push_back(std::move(entry));
  const size_t index = elements_.size() - 1;

  if (options.autofocus && elements_[index].focusable &&
      elements_[index].enabled && ActiveElement(elements_, index))
    focusedElement_ = elements_[index].id;

  Interaction result;
  result.id = elements_[index].id;
  result.hovered = result.id == hoveredElement_;
  result.focused = result.id == focusedElement_;
  result.pressed = result.id == pressedElement_;
  result.activated = consumeActivation(result.id);
  return result;
}

UI::Interaction UI::buttonElement(RendererRef renderer, SDL_FRect rect,
                                  const std::string &label, bool selected) {
  return buttonElement(renderer, rect, label, selected, ElementOptions{});
}

UI::Interaction UI::buttonElement(RendererRef renderer, SDL_FRect rect,
                                  const std::string &label, bool selected,
                                  ElementOptions options) {
  options.focusable = true;
  const Interaction interaction = element(rect, std::move(options));
  const SDL_Color fill = selected ? SDL_Color{65, 75, 110, 255}
                        : interaction.hovered
                            ? SDL_Color{50, 57, 82, 255}
                            : SDL_Color{36, 41, 60, 250};
  panel(renderer, rect, fill);
  text(renderer, label, rect.x + 12, rect.y + 9, rect.w - 24);
  return interaction;
}

bool UI::consumeActivation(ElementId id) {
  if (id == 0)
    return false;
  const auto found = std::find(pendingActivations_.begin(),
                               pendingActivations_.end(), id);
  if (found == pendingActivations_.end())
    return false;
  pendingActivations_.erase(found);
  return true;
}

const UI::Element *UI::findElement(ElementId id) const {
  if (id == 0)
    return nullptr;
  for (const auto &entry : elements_)
    if (entry.id == id)
      return &entry;
  return nullptr;
}

void UI::focusElement(ElementId id) {
  if (id == 0 || findElement(id) != nullptr)
    focusedElement_ = id;
}

void UI::removeElement(ElementId id) {
  if (id == 0)
    return;
  std::vector<ElementId> removed{id};
  for (const auto &entry : elements_) {
    ElementId parent = entry.parent;
    while (parent != 0) {
      if (std::find(removed.begin(), removed.end(), parent) != removed.end()) {
        removed.push_back(entry.id);
        break;
      }
      const Element *found = findElement(parent);
      if (found == nullptr)
        break;
      parent = found->parent;
    }
  }
  elements_.erase(
      std::remove_if(elements_.begin(), elements_.end(),
                     [&](const Element &entry) {
                       return std::find(removed.begin(), removed.end(),
                                        entry.id) != removed.end();
                     }),
      elements_.end());
  const auto drop = [&](ElementId &value) {
    if (std::find(removed.begin(), removed.end(), value) != removed.end())
      value = 0;
  };
  drop(focusedElement_);
  drop(hoveredElement_);
  drop(pressedElement_);
}

bool UI::routeEvent(EventRef rawEvent, int space, SDL_Point viewport) {
  const SDL_Event event = MapControllerEvent(rawEvent);
  const auto activeFocusable = [&]() {
    std::vector<ElementId> result;
    for (size_t i = 0; i < elements_.size(); ++i) {
      const auto &entry = elements_[i];
      if (entry.focusable && entry.enabled && entry.space == space &&
          ActiveElement(elements_, i))
        result.push_back(entry.id);
    }
    return result;
  };
  const auto hitTest = [&](float x, float y) {
    const SDL_FPoint point{x, y};
    for (size_t i = elements_.size(); i-- > 0;) {
      const auto &entry = elements_[i];
      if (entry.focusable && entry.enabled && entry.space == space &&
          ActiveElement(elements_, i) &&
          SDL_PointInRectFloat(&point, &entry.rect))
        return entry.id;
    }
    return ElementId{0};
  };
  const auto touchPoint = [&](const SDL_TouchFingerEvent &finger,
                              float &x, float &y) {
    SDL_Point size = viewport;
    if (size.x <= 0 || size.y <= 0) {
      if (SDL_Window *window = SDL_GetWindowFromID(finger.windowID))
        SDL_GetWindowSize(window, &size.x, &size.y);
    }
    if (size.x <= 0 || size.y <= 0)
      return false;
    x = finger.x * static_cast<float>(size.x);
    y = finger.y * static_cast<float>(size.y);
    return true;
  };
  const auto moveFocus = [&](int delta) {
    const auto focusable = activeFocusable();
    if (focusable.empty())
      return false;
    auto current = std::find(focusable.begin(), focusable.end(),
                             focusedElement_);
    int index = current == focusable.end()
                    ? (delta < 0 ? static_cast<int>(focusable.size()) - 1 : 0)
                    : static_cast<int>(current - focusable.begin()) + delta;
    const int count = static_cast<int>(focusable.size());
    index = ((index % count) + count) % count;
    focusedElement_ = focusable[static_cast<size_t>(index)];
    return true;
  };

  switch (event.type) {
  case SDL_EVENT_MOUSE_MOTION:
    if (event.motion.which == SDL_TOUCH_MOUSEID)
      return false;
    hoveredElement_ = hitTest(event.motion.x, event.motion.y);
    return hoveredElement_ != 0;
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_UP: {
    if (event.button.button != SDL_BUTTON_LEFT)
      return false;
    const ElementId hit = hitTest(event.button.x, event.button.y);
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
      if (hit == 0)
        return false;
      focusedElement_ = hit;
      if (event.button.which == SDL_TOUCH_MOUSEID) {
        pressedElement_ = hit;
      } else {
        pendingActivations_.push_back(hit);
        pressedElement_ = 0;
      }
      return true;
    }
    if (pressedElement_ != 0 && hit == pressedElement_) {
      pendingActivations_.push_back(pressedElement_);
      pressedElement_ = 0;
      return true;
    }
    pressedElement_ = 0;
    return false;
  }
  case SDL_EVENT_FINGER_DOWN:
  case SDL_EVENT_FINGER_MOTION:
  case SDL_EVENT_FINGER_UP:
  case SDL_EVENT_FINGER_CANCELED: {
    const auto &finger = event.tfinger;
    const bool down = event.type == SDL_EVENT_FINGER_DOWN;
    const auto contact = std::make_pair(finger.touchID, finger.fingerID);
    const bool matching =
        touchActive_ && activeTouch_ == finger.touchID &&
        activeFinger_ == finger.fingerID;
    if (down) {
      if (!touchContacts_.insert(contact).second)
        return false;
      if (touchCanceled_ || touchContacts_.size() > 1) {
        // A second contact cancels the tap rather than activating a control
        // after a pinch or a multi-finger gesture. Keep blocking until every
        // contact from that gesture has ended.
        touchCanceled_ = true;
        pressedElement_ = 0;
        return true;
      }
      float x = 0, y = 0;
      if (!touchPoint(finger, x, y)) {
        touchContacts_.erase(contact);
        return false;
      }
      activeTouch_ = finger.touchID;
      activeFinger_ = finger.fingerID;
      touchActive_ = true;
      pressedElement_ = hitTest(x, y);
      touchCanceled_ = pressedElement_ == 0;
      if (pressedElement_ != 0)
        focusedElement_ = pressedElement_;
      return pressedElement_ != 0;
    }
    if (event.type == SDL_EVENT_FINGER_CANCELED) {
      if (touchContacts_.erase(contact) == 0)
        return false;
      if (touchCanceled_) {
        if (touchContacts_.empty()) {
          pressedElement_ = 0;
          activeTouch_ = 0;
          activeFinger_ = 0;
          touchActive_ = false;
          touchCanceled_ = false;
        }
        return true;
      }
      if (!matching)
        return true;
      pressedElement_ = 0;
      activeTouch_ = 0;
      activeFinger_ = 0;
      touchActive_ = false;
      touchCanceled_ = false;
      return true;
    }
    if (!touchContacts_.count(contact))
      return false;
    if (touchCanceled_) {
      if (event.type == SDL_EVENT_FINGER_UP) {
        touchContacts_.erase(contact);
        if (touchContacts_.empty()) {
          pressedElement_ = 0;
          activeTouch_ = 0;
          activeFinger_ = 0;
          touchActive_ = false;
          touchCanceled_ = false;
        }
      }
      return true;
    }
    if (!matching)
      return false;
    if (event.type == SDL_EVENT_FINGER_MOTION) {
      float x = 0, y = 0;
      if (!touchPoint(finger, x, y))
        return false;
      hoveredElement_ = hitTest(x, y);
      if (pressedElement_ != 0 && hoveredElement_ != pressedElement_) {
        pressedElement_ = 0;
        touchCanceled_ = true;
      }
      return true;
    }
    float x = 0, y = 0;
    const ElementId hit =
        touchPoint(finger, x, y) ? hitTest(x, y) : ElementId{0};
    const bool activate =
        !touchCanceled_ && pressedElement_ != 0 && hit == pressedElement_;
    touchContacts_.erase(contact);
    if (activate)
      pendingActivations_.push_back(pressedElement_);
    pressedElement_ = 0;
    activeTouch_ = 0;
    activeFinger_ = 0;
    touchContacts_.clear();
    touchActive_ = false;
    touchCanceled_ = false;
    return activate || hit != 0;
  }
  case SDL_EVENT_WINDOW_FOCUS_LOST:
    pressedElement_ = 0;
    activeTouch_ = 0;
    activeFinger_ = 0;
    touchContacts_.clear();
    touchActive_ = false;
    touchCanceled_ = false;
    return false;
  case SDL_EVENT_KEY_DOWN: {
    if (event.key.repeat)
      return false;
    const auto focusable = activeFocusable();
    if (focusable.empty())
      return false;
    switch (event.key.key) {
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
      if (focusedElement_ == 0)
        return false;
      pendingActivations_.push_back(focusedElement_);
      return true;
    case SDLK_TAB:
      return moveFocus((event.key.mod & SDL_KMOD_SHIFT) ? -1 : 1);
    case SDLK_DOWN:
    case SDLK_RIGHT:
    case SDLK_PAGEDOWN:
      return moveFocus(1);
    case SDLK_UP:
    case SDLK_LEFT:
    case SDLK_PAGEUP:
      return moveFocus(-1);
    case SDLK_HOME:
      focusedElement_ = focusable.front();
      return true;
    case SDLK_END:
      focusedElement_ = focusable.back();
      return true;
    default:
      return false;
    }
  }
  default:
    return false;
  }
}

UI::ElementScope::ElementScope(UI &owner, const std::string &key,
                               SDL_FRect rect)
    : ElementScope(owner, key, rect, ElementOptions{}) {}

UI::ElementScope::ElementScope(UI &owner, const std::string &key,
                               SDL_FRect rect, ElementOptions options)
    : owner_(&owner) {
  options.key = key;
  // Containers group their children; the interactive leaves are focusable.
  options.focusable = false;
  id_ = owner.element(rect, std::move(options)).id;
  owner.elementStack_.push_back(id_);
}

UI::ElementScope::~ElementScope() {
  if (!owner_ || owner_->elementStack_.empty() ||
      owner_->elementStack_.back() != id_)
    return;
  owner_->elementStack_.pop_back();
}

UI::ElementScope::ElementScope(ElementScope &&other) noexcept
    : owner_(other.owner_), id_(other.id_) {
  other.owner_ = nullptr;
  other.id_ = 0;
}

} // namespace Kotonoha
