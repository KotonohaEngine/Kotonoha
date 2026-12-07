#pragma once

#include <Kotonoha/core/SDL.hpp>
#include <SDL3_ttf/SDL_ttf.h>
#include <cstdint>
#include <deque>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace Kotonoha {

class Translation;

std::size_t utf8Prefix(const std::string &text, std::size_t characters);
void eraseLastCharacter(std::string &text);

class UI {
  struct CachedText {
    TextPtr glyphText;
    TexturePtr texture; // Surface fallback for unsupported renderers.
    SDL_Color tint{255, 255, 255, 255};
    float width = 0, height = 0;
  };
  TTFSession ttfSession;
  std::vector<uint8_t> fontData;
  FontPtr font;
  std::unordered_map<std::string, CachedText> cache;
  // Insertion order for bounded eviction; a full cache.clear() made every
  // visible line re-shape at once when the 512-entry limit was reached.
  std::deque<std::string> cacheOrder;
  // Resizing a font invalidates all TTF_Text objects using that font.
  std::unordered_map<std::string, FontPtr> rasterFonts;
  RendererTextEnginePtr textEngine;
  SDL_Renderer *textRenderer = nullptr; // Non-owning; renderer outlives UI.
  float density = 1;
  Translation *translation = nullptr;
  std::uint64_t instanceId_ = 0;

public:
  explicit UI(const std::string &fontPath = {});
  explicit UI(std::vector<uint8_t> fontBytes);
  ~UI();
  void releaseRendererResources();
  UI(const UI &) = delete;
  UI &operator=(const UI &) = delete;
  void setTranslation(Translation *value) { translation = value; }
  void setPixelDensity(float value);
  float pixelDensity() const { return density; }
  std::size_t cachedTextCount() const { return cache.size(); }
  std::uint64_t instanceId() const { return instanceId_; }
  const char *fontFamily() const { return TTF_GetFontFamilyName(font.get()); }
  bool hasGlyph(std::uint32_t codepoint) const {
    return font && TTF_FontHasGlyph(font.get(), codepoint);
  }
  float rasterFontSize() const { return TTF_GetFontSize(font.get()); }
  static SDL_FPoint viewSize(RendererRef renderer);
  static float rasterDensity(RendererRef renderer);
  float text(RendererRef renderer, const std::string &value, float x, float y,
             float width, SDL_Color color = {240, 240, 245, 255});
  float textSized(RendererRef renderer, const std::string &value, float x,
                  float y, float width, float fontSize,
                  SDL_Color color = {240, 240, 245, 255});
  SDL_FPoint measureSized(const std::string &value, float width,
                          float fontSize) const;
  // Measure an unwrapped line for the shared word-wrapping algorithms.
  float textWidth(const std::string &value, float fontSize = 24.0f) const;
  float textHeight(RendererRef renderer, const std::string &value, float width);
  SDL_FPoint textSize(const std::string &value, float width) const;
  void panel(RendererRef renderer, SDL_FRect rect,
             SDL_Color color = {20, 23, 36, 235});
  // Dim the complete game canvas, independently of a fitted menu viewport.
  void backdrop(RendererRef renderer, SDL_Color color = {0, 0, 0, 160});
  void button(RendererRef renderer, SDL_FRect rect, const std::string &label,
              bool selected = false);
  static SDL_FRect centered(float width, float height);
  static bool clicked(EventRef event, SDL_FRect rect);
  static constexpr float width = 1280, height = 720;

  // Every interactive element is a child of this UI. A frame declares a
  // tree with ElementScope and element(); routeEvent() then resolves
  // pointer, touch, keyboard and mapped gamepad input against the tree
  // declared by the previous frame. IDs derive from the scope keys, so
  // focus survives a menu rebuilding itself in a different order.
  using ElementId = std::uint64_t;

  struct ElementOptions {
    std::string key;
    std::string label;
    bool focusable = false;
    // Elements are hit-tested only from events in the same coordinate
    // space. Scenes with different viewports (e.g. 640x448 port vs the
    // 1280x720 engine overlay) must not share a space token.
    int space = 0;
    // A focused element receives Enter/Space activation and arrow
    // navigation starts from it. Menus set this on their initial item.
    bool autofocus = false;
    bool enabled = true;
    bool visible = true;
    // A modal element hides every element outside its subtree from focus,
    // hover and activation until it is removed.
    bool modal = false;
  };

  struct Element {
    ElementId id = 0;
    ElementId parent = 0;
    SDL_FRect rect{};
    std::string path;
    std::string label;
    bool focusable = false;
    bool enabled = true;
    bool visible = true;
    bool modal = false;
    int space = 0;
  };
  // Element IDs are a stable hash of the scope path, so a menu item keeps
  // its identity when the menu is rebuilt in a different order.
  static ElementId elementId(const std::string &path);

  struct Interaction {
    ElementId id = 0;
    bool hovered = false;
    bool focused = false;
    bool pressed = false;
    bool activated = false;
  };

  // Container scope: all elements declared while it lives become children
  // of one node identified by key. Containers are not focusable by default.
  class ElementScope {
  public:
    // No default ElementOptions argument: Clang rejects a default argument
    // that needs the default member initializers of a nested class.
    ElementScope(UI &owner, const std::string &key, SDL_FRect rect = {});
    ElementScope(UI &owner, const std::string &key, SDL_FRect rect,
                 ElementOptions options);
    ~ElementScope();
    ElementScope(const ElementScope &) = delete;
    ElementScope &operator=(const ElementScope &) = delete;
    ElementScope(ElementScope &&other) noexcept;
    ElementScope &operator=(ElementScope &&) = delete;
    ElementId id() const { return id_; }

  private:
    UI *owner_ = nullptr;
    ElementId id_ = 0;
  };

  void beginElements();
  void endElements();
  bool inFrame() const { return elementsBegan_; }
  // Begins a frame unless the engine already owns one, and ends only the
  // frame it began. Components can render stand-alone in tests and still
  // append to the engine's single tree during a real frame.
  class ElementFrame {
  public:
    explicit ElementFrame(UI &owner) : owner_(&owner), owned_(!owner.inFrame()) {
      if (owned_)
        owner_->beginElements();
    }
    ~ElementFrame() {
      if (owned_)
        owner_->endElements();
    }
    ElementFrame(const ElementFrame &) = delete;
    ElementFrame &operator=(const ElementFrame &) = delete;

  private:
    UI *owner_ = nullptr;
    bool owned_ = false;
  };
  Interaction element(SDL_FRect rect);
  Interaction element(SDL_FRect rect, ElementOptions options);
  // Registers a button and draws it. The returned interaction reports
  // hover/focus/press and one-shot activation for this frame.
  Interaction buttonElement(RendererRef renderer, SDL_FRect rect,
                            const std::string &label,
                            bool selected = false);
  Interaction buttonElement(RendererRef renderer, SDL_FRect rect,
                            const std::string &label, bool selected,
                            ElementOptions options);
  // space selects the coordinate space of the event; only elements declared
  // with the same token are hovered, navigated or activated.
  // `viewport` is the coordinate size used by the declared elements. When
  // omitted, touch coordinates are mapped through the event's SDL window.
  bool routeEvent(EventRef event, int space = 0,
                  SDL_Point viewport = {});
  // Takes a one-shot activation queued by routeEvent for this element.
  bool consumeActivation(ElementId id);
  ElementId focusedElement() const { return focusedElement_; }
  ElementId hoveredElement() const { return hoveredElement_; }
  const Element *findElement(ElementId id) const;
  // Drops an element and its descendants. A scene calls this when it closes
  // so its last frame's widgets cannot keep focus or block input until the
  // next frame rebuilds the tree.
  void removeElement(ElementId id);
  const std::vector<Element> &elements() const { return elements_; }
  void focusElement(ElementId id);
  void clearElements();

  // A content area (e.g. the design space or a game's native resolution)
  // scaled to fit and centred inside a viewport.
  struct Frame {
    float scale = 1, x = 0, y = 0, width = 0, height = 0;
    bool identity() const { return scale == 1 && x == 0 && y == 0; }
  };
  static Frame fit(SDL_FPoint content, SDL_Point viewport);
  static Frame designFrame(SDL_Point viewport) {
    return fit({width, height}, viewport);
  }
  // Maps pointer coordinates of an event from viewport to frame units.
  static SDL_Event toFrame(const SDL_Event &event, Frame frame);
  // Draws in frame units (clipped to the content area) until destroyed.
  class FrameScope {
    SDL_Renderer *renderer = nullptr;

  public:
    FrameScope(RendererRef renderer, Frame frame);
    ~FrameScope();
    FrameScope(const FrameScope &) = delete;
    FrameScope &operator=(const FrameScope &) = delete;
  };

private:
  std::vector<Element> elements_;
  std::vector<ElementId> elementStack_;
  std::unordered_map<std::string, int> pathCounts_;
  ElementId focusedElement_ = 0;
  ElementId hoveredElement_ = 0;
  ElementId pressedElement_ = 0;
  SDL_TouchID activeTouch_ = 0;
  SDL_FingerID activeFinger_ = 0;
  std::set<std::pair<SDL_TouchID, SDL_FingerID>> touchContacts_;
  bool touchActive_ = false;
  bool touchCanceled_ = false;
  std::vector<ElementId> pendingActivations_;
  bool elementsBegan_ = false;
};

} // namespace Kotonoha
