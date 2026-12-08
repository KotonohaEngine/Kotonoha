// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <N2System/DebugCatalog.hpp>
#include <N2System/DialoguePresentation.hpp>
#include <N2System/ImageEffects.hpp>
#include <N2System/N2Runtime.hpp>
#include <N2System/ScriptIndex.hpp>

#include <Kotonoha/Filesystem/AtomicFile.hpp>
#include <Kotonoha/Filesystem/Filesystem.hpp>
#include <Kotonoha/Filesystem/StoragePaths.hpp>
#include <Kotonoha/localization/Encoding.hpp>
#include <Kotonoha/components/ChoiceQuestionScene.hpp>
#include <Kotonoha/components/InGameMenu.hpp>
#include <Kotonoha/components/VNBacklog.hpp>
#include <Kotonoha/components/VNTextBox.hpp>
#include <Kotonoha/core/Engine.hpp>
#include <Kotonoha/core/InputMapper.hpp>
#include <Kotonoha/core/SDL.hpp>
#include <Kotonoha/core/UI.hpp>
#include <Kotonoha/events/ControllerEvent.hpp>
#include <Kotonoha/events/VideoSkipGesture.hpp>
#include <Kotonoha/media/MediaPlayer.hpp>
#include <Kotonoha/media/upscaling/Upscaler.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <unordered_set>
#include <filesystem>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace N2System {
namespace {

// NSS boot scripts compose their function library with `#include` directives
// and enter later scripts with `call_chapter <path>;`. Inline both before
// indexing so authored calls resolve to real bodies. External chapters are
// renamed to unique functions and invoked in place; the shared function-call
// support then handles entry and implicit return. No game data is versioned
// here: bytes always come from the mounted provider.
std::string loadNssWithIncludes(N2ArchiveAssets *assets,
                                const std::string &path) {
  std::string output;
  std::unordered_set<std::string> visited;
  unsigned externalCounter = 0;

  const auto loadText = [assets](const std::string &name) {
    // NPA indexes store raw CP932 names; authored paths arrive as UTF-8 after
    // boot.nss was decoded. Convert before asking the provider to resolve.
    std::string lookup = name;
    if (std::any_of(lookup.begin(), lookup.end(),
                    [](unsigned char c) { return c >= 0x80; })) {
      try {
        lookup = Kotonoha::Utf8ToCp932(lookup);
      } catch (...) {
        // Keep the original name: ASCII-only paths still resolve unchanged.
      }
    }
    std::replace(lookup.begin(), lookup.end(), '/', '\\');
    try {
      return assets->loadTextUtf8(lookup, "CP932");
    } catch (...) {
      // Classic NPA indexes store script names flat (`function.nss`).
      const auto slash = lookup.find_last_of("\\/");
      if (slash != std::string::npos) {
        try {
          return assets->loadTextUtf8(lookup.substr(slash + 1), "CP932");
        } catch (...) {
        }
      }
    }
    return std::string{};
  };

  const auto process = [&](const auto &self, const std::string &text,
                           int depth, const std::string &rename) -> void {
    std::size_t cursor = 0;
    while (cursor <= text.size()) {
      const auto end = text.find('\n', cursor);
      const auto stop = end == std::string::npos ? text.size() : end;
      std::string line = text.substr(cursor, stop - cursor);
      cursor = end == std::string::npos ? text.size() + 1 : end + 1;
      const auto firstNonSpace = line.find_first_not_of(" \t");
      const std::string trimmed =
          firstNonSpace == std::string::npos ? std::string{}
                                             : line.substr(firstNonSpace);

      if (!rename.empty() && trimmed.compare(0, 8, "chapter ") == 0) {
        const auto nameStart = std::size_t(8);
        const auto nameEnd = trimmed.find_first_of(" \t\r\n{", nameStart);
        const std::string chapterName = trimmed.substr(
            nameStart, nameEnd == std::string::npos ? std::string::npos
                                                    : nameEnd - nameStart);
        line = line.substr(0, firstNonSpace) + "function " + rename +
               trimmed.substr(nameStart + chapterName.size());
      }

      if (trimmed.compare(0, 8, "#include") == 0) {
        const auto rest = trimmed.substr(8);
        const auto quote = rest.find('"');
        const auto close = quote == std::string::npos
                               ? std::string::npos
                               : rest.find('"', quote + 1);
        if (quote != std::string::npos && close != std::string::npos) {
          const auto included = rest.substr(quote + 1, close - quote - 1);
          const auto source = loadText(included);
          if (!source.empty() && depth < 8 && visited.size() < 256)
            self(self, source, depth + 1, {});
          continue;
        }
      }
      if (trimmed.compare(0, 12, "call_chapter") == 0) {
        auto rest = trimmed.substr(12);
        const auto quote = rest.find('"');
        const auto close = quote == std::string::npos
                               ? std::string::npos
                               : rest.find('"', quote + 1);
        std::string target;
        if (quote != std::string::npos && close != std::string::npos)
          target = rest.substr(quote + 1, close - quote - 1);
        else {
          const auto first = rest.find_first_not_of(" \t");
          if (first != std::string::npos) {
            const auto last = rest.find_first_of(" \t;", first);
            target = rest.substr(first, last == std::string::npos
                                            ? std::string::npos
                                            : last - first);
          }
        }
        const auto source = loadText(target);

        if (!source.empty() && depth < 8 && visited.size() < 256) {
          const std::string function =
              "__external_chapter_" + std::to_string(externalCounter++);
          visited.insert(target);
          self(self, source, depth + 1, function);
          output += function + "();\n";
          continue;
        }
      }
      output += line;
      output.push_back('\n');
    }
  };

  const auto source = loadText(path);
  if (!source.empty())
    process(process, source, 0, {});
  return output;
}

} // namespace

namespace {
class NssTextBox final : public Kotonoha::VNTextBox {
public:
  NssTextBox(Kotonoha::Engine &engine, int viewportWidth, int viewportHeight)
      : VNTextBox(engine, "", "", 30.0), viewportWidth_(viewportWidth),
        viewportHeight_(viewportHeight) {
    speakerColor = {255, 225, 165, 255};
    dialogueColor = {255, 255, 255, 255};
    textOutlineColor = {0, 0, 0, 230};
    textOutlineWidth = 1;
    speakerFontSize = 25.0f;
    dialogueFontSize = 25.0f;
  }

  bool designSpace() const override { return false; }

  void setNativeDialogue(const std::string &speaker, const std::string &full,
                         const std::string &visible) {
    if (speakerName != speaker || fullDialogue != full) {
      speakerName = speaker;
      fullDialogue = full;
      recordDialogue(speaker, full);
    }
    visibleDialogue = visible;
    visibleChars = static_cast<double>(
        Kotonoha::VNTextBoxUtility::CountUtf8Chars(visibleDialogue));
    isComplete = visibleDialogue.size() >= fullDialogue.size();
  }

  void setNativeFrameVisible(bool visible) { nativeFrameVisible_ = visible; }
  void update() override {}

protected:
  void renderFrame(Kotonoha::RendererRef renderer) override {
    // NSS scenes normally provide their own authored box textures. Only draw
    // this restrained fallback when the current script has no native frame.
    if (nativeFrameVisible_)
      return;
    const float x = viewportWidth_ * (25.0f / 800.0f);
    const float y = viewportHeight_ * (400.0f / 600.0f);
    const float w = viewportWidth_ * (720.0f / 800.0f);
    const float h = viewportHeight_ * (195.0f / 600.0f);
    const SDL_FRect panel{x, y, w, h};
    SDL_SetRenderDrawBlendMode(&renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(&renderer, 12, 15, 22, 220);
    SDL_RenderFillRect(&renderer, &panel);
    SDL_SetRenderDrawColor(&renderer, 148, 151, 160, 210);
    SDL_RenderRect(&renderer, &panel);
  }

  void renderSpeaker(Kotonoha::RendererRef renderer) override {
    if (speakerName.empty())
      return;
    const float x = viewportWidth_ * (48.0f / 800.0f);
    const float y = viewportHeight_ * (374.0f / 600.0f);
    drawStyledText(renderer, engine.GetVNUI(), speakerName, x, y,
                   viewportWidth_ * 0.86f, speakerColor, speakerFontSize);
  }

  void renderDialogue(Kotonoha::RendererRef renderer) override {
    if (visibleDialogue.empty())
      return;
    auto &ui = engine.GetVNUI();
    const float x = viewportWidth_ * (50.0f / 800.0f);
    const float y = viewportHeight_ * (406.0f / 600.0f);
    const float wrap = viewportWidth_ * (676.0f / 800.0f);
    const auto lines = Kotonoha::VNTextBoxUtility::WrapText(
        visibleDialogue, [&ui](const std::string &text) { return ui.textWidth(text); },
        wrap);
    float lineY = y;
    for (const auto &line : lines) {
      drawStyledText(renderer, ui, line, x, lineY, wrap, dialogueColor,
                     dialogueFontSize);
      lineY += viewportHeight_ * (36.0f / 600.0f);
    }
  }

  void renderIndicator(Kotonoha::RendererRef renderer) override {
    if (!isComplete)
      return;
    const float x = viewportWidth_ - viewportWidth_ * (28.0f / 800.0f);
    const float y = viewportHeight_ - viewportHeight_ * (28.0f / 600.0f);
    engine.GetVNUI().textSized(renderer, "v", x, y, 20.0f, 18.0f,
                               {255, 225, 165, 255});
  }

private:
  int viewportWidth_ = 800;
  int viewportHeight_ = 600;
  bool nativeFrameVisible_ = false;
};
} // namespace

struct N2Runtime::Impl {
  std::shared_ptr<Kotonoha::VNTextBox> textBox;
  std::shared_ptr<Kotonoha::VNBacklog> backlog;
  std::shared_ptr<Kotonoha::InGameMenu> pauseMenu;
  std::unique_ptr<Kotonoha::UI> sgUi;
  bool dialogueHidden = false;
  std::string activeScrollBarDrag;
  std::unique_ptr<Kotonoha::MediaPlayer> moviePlayer;
  Kotonoha::VideoSkipGesture videoSkip;
  std::unique_ptr<Kotonoha::MediaPlayer> bgmPlayer;
  std::unique_ptr<Kotonoha::MediaPlayer> voicePlayer;
  std::unique_ptr<Kotonoha::MediaPlayer> sePlayer;
  Kotonoha::Engine *engine = nullptr;
  std::unique_ptr<Kotonoha::ChoiceQuestionScene> choiceScene;
  bool choiceActive = false;
  bool restartRequested = false;
  bool quitRequested = false;
  int focusedChoiceIndex = 0;
  std::vector<std::string> lastChoices;
  std::unordered_map<std::string, SDL_Point> imageSizeCache;
  std::unordered_map<std::string, Kotonoha::TexturePtr> effectTextures;
  SDL_Renderer *effectRenderer = nullptr;
  std::string currentBgm;
  std::string currentVoice;
  std::string currentSe;
  std::uint64_t bgmPlaybackId = 0, voicePlaybackId = 0, sePlaybackId = 0;
  std::string currentMovie;
  std::string lastBacklogText;
  std::string nativeScript;
  std::string nativeScriptId;
  ScriptIndex nativeIndex;
  bool nsbMode = false;
  SDL_Point viewportSize{1280, 720};
  std::string discoveredTitle;
  std::unique_ptr<NsbVm> nsbVm;
  ScriptVm *nssVm = nullptr;
  std::unique_ptr<Ponscripter::PonscripterRuntime> ponscripter;

  static bool startsWith(std::string_view text, std::string_view prefix) {
    return text.size() >= prefix.size() &&
           text.compare(0, prefix.size(), prefix) == 0;
  }

  static bool isChoiceOverlayState(std::string_view name) {
    std::string lower(name);
    for (char &ch : lower)
      ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return lower.find("/mouseover/") != std::string::npos ||
           lower.find("/mouseclick/") != std::string::npos ||
           lower.find("/mouseleave/") != std::string::npos;
  }

  void drawSgText(Kotonoha::RendererRef renderer, const std::string &text,
                  float x, float y, float wrapW, float fontSize,
                  SDL_Color color) {
    if (text.empty())
      return;
    Kotonoha::UI *ui =
        sgUi ? sgUi.get() : (engine ? &engine->GetVNUI() : nullptr);
    if (!ui)
      return;
    // Both shadow and foreground share the renderer's glyph atlas. This
    // path does not allocate SDL surfaces/textures on every frame.
    ui->textSized(renderer, text, x + 1.5f, y + 1.5f, wrapW, fontSize,
                  {0, 0, 0, 210});
    ui->textSized(renderer, text, x, y, wrapW, fontSize, color);
  }

  SDL_Texture *effectTexture(Kotonoha::RendererRef renderer,
                             N2ArchiveAssets &assets, const std::string &path,
                             bool monochrome, unsigned blur) {
    if (!monochrome && blur == 0)
      return &assets.textureForFrame(renderer, path);
    if (effectRenderer != &renderer) {
      effectTextures.clear();
      effectRenderer = &renderer;
    }
    const std::string key = path + "|" + (monochrome ? "mono" : "color") + "|" +
                            std::to_string(blur);
    if (auto it = effectTextures.find(key); it != effectTextures.end())
      return it->second.get();
    auto source = assets.loadSurface(path);
    if (!source)
      return &assets.textureForFrame(renderer, path);
    Kotonoha::SurfacePtr rgba(
        SDL_ConvertSurface(source.get(), SDL_PIXELFORMAT_RGBA32));
    // Avoid blocking the render thread with many 3x3 blur passes over a
    // giant background; retaining the original image is preferable to a
    // blank frame if a portable effect exceeds the preparation budget.
    if (!rgba || rgba->w <= 0 || rgba->h <= 0 ||
        std::uint64_t(rgba->w) * std::uint64_t(rgba->h) >
            (blur ? 1024u * 1024u : 2048u * 2048u))
      return &assets.textureForFrame(renderer, path);
    const std::size_t stride = std::size_t(rgba->w) * 4;
    std::vector<uint8_t> pixels(stride * std::size_t(rgba->h));
    if (!SDL_LockSurface(rgba.get()))
      return &assets.textureForFrame(renderer, path);
    for (int row = 0; row < rgba->h; ++row)
      std::memcpy(pixels.data() + row * stride,
                  static_cast<const uint8_t *>(rgba->pixels) +
                      std::size_t(row) * rgba->pitch,
                  stride);
    SDL_UnlockSurface(rgba.get());

    if (monochrome)
      grayscaleRgba(pixels);
    if (blur && !boxBlurRgba(pixels, rgba->w, rgba->h, blur))
      return &assets.textureForFrame(renderer, path);

    if (!SDL_LockSurface(rgba.get()))
      return &assets.textureForFrame(renderer, path);
    for (int row = 0; row < rgba->h; ++row)
      std::memcpy(static_cast<uint8_t *>(rgba->pixels) +
                      std::size_t(row) * rgba->pitch,
                  pixels.data() + row * stride, stride);
    SDL_UnlockSurface(rgba.get());

    Kotonoha::TexturePtr texture(
        SDL_CreateTextureFromSurface(&renderer, rgba.get()));
    if (!texture)
      return &assets.textureForFrame(renderer, path);
    SDL_SetTextureBlendMode(texture.get(), SDL_BLENDMODE_BLEND);
    if (effectTextures.size() >= 256)
      effectTextures.clear(); // Drop old renderer textures, never the provider.
    auto *result = texture.get();
    effectTextures.emplace(key, std::move(texture));
    return result;
  }

  std::string resolveImagePath(const SceneGraph &graph,
                               const std::string &rawPath) const {
    if (rawPath.empty())
      return {};
    if (rawPath.front() == '@') {
      if (const auto *ref = graph.findEntity(rawPath)) {
        if (!ref->imagePath.empty() && ref->imagePath != rawPath)
          return resolveImagePath(graph, ref->imagePath);
      }
      return {};
    }
    return rawPath;
  }

  bool queryImageSize(N2ArchiveAssets *assets, const SceneGraph &graph,
                      const std::string &rawPath, int &outW, int &outH) {
    const std::string resolved = resolveImagePath(graph, rawPath);
    if (resolved.empty() || !assets)
      return false;
    auto it = imageSizeCache.find(resolved);
    if (it != imageSizeCache.end()) {
      outW = it->second.x;
      outH = it->second.y;
      return outW > 0 && outH > 0;
    }
    if (!assets->contains(resolved)) {
      imageSizeCache[resolved] = SDL_Point{0, 0};
      return false;
    }
    try {
      auto surf = assets->loadSurface(resolved);
      if (surf && surf->w > 0 && surf->h > 0) {
        imageSizeCache[resolved] = SDL_Point{surf->w, surf->h};
        outW = surf->w;
        outH = surf->h;
        return true;
      }
    } catch (...) {
    }
    imageSizeCache[resolved] = SDL_Point{0, 0};
    return false;
  }

  const Entity *findChoiceHitEntity(const SceneGraph &graph,
                                    const std::string &choiceName) const {
    if (const auto *e = graph.findEntity(choiceName + "/MouseUsual/hit"))
      return e;
    if (const auto *e = graph.findEntity(choiceName + "/MouseUsual/img"))
      return e;
    const std::string usualPrefix = choiceName + "/MouseUsual/";
    for (const auto &[name, entity] : graph.entities()) {
      if (startsWith(name, usualPrefix))
        return &entity;
    }
    if (const auto *e = graph.findEntity(choiceName + "/MouseOver/img"))
      return e;
    const std::string overPrefix = choiceName + "/MouseOver/";
    for (const auto &[name, entity] : graph.entities()) {
      if (startsWith(name, overPrefix))
        return &entity;
    }
    return graph.findEntity(choiceName + "/img");
  }

  std::optional<SDL_FRect> choiceBounds(N2ArchiveAssets *assets,
                                        const SceneGraph &graph,
                                        const std::string &choiceName) {
    const Entity *e = findChoiceHitEntity(graph, choiceName);
    if (!e)
      return std::nullopt;
    const float x = e->x + e->shakeOffsetX;
    const float y = e->y + e->shakeOffsetY;
    float w = 0.0f;
    float h = 0.0f;
    if (e->hasClipRect && e->clipW > 0.0f && e->clipH > 0.0f) {
      w = e->clipW * e->scaleX;
      h = e->clipH * e->scaleY;
    } else if (e->width > 0.0f && e->height > 0.0f) {
      w = e->width * e->scaleX;
      h = e->height * e->scaleY;
    } else if (!e->imagePath.empty()) {
      int iw = 0, ih = 0;
      if (queryImageSize(assets, graph, e->imagePath, iw, ih)) {
        w = static_cast<float>(iw) * e->scaleX;
        h = static_cast<float>(ih) * e->scaleY;
      }
    }
    if (w <= 0.0f || h <= 0.0f)
      return std::nullopt;
    return SDL_FRect{x, y, w, h};
  }

  bool hasNativeChoices(N2ArchiveAssets *assets) {
    const auto choices = activeChoiceNames();
    if (choices.empty())
      return false;
    const auto &graph = nsbMode && nsbVm ? nsbVm->sceneGraph()
                                         : nssVm->sceneGraph();
    for (const auto &choice : choices) {
      if (choiceBounds(assets, graph, choice).has_value())
        return true;
    }
    return false;
  }

  std::vector<std::string> activeChoiceNames() const {
    if (nsbMode && nsbVm && nsbVm->waitingForChoice())
      return nsbVm->activeChoices();
    if (!nsbMode && nssVm && nssVm->waitingForChoice())
      return nssVm->pendingChoiceOptions();
    return {};
  }

  int hitTestNativeChoice(N2ArchiveAssets *assets, float x, float y) {
    const auto choices = activeChoiceNames();
    if (choices.empty())
      return -1;
    const auto &graph = nsbMode && nsbVm ? nsbVm->sceneGraph()
                                         : nssVm->sceneGraph();
    for (std::size_t i = 0; i < choices.size(); ++i) {
      const auto rect = choiceBounds(assets, graph, choices[i]);
      if (rect && x >= rect->x && x < rect->x + rect->w && y >= rect->y &&
          y < rect->y + rect->h) {
        return static_cast<int>(i);
      }
    }
    return -1;
  }

  bool hasOverSprite(const SceneGraph &graph,
                     const std::string &choiceName) const {
    const std::string overPrefix = choiceName + "/MouseOver/";
    for (const auto &[name, entity] : graph.entities()) {
      if (startsWith(name, overPrefix) && entity.type == EntityType::Sprite &&
          !resolveImagePath(graph, entity.imagePath).empty()) {
        return true;
      }
    }
    return false;
  }

  bool moveNativeChoiceFocus(int dir) {
    const auto choices = activeChoiceNames();
    if (choices.empty())
      return false;
    const int count = static_cast<int>(choices.size());
    if (focusedChoiceIndex < 0 || focusedChoiceIndex >= count)
      focusedChoiceIndex = 0;

    const auto &graph = nsbMode && nsbVm ? nsbVm->sceneGraph()
                                         : nssVm->sceneGraph();
    const std::string &cur =
        choices[static_cast<std::size_t>(focusedChoiceIndex)];
    const Entity *focusEnt = findChoiceHitEntity(graph, cur);
    if (!focusEnt)
      focusEnt = graph.findEntity(cur);
    if (focusEnt) {
      std::string target;
      if (dir == 0)
        target = focusEnt->focusUp;
      else if (dir == 1)
        target = focusEnt->focusDown;
      else if (dir == 2)
        target = focusEnt->focusLeft;
      else if (dir == 3)
        target = focusEnt->focusRight;

      if (!target.empty()) {
        const auto slash = target.find('/');
        const std::string targetChoice =
            slash == std::string::npos ? target : target.substr(0, slash);
        for (int i = 0; i < count; ++i) {
          if (choices[static_cast<std::size_t>(i)] == targetChoice) {
            focusedChoiceIndex = i;
            return true;
          }
        }
      }
    }

    if (dir == 0 || dir == 2)
      focusedChoiceIndex = (focusedChoiceIndex + count - 1) % count;
    else
      focusedChoiceIndex = (focusedChoiceIndex + 1) % count;
    return true;
  }

  int findCancelChoiceIndex() const {
    const auto choices = activeChoiceNames();
    for (std::size_t i = 0; i < choices.size(); ++i) {
      const std::string &c = choices[i];
      if (c.find("戻る") != std::string::npos ||
          c.find("キャンセル") != std::string::npos ||
          c.find("Cancel") != std::string::npos ||
          c.find("cancel") != std::string::npos ||
          c.find("Back") != std::string::npos ||
          c.find("back") != std::string::npos) {
        return static_cast<int>(i);
      }
    }
    return -1;
  }
};

N2Runtime::N2Runtime(std::shared_ptr<N2ArchiveAssets> assets)
    : Kotonoha::Runtime("N2System", "0.1.0", "me.hirameki.kotonoha.n2system"),
      impl_(std::make_unique<Impl>()), assets_(std::move(assets)) {
  if (!assets_) {
    assets_ = std::make_shared<N2ArchiveAssets>();
  }
  // Pre-detect Steins;Gate / compiled .nsb layout so viewport() reports
  // 1024x576 even before init() creates the render target.
  if (assets_ && (assets_->contains("system/system.ini") ||
                  assets_->contains("nss/0_boot.nsb"))) {
    impl_->viewportSize = SDL_Point{1024, 576};
  }
}

N2Runtime::~N2Runtime() { shutdown(); }

void N2Runtime::shutdown() {
  if (!impl_)
    return;
  // These are non-owning pointers: unregister before releasing their scenes.
  // The unified launcher calls shutdown while the SDL renderer is still alive.
  ClearScenes();
  if (impl_->ponscripter) {
    impl_->ponscripter->shutdown();
    impl_->ponscripter.reset();
  }
  if (impl_->moviePlayer) {
    impl_->moviePlayer->stop();
    impl_->moviePlayer.reset();
  }
  if (impl_->bgmPlayer) {
    impl_->bgmPlayer->stop();
    impl_->bgmPlayer.reset();
  }
  if (impl_->voicePlayer) {
    impl_->voicePlayer->stop();
    impl_->voicePlayer.reset();
  }
  if (impl_->sePlayer) {
    impl_->sePlayer->stop();
    impl_->sePlayer.reset();
  }
  impl_->nsbVm.reset();
  impl_->nsbMode = false;
  impl_->choiceScene.reset();
  impl_->choiceActive = false;
  impl_->quitRequested = false;
  impl_->focusedChoiceIndex = 0;
  impl_->lastChoices.clear();
  impl_->imageSizeCache.clear();
  impl_->effectTextures.clear();
  impl_->effectRenderer = nullptr;
  // TTF text objects, their fonts and the renderer-backed glyph atlas must
  // be released before the Engine destroys its renderer or quits SDL_ttf.
  impl_->sgUi.reset();
  // N2ArchiveAssets is shared by the runtime and Engine. Its cached textures
  // otherwise survive Engine::~Engine and are destroyed after SDL_Renderer.
  // clearCache() is idempotent, including on a second shutdown/destructor.
  if (assets_)
    assets_->clearCache();
  impl_->backlog.reset();
  impl_->textBox.reset();
  impl_->pauseMenu.reset();
  impl_->engine = nullptr;
}

SDL_Point N2Runtime::viewport() const {
  if (impl_->ponscripter)
    return impl_->ponscripter->viewport();
  return impl_->viewportSize;
}

std::string N2Runtime::gameTitle() const {
  if (!impl_)
    return {};
  if (impl_->ponscripter)
    return impl_->ponscripter->gameTitle();
  return impl_->discoveredTitle;
}

Kotonoha::WindowIcon N2Runtime::windowIcon() const {
  // REA-identified icons are resolved from the untracked local game-assets
  // directory; the engine owns loading and SDL_SetWindowIcon.
  std::string title = gameTitle();
  std::transform(title.begin(), title.end(), title.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  if (title.find("hanachirasu") != std::string::npos)
    return windowIconFor("hanachirasu.ico");
  if (title.find("kaigen") != std::string::npos)
    return windowIconFor("kaigen.ico");
  if (title.find("demonbane") != std::string::npos)
    return windowIconFor("demonbane.ico");
  return Kotonoha::Runtime::windowIcon();
}

bool N2Runtime::isNsbActive() const {
  return impl_->nsbMode && impl_->nsbVm != nullptr;
}

NsbVm *N2Runtime::nsbVm() { return impl_->nsbVm.get(); }

const NsbVm *N2Runtime::nsbVm() const { return impl_->nsbVm.get(); }

bool N2Runtime::isPonscripterActive() const {
  return impl_->ponscripter != nullptr;
}

Ponscripter::PonscripterVm *N2Runtime::ponscripterVm() {
  return impl_->ponscripter ? &impl_->ponscripter->vm() : nullptr;
}

const Ponscripter::PonscripterVm *N2Runtime::ponscripterVm() const {
  return impl_->ponscripter ? &impl_->ponscripter->vm() : nullptr;
}

void N2Runtime::init(Kotonoha::Engine &engine) {
  impl_->engine = &engine;
  impl_->nssVm = &vm_;

  // Check if the mounted directory is a PONscripter title (e.g. 0.utf, 00.utf,
  // 01.utf, arc.nsa) such as SayaNoUta_PT-BR.
  if (assets_ && !assets_->rootDirectory().empty()) {
    auto ponAssets = std::make_shared<Ponscripter::PonscripterAssets>(
        assets_->rootDirectory().string(), assets_->overlayDirectory());
    if (!ponAssets->discoverScripts().empty()) {
      impl_->ponscripter =
          std::make_unique<Ponscripter::PonscripterRuntime>(ponAssets);
      engine.SetAssetProvider(ponAssets);
      impl_->ponscripter->init(engine);
      SetState(Kotonoha::GameState::Gameplay);
      return;
    }
  }

  impl_->textBox = std::make_shared<NssTextBox>(
      engine, impl_->viewportSize.x, impl_->viewportSize.y);
  impl_->backlog = std::make_shared<Kotonoha::VNBacklog>(engine);
  impl_->pauseMenu = std::make_shared<Kotonoha::InGameMenu>(engine);
  impl_->pauseMenu->SetOnResume([this] {
    if (impl_->pauseMenu)
      impl_->pauseMenu->close();
  });
  impl_->pauseMenu->SetOnSave([this] {
    saveGame((Kotonoha::saveDirectory() / "n2system_quick.n2sv").string());
    if (impl_->pauseMenu)
      impl_->pauseMenu->close();
  });
  impl_->pauseMenu->SetOnLoad([this] {
    loadGame((Kotonoha::saveDirectory() / "n2system_quick.n2sv").string());
    if (impl_->pauseMenu)
      impl_->pauseMenu->close();
  });
  impl_->pauseMenu->SetOnSettings([this] {
    if (impl_->pauseMenu)
      impl_->pauseMenu->close();
    if (impl_->engine)
      impl_->engine->openSettings();
  });
  impl_->pauseMenu->SetOnReturnToMenu([this] {
    SDL_Event quit{};
    quit.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&quit);
  });
  impl_->choiceScene = std::make_unique<Kotonoha::ChoiceQuestionScene>(
      engine, "", std::vector<Kotonoha::ChoiceOption>{{"", 0}}, nullptr);
  impl_->choiceActive = false;
  impl_->dialogueHidden = false;
  impl_->activeScrollBarDrag.clear();
  impl_->quitRequested = false;
  impl_->focusedChoiceIndex = 0;
  impl_->lastChoices.clear();
  impl_->moviePlayer =
      std::make_unique<Kotonoha::MediaPlayer>(engine.GetAudio());
  impl_->bgmPlayer = std::make_unique<Kotonoha::MediaPlayer>(engine.GetAudio());
  impl_->voicePlayer =
      std::make_unique<Kotonoha::MediaPlayer>(engine.GetAudio());
  impl_->sePlayer = std::make_unique<Kotonoha::MediaPlayer>(engine.GetAudio());

  impl_->sgUi.reset();
  if (assets_) {
    for (const char *name :
         {"Droid Sans Fallback.ttf", "font/Droid Sans Fallback.ttf",
          "system/Droid Sans Fallback.ttf"}) {
      if (!assets_->contains(name))
        continue;
      try {
        auto fontBytes = assets_->read(name);
        if (!fontBytes.empty())
          impl_->sgUi = std::make_unique<Kotonoha::UI>(std::move(fontBytes));
      } catch (const std::exception &e) {
        SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                    "N2System: font %s cannot load: %s", name, e.what());
      }
      if (impl_->sgUi)
        break;
    }
  }

  AddScene(impl_->backlog.get(), Kotonoha::GameState::Gameplay);
  AddScene(impl_->pauseMenu.get(), Kotonoha::GameState::Gameplay);

  // Check for Steins;Gate / compiled .nsb bytecode layout first.
  impl_->nsbMode = false;
  impl_->nsbVm.reset();
  // Hanachirasu keeps both files at the archive root, unlike Steins;Gate.
  const bool hanachirasuLayout =
      assets_ && assets_->contains("system.ini") && assets_->contains("boot.nss");
  if (assets_ && (assets_->contains("system/system.ini") ||
                  assets_->contains("nss/0_boot.nsb") || hanachirasuLayout)) {
    SystemIniConfig cfg;
    const char *systemIni = hanachirasuLayout
                                ? "system.ini"
                                : "system/system.ini";
    if (assets_->contains(systemIni)) {
      try {
        cfg = SystemIniConfig::parseUtf16Le(assets_->read(systemIni));
        if (!cfg.windowTitle.empty()) {
          impl_->discoveredTitle = cfg.windowTitle;
          engine.setGameTitle(impl_->discoveredTitle);
        }
      } catch (...) {
      }
    }
    impl_->viewportSize = SDL_Point{cfg.width, cfg.height};
    impl_->nsbVm = std::make_unique<NsbVm>();
    impl_->nsbVm->setConfig(cfg);
    impl_->nsbVm->setImageSizeQuery([this](std::string_view path, int &w,
                                           int &h) -> bool {
      if (!impl_->nsbVm)
        return false;
      return impl_->queryImageSize(assets_.get(), impl_->nsbVm->sceneGraph(),
                                   std::string(path), w, h);
    });
    impl_->nsbVm->setSaveExistsQuery([](std::uint32_t slot) {
      const auto name = slot == 0
                            ? std::string("n2system_quick.n2sv")
                            : "n2system_slot_" + std::to_string(slot) + ".n2sv";
      std::error_code error;
      return std::filesystem::is_regular_file(Kotonoha::saveDirectory() / name,
                                              error) &&
             !error;
    });
    impl_->nsbVm->setMediaTimeQuery([this](std::string_view query,
                                           MediaTimeKind kind) -> std::int64_t {
      const Kotonoha::MediaPlayer *player = nullptr;
      if (impl_->moviePlayer && impl_->moviePlayer->isOpen() &&
          (query.empty() || query == impl_->currentMovie ||
           (impl_->nsbVm && query == impl_->nsbVm->activeMovie().entityName)))
        player = impl_->moviePlayer.get();
      else if (impl_->bgmPlayer && impl_->bgmPlayer->isOpen() &&
               (query == impl_->currentBgm || query == "bgm"))
        player = impl_->bgmPlayer.get();
      else if (impl_->voicePlayer && impl_->voicePlayer->isOpen() &&
               (query == impl_->currentVoice || query == "voice"))
        player = impl_->voicePlayer.get();
      if (!player)
        return 0;
      const double duration = player->duration();
      // A freshly opened movie has no published duration until the demuxer
      // worker finishes. RemainTime() is used by MovieWaitSG as a wait loop
      // condition; reporting 0 here would let the script skip the entire
      // intro movie during the hand-off between two .ngs clips.
      if (duration < 0.0 && kind == MediaTimeKind::Remaining)
        return std::numeric_limits<std::int64_t>::max() / 2;
      const double elapsed = player->elapsed();
      double seconds = 0.0;
      if (kind == MediaTimeKind::Elapsed)
        seconds = elapsed;
      else if (duration >= 0.0)
        seconds = kind == MediaTimeKind::Duration
                      ? duration
                      : std::max(0.0, duration - elapsed);
      if (!std::isfinite(seconds) || seconds < 0)
        return 0;
      return static_cast<std::int64_t>(std::min(
          seconds * 1000.0, double(std::numeric_limits<std::int64_t>::max())));
    });
    impl_->nsbVm->setLoader(
        [assets = assets_](std::string_view nsbPath,
                           std::vector<std::uint8_t> &nsbOut,
                           std::vector<std::uint8_t> &mapOut) -> bool {
          const std::string nsb = NsbScript::nssToNsbPath(nsbPath);
          const std::string map = NsbScript::nssToMapPath(nsbPath);
          if (!assets || !assets->contains(nsb))
            return false;
          try {
            nsbOut = assets->read(nsb);
            if (assets->contains(map))
              mapOut = assets->read(map);
            else
              mapOut.clear();
            return true;
          } catch (...) {
            return false;
          }
        });
  if (impl_->nsbVm->boot(cfg.startScript, "chapter.main")) {
      impl_->nsbMode = true;
      const auto activeScript = impl_->nsbVm->currentScriptPath();
      SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                  "N2System: NSB booted start=%s active=%s",
                  cfg.startScript.c_str(), activeScript.c_str());
      SetState(Kotonoha::GameState::Gameplay);
      return;
    }
    impl_->nsbVm.reset();
  }

  SystemIniConfig legacyConfig;
  bool hasLegacyConfig = false;
  if (assets_) {
    for (const char *iniPath : {"system/system.ini", "system.ini"}) {
      if (!assets_->contains(iniPath))
        continue;
      try {
        legacyConfig = SystemIniConfig::parseUtf16Le(assets_->read(iniPath));
        hasLegacyConfig = true;
      } catch (...) {
      }
      break;
    }
  }
  impl_->viewportSize =
      hasLegacyConfig ? SDL_Point{legacyConfig.width, legacyConfig.height}
                      : SDL_Point{1280, 720};

  std::string scriptSource;
  std::string initialChapter = "main";
  impl_->nativeScriptId.clear();
  impl_->nativeScript.clear();

  std::vector<std::string> startScripts;
  if (hasLegacyConfig && !legacyConfig.startScript.empty() &&
      assets_->contains(legacyConfig.startScript))
    startScripts.push_back(legacyConfig.startScript);
  for (const char *path : {"scenario.nss", "n2system.nss", "start.nss",
                           "nss/0_boot.nss", "nss/main.nss", "boot.nss"})
    startScripts.emplace_back(path);

  for (const auto &path : startScripts) {
    if (assets_ && assets_->contains(path)) {
      scriptSource = loadNssWithIncludes(assets_.get(), path);
      impl_->nativeScriptId = path;
      break;
    }
  }

  if (!scriptSource.empty()) {
    try {
      auto index = ScriptIndex::Parse(scriptSource);
      if (index.findChapter("main"))
        initialChapter = "main";
      else if (!index.chapters().empty())
        initialChapter = index.chapters().front().name;
      impl_->nativeIndex = std::move(index);
    } catch (...) {
      scriptSource.clear();
      impl_->nativeScriptId.clear();
    }
  }

  if (scriptSource.empty()) {
    scriptSource =
        "chapter main {\n"
        "SetVariable(\"$progress\", \"1\");\n"
        "CreateSprite(\"bg\", \"bg_lab.png\");\n"
        "PlayBgm(\"bgm_gate.ogg\", 1);\n"
        "SetDialogue(\"System\", \"N2System Engine Initialized.\");\n"
        "WaitKey();\n"
        "SetDialogue(\"Okabe\", \"El Psy Kongroo.\");\n"
        "WaitKey();\n"
        "Finish();\n"
        "}\n";
    initialChapter = "main";
  }

  impl_->nativeScript = scriptSource;
  impl_->nativeIndex = ScriptIndex::Parse(impl_->nativeScript);
  vm_.loadScript(scriptSource, initialChapter, true);
  SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
              "N2System: native script=%s chapter=%s chapters=%zu mainCalls=%zu",
              impl_->nativeScriptId.empty() ? "<fallback>"
                                            : impl_->nativeScriptId.c_str(),
              std::string(initialChapter).c_str(), impl_->nativeIndex.chapters().size(),
              impl_->nativeIndex.findChapter(initialChapter)
                  ? impl_->nativeIndex.findChapter(initialChapter)->invocations.size()
                  : 0);
  SetState(Kotonoha::GameState::Gameplay);
}

void N2Runtime::initGlobal(Kotonoha::Engine &engine) { (void)engine; }

void N2Runtime::initSplash(Kotonoha::Engine &engine) { (void)engine; }

void N2Runtime::initMenu(Kotonoha::Engine &engine) { (void)engine; }

void N2Runtime::initGameplay(Kotonoha::Engine &engine) {
  impl_->engine = &engine;
}

void N2Runtime::update() {
  if (impl_->ponscripter) {
    impl_->ponscripter->update();
    return;
  }

  Runtime::update();
  if (impl_->restartRequested && impl_->engine) {
    impl_->restartRequested = false;
    auto *engine = impl_->engine;
    SetState(Kotonoha::GameState::Gameplay);
    // init() replaces every registered scene; drop stale pointers first.
    ClearScenes();
    init(*engine);
    return;
  }
  if (impl_->engine && impl_->engine->isStoryPaused())
    return;

  constexpr float dt = 1.0f / 60.0f;

  if (isNsbActive()) {
    auto &nvm = *impl_->nsbVm;
    nvm.update(dt);

    // Sync choices from Select/Case: prefer native on-screen SceneGraph
    // choices (e.g. Steins;Gate sys_title.nsb buttons) and only fall back to
    // ChoiceQuestionScene when no visual choice hitboxes exist.
    if (nvm.waitingForChoice()) {
      const auto &choices = nvm.activeChoices();
      if (choices != impl_->lastChoices) {
        impl_->lastChoices = choices;
        impl_->focusedChoiceIndex = 0;
        impl_->choiceActive = false;
      }
      const bool nativeChoices = impl_->hasNativeChoices(assets_.get());
      if (nativeChoices) {
        impl_->choiceActive = false;
        if (impl_->focusedChoiceIndex < 0 ||
            impl_->focusedChoiceIndex >= static_cast<int>(choices.size())) {
          impl_->focusedChoiceIndex = 0;
        }
      } else if (!impl_->choiceActive && impl_->choiceScene) {
        std::vector<Kotonoha::ChoiceOption> items;
        for (std::size_t i = 0; i < choices.size(); ++i) {
          items.push_back({choices[i], static_cast<int>(i)});
        }
        impl_->choiceActive = true;
        impl_->choiceScene->setQuestion(
            "", items, [this](int optionId, const std::string &label) {
              (void)label;
              impl_->choiceActive = false;
              if (impl_->nsbVm)
                impl_->nsbVm->triggerChoiceIndex(optionId);
            });
      }
    } else {
      impl_->lastChoices.clear();
      impl_->focusedChoiceIndex = 0;
    }

    if (!nvm.finished() && !impl_->choiceActive) {
      nvm.step(4096);
    }
    // Native persistence opcodes are deferred until AFTER stepThread
    // releases references to the current call stack and process. Loading a
    // checkpoint from within an instruction would invalidate them.
    if (const auto pending = nvm.takePendingSaveAction()) {
      const auto filename =
          pending->slot == 0
              ? std::string("n2system_quick.n2sv")
              : "n2system_slot_" + std::to_string(pending->slot) + ".n2sv";
      const auto path = Kotonoha::saveDirectory() / filename;
      switch (pending->kind) {
      case SaveActionKind::Save:
        saveGame(path.string());
        break;
      case SaveActionKind::Delete: {
        std::error_code ec;
        std::filesystem::remove(path, ec);
        if (ec)
          SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                      "N2System: cannot delete save slot %u: %s", pending->slot,
                      ec.message().c_str());
        break;
      }
      case SaveActionKind::Load:
        loadGame(path.string());
        impl_->lastChoices.clear();
        impl_->focusedChoiceIndex = 0;
        impl_->choiceActive = false;
        // Resynchronize players with restored audio and movie channels.
        if (impl_->moviePlayer)
          impl_->moviePlayer->stop();
        if (impl_->bgmPlayer)
          impl_->bgmPlayer->stop();
        if (impl_->voicePlayer)
          impl_->voicePlayer->stop();
        if (impl_->sePlayer)
          impl_->sePlayer->stop();
        impl_->currentMovie.clear();
        impl_->currentBgm.clear();
        impl_->currentVoice.clear();
        impl_->currentSe.clear();
        return; // Rebuild UI and media from restored state next frame.
      }
    }

    if (nvm.finished() && impl_->engine && !impl_->quitRequested) {
      impl_->quitRequested = true;
      if (impl_->moviePlayer)
        impl_->moviePlayer->stop();
      if (impl_->bgmPlayer)
        impl_->bgmPlayer->stop();
      if (impl_->voicePlayer)
        impl_->voicePlayer->stop();
      if (impl_->sePlayer)
        impl_->sePlayer->stop();
      SDL_Event quit{};
      quit.type = SDL_EVENT_QUIT;
      SDL_PushEvent(&quit);
      return;
    }

    // A Play request has an identity independent of its asset path.
    // Repeated identical voice/SE clips must replay, but a completed
    // non-looping track must not be opened again on the following frame.
    auto &audio = nvm.audioSystem();
    auto syncAudio = [&](Kotonoha::MediaPlayer &player,
                         const AudioChannel &channel, std::string &current,
                         std::uint64_t &currentId, const char *name,
                         auto finish) {
      if (!channel.isPlaying || channel.assetPath.empty()) {
        if (player.isOpen()) player.stop();
        current.clear();
        currentId = 0;
        return;
      }
      if (!assets_ || !assets_->contains(channel.assetPath)) {
        if (player.isOpen()) player.stop();
        current.clear();
        currentId = 0;
        return;
      }
      const bool changed = current != channel.assetPath ||
                           currentId != channel.playbackId;
      if (!changed && player.isOpen() && player.finished() && !channel.loop) {
        player.stop();
        current.clear();
        currentId = 0;
        finish();
        return;
      }
      if (changed || !player.isOpen() || player.finished()) {
        current.clear();
        currentId = 0;
        try {
          player.open(*assets_, channel.assetPath, true, name);
          if (player.isOpen()) {
            current = channel.assetPath;
            currentId = channel.playbackId;
          }
        } catch (...) {
          // Do not latch a failed decoder as a successful playback request.
        }
      }
      if (auto mixerChannel = player.getChannel())
        mixerChannel->setVolume(channel.volume);
    };
    if (impl_->bgmPlayer)
      syncAudio(*impl_->bgmPlayer, audio.bgmChannel(), impl_->currentBgm,
                impl_->bgmPlaybackId, "bgm", [&] { audio.stopBgm(); });
    if (impl_->voicePlayer)
      syncAudio(*impl_->voicePlayer, audio.voiceChannel(), impl_->currentVoice,
                impl_->voicePlaybackId, "voice", [&] { audio.stopVoice(); });
    if (impl_->sePlayer) {
      // The current host still exposes one SE decoder. Choose the newest
      // request deterministically rather than unordered_map iteration order.
      const AudioChannel *latest = nullptr;
      int latestIndex = 0;
      for (const auto &[idx, ch] : audio.seChannels()) {
        if (ch.isPlaying && (!latest || ch.playbackId > latest->playbackId)) {
          latest = &ch;
          latestIndex = idx;
        }
      }
      if (latest) {
        syncAudio(*impl_->sePlayer, *latest, impl_->currentSe,
                  impl_->sePlaybackId, "se",
                  [&] { audio.stopSe(latestIndex); });
      } else {
        if (impl_->sePlayer->isOpen()) impl_->sePlayer->stop();
        impl_->currentSe.clear();
        impl_->sePlaybackId = 0;
      }
    }

    // Sync active .ngs movie streaming
    const auto &mov = nvm.activeMovie();
    if (impl_->moviePlayer && assets_) {
      if (mov.active && !mov.path.empty()) {
        if (impl_->currentMovie != mov.path) {
          impl_->currentMovie = mov.path;
          if (assets_->contains(mov.path)) {
            try {
              impl_->moviePlayer->open(*assets_, mov.path, false, "movie");
              impl_->videoSkip.reset();
            } catch (...) {
              nvm.notifyMovieFinished(mov.entityName);
            }
          } else {
            nvm.notifyMovieFinished(mov.entityName);
          }
        } else if (impl_->moviePlayer->isOpen() &&
                   impl_->moviePlayer->finished()) {
          if (mov.loop) {
            try {
              impl_->moviePlayer->open(*assets_, mov.path, false, "movie");
              impl_->videoSkip.reset();
            } catch (...) {
              nvm.notifyMovieFinished(mov.entityName);
            }
          } else {
            impl_->moviePlayer->stop();
            impl_->currentMovie.clear();
            nvm.notifyMovieFinished(mov.entityName);
          }
        }
      } else if (!impl_->currentMovie.empty()) {
        impl_->moviePlayer->stop();
        impl_->currentMovie.clear();
      }
    }

    // Sync dialogue & backlog (NSB mode renders Steins;Gate's native dialogue
    // HUD directly rather than Kotonoha's generic VNTextBox theme).
    const auto &dialogue = nvm.dialogueSystem();
    const auto rawSpeaker = std::string(dialogue.speaker());
    const auto rawText = std::string(dialogue.fullText());
    if (!rawText.empty() && rawText != impl_->lastBacklogText &&
        impl_->backlog) {
      impl_->lastBacklogText = rawText;
      impl_->backlog->addEntry(rawSpeaker, rawText);
    }
    if (impl_->choiceActive && impl_->choiceScene) {
      impl_->choiceScene->update();
    }
    return;
  }

  vm_.update(dt);

  // Headless QA hook: advance WaitKey blocks and pick the first option so a
  // scripted local playthrough can verify boot-to-choice without retail input.
  const bool autoSelect = std::getenv("KOTONOHA_N2_AUTOSELECT") != nullptr;
  if (autoSelect) {
    static std::string lastChapter;
    const std::string chapter = std::string(vm_.currentChapter());
    if (chapter != lastChapter) {
      lastChapter = chapter;
      SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "N2System: chapter=%s",
                  chapter.c_str());
    }
  }
  if (autoSelect && vm_.dialogueSystem().isWaitingForKey())
    vm_.advance();

  if (vm_.waitingForChoice() && vm_.hasPendingChoice()) {
    auto options = vm_.pendingChoiceOptions();
    if (impl_->hasNativeChoices(assets_.get())) {
      impl_->choiceActive = false;
      if (impl_->focusedChoiceIndex < 0 ||
          impl_->focusedChoiceIndex >= static_cast<int>(options.size()))
        impl_->focusedChoiceIndex = 0;
      if (autoSelect && !options.empty()) {
        vm_.selectChoice(0);
        vm_.variables().set("$route", int64_t{0});
      }
    } else if (!impl_->choiceActive && impl_->choiceScene) {
      if (!options.empty())
        SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION,
                    "N2System: choices=%zu first=%s", options.size(),
                    options.front().c_str());
      std::vector<Kotonoha::ChoiceOption> choiceItems;
      for (size_t i = 0; i < options.size(); ++i) {
        choiceItems.push_back(
            {impl_->engine
                 ? impl_->engine->GetTranslation().text(translationRoute(),
                                                        options[i])
                 : options[i],
             static_cast<int>(i)});
      }
      if (autoSelect && !options.empty()) {
        vm_.selectChoice(0);
        vm_.variables().set("$route", int64_t{0});
      }
      impl_->choiceActive = true;
      impl_->choiceScene->setQuestion(
          "", choiceItems, [this](int optionId, const std::string &label) {
            (void)label;
            impl_->choiceActive = false;
            vm_.selectChoice(optionId);
            vm_.variables().set("$route", static_cast<int64_t>(optionId));
          });
    }
  }

  if (!vm_.finished() && !impl_->choiceActive) {
    vm_.step();
  }

  if (impl_->textBox) {
    const auto &dialogue = vm_.dialogueSystem();
    const auto rawSpeaker = std::string(dialogue.speaker());
    const auto rawText = std::string(dialogue.fullText());
    if (autoSelect && !rawText.empty() && rawText != impl_->lastBacklogText)
      SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "N2System: text: %s",
                  rawText.c_str());
    const auto route = translationRoute();
    const auto speaker =
        impl_->engine ? impl_->engine->GetTranslation().text(route, rawSpeaker)
                      : rawSpeaker;
    const auto line = impl_->engine
                          ? impl_->engine->GetTranslation().text(route, rawText)
                          : rawText;
    // Preserve the native VM's reveal cadence for untranslated text.
    // Translations have a different glyph count and are displayed as a
    // complete line instead of slicing a multibyte UTF-8 character.
    const auto visibleLine = line == rawText ? dialogue.visibleText() : line;
    if (auto *nssTextBox =
            dynamic_cast<NssTextBox *>(impl_->textBox.get())) {
      const auto &graph = isNsbActive() ? impl_->nsbVm->sceneGraph()
                                        : vm_.sceneGraph();
      bool nativeFrame = false;
      for (const auto &name : graph.renderOrder()) {
        const auto *entity = graph.findEntity(name);
        if (entity && entity->type == EntityType::Sprite &&
            Impl::startsWith(entity->name, "box") && entity->visible &&
            entity->opacity > 0.01f) {
          nativeFrame = true;
          break;
        }
      }
      nssTextBox->setNativeFrameVisible(nativeFrame);
      nssTextBox->setNativeDialogue(speaker, line, visibleLine);
    }
  }

  if (impl_->choiceActive && impl_->choiceScene) {
    impl_->choiceScene->update();
  }
}

void N2Runtime::renderGameplay(Kotonoha::RendererRef renderer, float scale) {
  if (impl_->ponscripter) {
    impl_->ponscripter->renderGameplay(renderer, scale);
    return;
  }

  if (impl_->bgmPlayer && impl_->bgmPlayer->isOpen())
    impl_->bgmPlayer->update(renderer);
  if (impl_->voicePlayer && impl_->voicePlayer->isOpen())
    impl_->voicePlayer->update(renderer);
  if (impl_->sePlayer && impl_->sePlayer->isOpen())
    impl_->sePlayer->update(renderer);
  if (impl_->moviePlayer && impl_->moviePlayer->isOpen())
    impl_->moviePlayer->update(renderer);

  SDL_SetRenderDrawColor(&renderer, 0, 0, 0, 0);
  SDL_RenderClear(&renderer);

  const SceneGraph &graph =
      isNsbActive() ? impl_->nsbVm->sceneGraph() : vm_.sceneGraph();
  const float vpW = static_cast<float>(impl_->viewportSize.x);
  const float vpH = static_cast<float>(impl_->viewportSize.y);

  std::string focusedChoice;
  bool focusedHasOver = false;
  if (impl_->hasNativeChoices(assets_.get())) {
    const auto choices = impl_->activeChoiceNames();
    if (impl_->focusedChoiceIndex >= 0 &&
        impl_->focusedChoiceIndex < static_cast<int>(choices.size())) {
      focusedChoice =
          choices[static_cast<std::size_t>(impl_->focusedChoiceIndex)];
      focusedHasOver = impl_->hasOverSprite(graph, focusedChoice);
    }
  }
  const std::string focusedOverPrefix =
      focusedChoice.empty() ? std::string{} : focusedChoice + "/MouseOver/";
  const std::string focusedUsualPrefix =
      focusedChoice.empty() ? std::string{} : focusedChoice + "/MouseUsual/";

  for (const auto &name : graph.renderOrder()) {
    const auto *entity = graph.findEntity(name);
    if (!entity)
      continue;

    const bool isFocusedOver =
        !focusedOverPrefix.empty() &&
        Impl::startsWith(entity->name, focusedOverPrefix);
    const bool isFocusedUsual =
        focusedHasOver && !focusedUsualPrefix.empty() &&
        Impl::startsWith(entity->name, focusedUsualPrefix);
    if (isFocusedUsual)
      continue;
    // Hide all hover/click/leave choice overlays unless they belong to the
    // currently focused choice so config/menu buttons never stack states.
    if (!isFocusedOver && Impl::isChoiceOverlayState(entity->name))
      continue;

    const float effectiveOpacity = isFocusedOver ? 1.0f : entity->opacity;
    const bool effectiveVisible = isFocusedOver ? true : entity->visible;
    if (!effectiveVisible || effectiveOpacity <= 0.01f)
      continue;

    const Uint8 alpha =
        static_cast<Uint8>(std::clamp(effectiveOpacity, 0.0f, 1.0f) * 255.0f);
    float drawX = entity->x + entity->shakeOffsetX;
    float drawY = entity->y + entity->shakeOffsetY;
    auto applyAlign = [&](float w, float h) {
      if (entity->alignCenterX)
        drawX -= w * 0.5f;
      else if (entity->alignRightX)
        drawX -= w;
      if (entity->alignCenterY)
        drawY -= h * 0.5f;
      else if (entity->alignBottomY)
        drawY -= h;
    };

    if (entity->type == EntityType::Color) {
      const float w = entity->width > 0.0f ? entity->width : vpW;
      const float h = entity->height > 0.0f ? entity->height : vpH;
      applyAlign(w, h);
      const Uint8 r = static_cast<Uint8>((entity->solidColor >> 16) & 0xFFu);
      const Uint8 g = static_cast<Uint8>((entity->solidColor >> 8) & 0xFFu);
      const Uint8 b = static_cast<Uint8>(entity->solidColor & 0xFFu);
      SDL_SetRenderDrawBlendMode(&renderer, SDL_BLENDMODE_BLEND);
      SDL_SetRenderDrawColor(&renderer, r, g, b, alpha);
      SDL_FRect rect{drawX, drawY, w, h};
      SDL_RenderFillRect(&renderer, &rect);
    } else if (entity->type == EntityType::Movie) {
      if (impl_->moviePlayer && impl_->moviePlayer->isOpen() &&
          impl_->moviePlayer->hasVideoFrame()) {
        SDL_FRect area{
            drawX, drawY,
            (entity->hasClipRect && entity->clipW > 0.0f) ? entity->clipW : vpW,
            (entity->hasClipRect && entity->clipH > 0.0f) ? entity->clipH
                                                          : vpH};
        impl_->moviePlayer->render(renderer, area);
      }
    } else if (entity->type == EntityType::ScrollBar && !isNsbActive()) {
      const float w = entity->width > 0.0f ? entity->width : 180.0f;
      const float h = entity->height > 0.0f ? entity->height : 18.0f;
      const float frac = std::clamp(entity->scrollValue / 100.0f, 0.0f, 1.0f);
      const float thickness = 4.0f;
      const float knobSize = 12.0f;
      SDL_SetRenderDrawBlendMode(&renderer, SDL_BLENDMODE_BLEND);
      // Scrollbar geometry can also be the script's large hit target. Draw
      // only a narrow track inside it; filling the entire entity obscures
      // neighboring configuration controls (notably the voice grid).
      SDL_FRect track =
          entity->scrollHorizontal
              ? SDL_FRect{drawX, drawY + (h - thickness) * 0.5f, w, thickness}
              : SDL_FRect{drawX + (w - thickness) * 0.5f, drawY, thickness, h};
      SDL_SetRenderDrawColor(&renderer, 28, 34, 44, alpha);
      SDL_RenderFillRect(&renderer, &track);
      SDL_SetRenderDrawColor(&renderer, 212, 168, 75, alpha);
      SDL_FRect fill =
          entity->scrollHorizontal
              ? SDL_FRect{track.x, track.y, w * frac, thickness}
              : SDL_FRect{track.x, track.y + h * (1.0f - frac), thickness,
                          h * frac};
      SDL_RenderFillRect(&renderer, &fill);
      SDL_FRect knob =
          entity->scrollHorizontal
              ? SDL_FRect{drawX + (w - knobSize) * frac,
                          track.y + (thickness - knobSize) * 0.5f, knobSize,
                          knobSize}
              : SDL_FRect{track.x + (thickness - knobSize) * 0.5f,
                          drawY + (h - knobSize) * (1.0f - frac), knobSize,
                          knobSize};
      SDL_SetRenderDrawColor(&renderer, 244, 240, 224, alpha);
      SDL_RenderFillRect(&renderer, &knob);
    } else if (entity->type == EntityType::Text) {
      if (!entity->text.empty()) {
        const float wrapW =
            entity->width > 0.0f ? entity->width : (vpW - drawX);
        const float fontSize =
            entity->fontSize > 0 ? static_cast<float>(entity->fontSize) : 20.0f;
        const SDL_Color col{
            static_cast<Uint8>(std::clamp(entity->colorR, 0.0f, 1.0f) * 255.0f),
            static_cast<Uint8>(std::clamp(entity->colorG, 0.0f, 1.0f) * 255.0f),
            static_cast<Uint8>(std::clamp(entity->colorB, 0.0f, 1.0f) * 255.0f),
            alpha};
        impl_->drawSgText(renderer, entity->text, drawX, drawY, wrapW, fontSize,
                          col);
      }
    } else if (entity->type == EntityType::Sprite) {
      SDL_Texture *tex = nullptr;
      const std::string resolvedImg =
          impl_->resolveImagePath(graph, entity->imagePath);
      const bool assetPresent =
          assets_ && !resolvedImg.empty() && assets_->contains(resolvedImg);
      if (assetPresent) {
        try {
          tex = impl_->effectTexture(renderer, *assets_, resolvedImg,
                                     entity->monochrome, entity->boxBlurPasses);
        } catch (...) {
          tex = nullptr;
        }
      }
      if (tex) {
        float tw = vpW, th = vpH;
        SDL_GetTextureSize(tex, &tw, &th);
        Uint8 oldR = 255, oldG = 255, oldB = 255, oldAlpha = 255;
        SDL_GetTextureColorMod(tex, &oldR, &oldG, &oldB);
        SDL_GetTextureAlphaMod(tex, &oldAlpha);
        SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaMod(tex, alpha);
        const Uint8 cr =
            static_cast<Uint8>(std::clamp(entity->colorR, 0.0f, 1.0f) * 255.0f);
        const Uint8 cg =
            static_cast<Uint8>(std::clamp(entity->colorG, 0.0f, 1.0f) * 255.0f);
        const Uint8 cb =
            static_cast<Uint8>(std::clamp(entity->colorB, 0.0f, 1.0f) * 255.0f);
        SDL_SetTextureColorMod(tex, cr, cg, cb);
        const SDL_FRect *srcPtr = nullptr;
        SDL_FRect src{};
        if (entity->hasClipRect && entity->clipW > 0.0f &&
            entity->clipH > 0.0f) {
          src = SDL_FRect{entity->clipX, entity->clipY, entity->clipW,
                          entity->clipH};
          srcPtr = &src;
          tw = entity->clipW;
          th = entity->clipH;
        }
        const float dstW = tw * entity->scaleX;
        const float dstH = th * entity->scaleY;
        applyAlign(dstW, dstH);
        SDL_FRect dst{drawX, drawY, dstW, dstH};
        if (std::abs(entity->angle) > 0.01f) {
          Kotonoha::RenderUpscaledTextureRotated(&renderer, tex, srcPtr, &dst,
                                                 entity->angle, nullptr,
                                                 SDL_FLIP_NONE);
        } else {
          Kotonoha::RenderUpscaledTexture(&renderer, tex, srcPtr, &dst);
        }
        SDL_SetTextureColorMod(tex, oldR, oldG, oldB);
        SDL_SetTextureAlphaMod(tex, oldAlpha);
      } else if (!isNsbActive()) {
        SDL_FRect rect{drawX, drawY, vpW, vpH};
        SDL_SetRenderDrawColor(&renderer, 30, 36, 48, alpha);
        SDL_RenderFillRect(&renderer, &rect);
      }
    }
  }

  // Render fullscreen .ngs movie if active
  if (isNsbActive() && impl_->nsbVm->activeMovie().active &&
      impl_->nsbVm->activeMovie().fullscreen && impl_->moviePlayer &&
      impl_->moviePlayer->isOpen() && impl_->moviePlayer->hasVideoFrame()) {
    SDL_FRect full{0.0f, 0.0f, vpW, vpH};
    impl_->moviePlayer->render(renderer, full);
  }

  // Render attached phone CG if active
  if (isNsbActive() && !impl_->nsbVm->phoneState().attachedCg.empty() &&
      assets_ && assets_->contains(impl_->nsbVm->phoneState().attachedCg)) {
    try {
      auto &cg = assets_->textureForFrame(
          renderer, impl_->nsbVm->phoneState().attachedCg);
      float cw = 0, ch = 0;
      SDL_GetTextureSize(&cg, &cw, &ch);
      SDL_FRect dst{(vpW - cw) * 0.5f, (vpH - ch) * 0.5f, cw, ch};
      Kotonoha::RenderUpscaledTexture(&renderer, &cg, nullptr, &dst);
    } catch (...) {
    }
  }

  if (isNsbActive() && impl_->nsbVm->addressBookPickerActive()) {
    const SDL_FRect panel{vpW * 0.27f, vpH * 0.12f, vpW * 0.46f,
                          vpH * 0.76f};
    SDL_SetRenderDrawBlendMode(&renderer, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(&renderer, 14, 24, 38, 238);
    SDL_RenderFillRect(&renderer, &panel);
    SDL_SetRenderDrawColor(&renderer, 86, 188, 202, 240);
    SDL_RenderRect(&renderer, &panel);
    impl_->drawSgText(renderer, "Address Book", panel.x + 20.0f,
                      panel.y + 16.0f, panel.w - 40.0f, 24.0f,
                      {228, 244, 248, 255});
    const auto &entries = impl_->nsbVm->addressBookPickerEntries();
    const auto selected = impl_->nsbVm->addressBookPickerIndex();
    const float rowHeight = 34.0f;
    const std::size_t visibleRows = std::min<std::size_t>(
        entries.size(), static_cast<std::size_t>((panel.h - 86.0f) / rowHeight));
    for (std::size_t row = 0; row < visibleRows; ++row) {
      const std::size_t index = (selected / visibleRows) * visibleRows + row;
      if (index >= entries.size())
        break;
      const SDL_FRect rowRect{panel.x + 12.0f,
                              panel.y + 58.0f + row * rowHeight,
                              panel.w - 24.0f, rowHeight - 2.0f};
      if (index == selected) {
        SDL_SetRenderDrawColor(&renderer, 50, 116, 132, 220);
        SDL_RenderFillRect(&renderer, &rowRect);
      }
      impl_->drawSgText(renderer, entries[index], rowRect.x + 10.0f,
                        rowRect.y + 5.0f, rowRect.w - 20.0f, 18.0f,
                        {235, 241, 244, 255});
    }
    impl_->drawSgText(renderer, "Up/Down: select   Enter: confirm   Esc: cancel",
                      panel.x + 16.0f, panel.y + panel.h - 32.0f,
                      panel.w - 32.0f, 14.0f, {188, 205, 214, 255});
  }

  const auto &activeDialogue =
      isNsbActive() ? impl_->nsbVm->dialogueSystem() : vm_.dialogueSystem();
  const bool hasDialogue = !activeDialogue.fullText().empty();
  if (isNsbActive()) {
    if (hasDialogue && !impl_->choiceActive && !impl_->dialogueHidden) {
      const auto &dialogue = impl_->nsbVm->dialogueSystem();
      const std::string speaker(dialogue.speaker());
      const std::string visibleText(dialogue.visibleText());
      const auto nativeDialogue = inspectDialoguePresentation(
          graph, vpW, vpH, visibleText, dialogue.fullText(),
          [&](const Entity &sprite, float &w, float &h) {
            int width = 0, height = 0;
            if (!impl_->queryImageSize(assets_.get(), graph, sprite.imagePath,
                                       width, height))
              return false;
            w = static_cast<float>(width);
            h = static_cast<float>(height);
            return true;
          });
      // Only draw the fallback textbox when the NSB scene does not already
      // provide a visible native window or render its own dialogue text.
      // Authentic Steins;Gate dark-translucent dialogue bar in native 1024x576
      // viewport (replacing Kotonoha's generic VNTextBox theme).
      const float marginX = vpW * 0.045f;
      const float boxW = vpW - marginX * 2.0f;
      const float boxH = vpH * 0.23f;
      const float boxY = vpH - boxH - vpH * 0.025f;
      if (!nativeDialogue.nativeFrame && !nativeDialogue.nativeText) {
        SDL_SetRenderDrawBlendMode(&renderer, SDL_BLENDMODE_BLEND);
        SDL_FRect boxRect{marginX, boxY, boxW, boxH};
        SDL_SetRenderDrawColor(&renderer, 10, 14, 22, 204);
        SDL_RenderFillRect(&renderer, &boxRect);
        // Subtle Steins;Gate warm-amber accent line along top of dialogue bar
        SDL_FRect topLine{marginX, boxY, boxW, 2.0f};
        SDL_SetRenderDrawColor(&renderer, 212, 168, 75, 220);
        SDL_RenderFillRect(&renderer, &topLine);
        SDL_SetRenderDrawColor(&renderer, 80, 96, 118, 160);
        SDL_RenderRect(&renderer, &boxRect);
      }

      const float textX = marginX + 40.0f;
      const float textWrap = boxW - 80.0f;
      if (!nativeDialogue.nativeText) {
        if (!speaker.empty()) {
          impl_->drawSgText(renderer, speaker, textX, boxY + 10.0f, textWrap,
                            20.0f, {242, 210, 139, 255});
        }
        const float bodyY = boxY + (speaker.empty() ? 18.0f : 40.0f);
        impl_->drawSgText(renderer, visibleText, textX, bodyY, textWrap, 21.0f,
                          {244, 246, 250, 255});
      }
      // A native NSB window owns its own wait indicator; do not paint a
      // second one on top of the original textbox artwork.
      if (!nativeDialogue.nativeFrame && !nativeDialogue.nativeText &&
          visibleText.size() >= dialogue.fullText().size()) {
        const float pulse =
            0.5f + 0.5f * std::sin(static_cast<float>(SDL_GetTicks()) * 0.006f);
        SDL_FRect indicator{marginX + boxW - 28.0f, boxY + boxH - 22.0f, 12.0f,
                            8.0f};
        SDL_SetRenderDrawColor(
            &renderer, 212, 168, 75,
            static_cast<Uint8>(std::lround((0.35f + 0.65f * pulse) * 255.0f)));
        SDL_RenderFillRect(&renderer, &indicator);
      }
    }
  } else if (impl_->textBox && !impl_->choiceActive && hasDialogue) {
    renderScene(*impl_->textBox, renderer, scale);
  }

  if (impl_->choiceActive && impl_->choiceScene) {
    renderScene(*impl_->choiceScene, renderer, scale);
  }
}

bool N2Runtime::onEvent(Kotonoha::EventRef rawEvent) {
  if (impl_->ponscripter)
    return impl_->ponscripter->onEvent(rawEvent);

  for (auto *scene : GetActiveScenes()) {
    if (scene && scene->capturesInput())
      return Runtime::onEvent(rawEvent);
  }
  if (impl_->backlog && impl_->backlog->isVisible())
    return Runtime::onEvent(rawEvent);

  // Decorative looping title movies must not capture menu selections or
  // accept generic video-skip gestures.
  if (isNsbActive() && Kotonoha::VideoSkipGesture::capturesInput(
                           impl_->nsbVm->activeMovie().active,
                           impl_->nsbVm->activeMovie().loop)) {
    // Guard the movie wait even before the decoder opens. Otherwise an early
    // single click can advance the NSB VM while the first frame is loading.
    if (impl_->videoSkip.accept(rawEvent)) {
      const auto entity = impl_->nsbVm->activeMovie().entityName;
      if (impl_->moviePlayer)
        impl_->moviePlayer->stop();
      impl_->currentMovie.clear();
      impl_->nsbVm->notifyMovieFinished(entity);
    }
    return true;
  }

  if (impl_->choiceActive && impl_->choiceScene) {
    // ChoiceQuestionScene draws in design space; map pointer coordinates the
    // same way renderScene() maps its pixels.
    if (dispatchEvent(*impl_->choiceScene, rawEvent))
      return true;
  }

  const bool nativeChoices = impl_->hasNativeChoices(assets_.get());
  const SDL_Event event = Kotonoha::InputMapper::toKeyEvent(
      rawEvent, nativeChoices ? Kotonoha::InputContext::Menu
                              : Kotonoha::InputContext::Dialogue);

  if (isNsbActive()) {
    if (impl_->nsbVm->addressBookPickerActive()) {
      if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        if (event.key.key == SDLK_UP || event.key.key == SDLK_LEFT) {
          impl_->nsbVm->moveAddressBookSelection(-1);
          return true;
        }
        if (event.key.key == SDLK_DOWN || event.key.key == SDLK_RIGHT) {
          impl_->nsbVm->moveAddressBookSelection(1);
          return true;
        }
        if (Kotonoha::InputMapper::isConfirmKey(event.key.key)) {
          impl_->nsbVm->confirmAddressBookSelection();
          return true;
        }
        if (Kotonoha::InputMapper::isBackKey(event.key.key)) {
          impl_->nsbVm->cancelAddressBookSelection();
          return true;
        }
      }
      if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
          event.button.button == SDL_BUTTON_RIGHT) {
        impl_->nsbVm->cancelAddressBookSelection();
        return true;
      }
      return true;
    }

    auto updateScrollBarAt = [&](const std::string &sbName, float mx,
                                 float my) -> bool {
      auto *e = impl_->nsbVm->sceneGraph().findEntity(sbName);
      if (!e || e->type != EntityType::ScrollBar || !e->visible)
        return false;
      const float w = e->width > 0.0f ? e->width : 180.0f;
      const float h = e->height > 0.0f ? e->height : 18.0f;
      const float frac =
          e->scrollHorizontal
              ? std::clamp((mx - e->x) / std::max(1.0f, w), 0.0f, 1.0f)
              : std::clamp(1.0f - (my - e->y) / std::max(1.0f, h), 0.0f, 1.0f);
      e->scrollValue = frac * 100.0f;
      return true;
    };
    if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
        event.button.button == SDL_BUTTON_LEFT &&
        !impl_->activeScrollBarDrag.empty()) {
      impl_->activeScrollBarDrag.clear();
      return true;
    }
    if (event.type == SDL_EVENT_MOUSE_MOTION &&
        !impl_->activeScrollBarDrag.empty()) {
      updateScrollBarAt(impl_->activeScrollBarDrag, event.motion.x,
                        event.motion.y);
      return true;
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
        event.button.button == SDL_BUTTON_LEFT) {
      const float mx = event.button.x;
      const float my = event.button.y;
      for (const auto &name : impl_->nsbVm->sceneGraph().renderOrder()) {
        const auto *e = impl_->nsbVm->sceneGraph().findEntity(name);
        if (!e || e->type != EntityType::ScrollBar || !e->visible ||
            e->opacity <= 0.01f)
          continue;
        const float w = e->width > 0.0f ? e->width : 180.0f;
        const float h = e->height > 0.0f ? e->height : 18.0f;
        if (mx >= e->x - 6.0f && mx <= e->x + w + 6.0f && my >= e->y - 6.0f &&
            my <= e->y + h + 6.0f) {
          impl_->activeScrollBarDrag = e->name;
          updateScrollBarAt(e->name, mx, my);
          return true;
        }
      }
    }
  }

  if (nativeChoices && event.type == SDL_EVENT_MOUSE_MOTION) {
    if (isNsbActive())
      impl_->nsbVm->setMousePosition(
          static_cast<int>(std::lround(event.motion.x)),
          static_cast<int>(std::lround(event.motion.y)));
    const int hit = impl_->hitTestNativeChoice(assets_.get(), event.motion.x,
                                               event.motion.y);
    if (hit >= 0) {
      impl_->focusedChoiceIndex = hit;
      return true;
    }
  }

  if (nativeChoices) {
    const auto selectNativeChoice = [this](int index) {
      impl_->choiceActive = false;
      if (isNsbActive())
        impl_->nsbVm->triggerChoiceIndex(index);
      else
        vm_.selectChoice(index);
    };
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
      if (isNsbActive())
        impl_->nsbVm->setMousePosition(
            static_cast<int>(std::lround(event.button.x)),
            static_cast<int>(std::lround(event.button.y)));
      if (event.button.button == SDL_BUTTON_LEFT) {
        const int hit = impl_->hitTestNativeChoice(
            assets_.get(), event.button.x, event.button.y);
        if (hit >= 0) {
          impl_->focusedChoiceIndex = hit;
          selectNativeChoice(hit);
          return true;
        }
      } else if (event.button.button == SDL_BUTTON_RIGHT) {
        const int cancelIdx = impl_->findCancelChoiceIndex();
        if (cancelIdx >= 0)
          selectNativeChoice(cancelIdx);
        else
          return handleBackAction();
        return true;
      }
    }

    if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
      if (event.key.key == SDLK_UP)
        return impl_->moveNativeChoiceFocus(0);
      if (event.key.key == SDLK_DOWN)
        return impl_->moveNativeChoiceFocus(1);
      if (event.key.key == SDLK_LEFT)
        return impl_->moveNativeChoiceFocus(2);
      if (event.key.key == SDLK_RIGHT)
        return impl_->moveNativeChoiceFocus(3);
      if (Kotonoha::InputMapper::isConfirmKey(event.key.key)) {
        const int count =
            static_cast<int>(impl_->activeChoiceNames().size());
        if (count > 0) {
          selectNativeChoice(
              std::clamp(impl_->focusedChoiceIndex, 0, count - 1));
          return true;
        }
      }
      if (Kotonoha::InputMapper::isBackKey(event.key.key)) {
        const int cancelIdx = impl_->findCancelChoiceIndex();
        if (cancelIdx >= 0)
          selectNativeChoice(cancelIdx);
        else
          return handleBackAction();
        return true;
      }
    }
  }

  if (event.type == SDL_EVENT_MOUSE_WHEEL && impl_->backlog) {
    const float dir =
        event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
    if (event.wheel.y * dir > 0.0f) {
      impl_->backlog->open();
      return true;
    }
  }

  if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
      event.button.button == SDL_BUTTON_RIGHT) {
    if (impl_->pauseMenu) {
      impl_->pauseMenu->open();
      return true;
    }
    return handleBackAction();
  }

  if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
    if (isNsbActive() && event.key.key == SDLK_P &&
        impl_->nsbVm->requestPhoneCall())
      return true;
    if (event.key.key == SDLK_H && isNsbActive()) {
      impl_->dialogueHidden = !impl_->dialogueHidden;
      return true;
    }
    if (Kotonoha::InputMapper::isBacklogKey(event.key.key) && impl_->backlog) {
      impl_->backlog->toggle();
      return true;
    }
    if (Kotonoha::InputMapper::isBackKey(event.key.key)) {
      if (impl_->pauseMenu) {
        impl_->pauseMenu->open();
        return true;
      }
      return handleBackAction();
    }
    if (event.key.key == SDLK_F5) {
      saveGame((Kotonoha::saveDirectory() / "n2system_quick.n2sv").string());
      return true;
    }
    if (event.key.key == SDLK_F6) {
      loadGame((Kotonoha::saveDirectory() / "n2system_quick.n2sv").string());
      return true;
    }
    if (Kotonoha::InputMapper::isConfirmKey(event.key.key)) {
      return handleAdvanceAction();
    }
  }

  if (event.type == SDL_EVENT_KEY_DOWN &&
      Kotonoha::InputMapper::isSkipHoldKey(event.key.key)) {
    return handleAdvanceAction();
  }

  if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
      event.button.button == SDL_BUTTON_LEFT) {
    return handleAdvanceAction();
  }
  return Runtime::onEvent(event);
}

bool N2Runtime::handleAdvanceAction() {
  if (impl_->ponscripter)
    return impl_->ponscripter->handleAdvanceAction();
  if (isNsbActive())
    return impl_->nsbVm->advance();
  return vm_.advance();
}

bool N2Runtime::advanceStoryTime(double seconds) {
  if (impl_->ponscripter)
    return impl_->ponscripter->advanceStoryTime(seconds);
  if (isNsbActive()) {
    impl_->nsbVm->update(static_cast<float>(seconds));
    return true;
  }
  vm_.update(static_cast<float>(seconds));
  return true;
}

void N2Runtime::saveGame(const std::string &path) {
  if (impl_->ponscripter) {
    impl_->ponscripter->saveGame(path);
    return;
  }
  try {
    const auto saveData =
        isNsbActive() ? impl_->nsbVm->saveState() : vm_.saveState();
    const auto bytes = SaveStateCodec::serializeBinary(saveData);
    std::string error;
    if (!Kotonoha::Filesystem::writeBinaryFileAtomically(
            std::filesystem::path(path), bytes, &error))
      SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "N2System: save %s failed: %s",
                  path.c_str(), error.c_str());
  } catch (const std::exception &error) {
    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                "N2System: cannot serialize save %s: %s", path.c_str(),
                error.what());
  }
}

void N2Runtime::loadGame(const std::string &path) {
  if (impl_->ponscripter) {
    impl_->ponscripter->loadGame(path);
    return;
  }
  try {
    auto bytes = Kotonoha::Filesystem::readLocalFile(path);
    SaveData loaded;
    if (!SaveStateCodec::deserializeBinary(bytes, loaded)) {
      SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                  "N2System: rejected truncated/corrupted save %s",
                  path.c_str());
      return;
    }
    std::string restoreError;
    const bool restored =
        isNsbActive() ? impl_->nsbVm->loadState(loaded, &restoreError)
                      : vm_.loadState(loaded);
    if (!restored)
      SDL_LogWarn(
          SDL_LOG_CATEGORY_APPLICATION,
          "N2System: save %s references missing or invalid script state%s%s",
          path.c_str(), restoreError.empty() ? "" : ": ",
          restoreError.c_str());
  } catch (const std::exception &error) {
    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION,
                "N2System: cannot load save %s: %s", path.c_str(),
                error.what());
  }
}

std::string N2Runtime::debugNode() const {
  if (impl_->ponscripter)
    return impl_->ponscripter->debugNode();
  if (isNsbActive()) {
    const auto p = impl_->nsbVm->currentScriptPath();
    return p.empty() ? std::string{} : "n2 | nsb " + p;
  }
  const auto chapter = vm_.currentChapter();
  return chapter.empty() ? std::string{}
                         : "n2 | chapter " + std::string(chapter);
}

std::size_t N2Runtime::predictivePosition() const {
  return !isNsbActive() && !impl_->ponscripter ? vm_.predictivePosition() : 0;
}

std::optional<std::vector<std::string>> N2Runtime::predictiveAssets() const {
  if (isNsbActive() || impl_->ponscripter || !assets_)
    return std::nullopt;
  std::vector<std::string> files;
  for (const auto &path : vm_.predictiveImages()) {
    auto id = assets_->indexedLooseAssetId(path);
    if (!id.empty() && std::find(files.begin(), files.end(), id) == files.end())
      files.push_back(std::move(id));
  }
  if (files.empty() && !vm_.hasPendingChoice())
    return std::nullopt;
  return files;
}

std::string N2Runtime::dialogueText() const {
  if (impl_->ponscripter)
    return impl_->ponscripter->dialogueText();
  if (isNsbActive())
    return std::string(impl_->nsbVm->dialogueSystem().fullText());
  return std::string(vm_.dialogueSystem().fullText());
}

std::string N2Runtime::dialogueSpeaker() const {
  if (impl_->ponscripter)
    return impl_->ponscripter->dialogueSpeaker();
  if (isNsbActive())
    return std::string(impl_->nsbVm->dialogueSystem().speaker());
  return std::string(vm_.dialogueSystem().speaker());
}

std::vector<Kotonoha::DebugNode> N2Runtime::debugNodes() const {
  if (impl_->ponscripter)
    return impl_->ponscripter->debugNodes();
  if (isNsbActive() && assets_) {
    std::vector<Kotonoha::DebugNode> nodes;
    for (const auto &asset : assets_->listAsset("nss/")) {
      if (asset.size() > 4 && asset.compare(asset.size() - 4, 4, ".nsb") == 0) {
        nodes.push_back({"n2 | nsb " + asset, asset, {asset}});
      }
    }
    return nodes;
  }
  std::vector<Kotonoha::DebugNode> nodes;
  for (const auto &chapter : impl_->nativeIndex.chapters()) {
    Kotonoha::DebugNode node{
        "n2 | chapter " + chapter.name, "Chapter " + chapter.name, {}};
    if (!impl_->nativeScriptId.empty())
      node.assets.push_back(impl_->nativeScriptId);
    if (vm_.currentChapter() == chapter.name) {
      for (const auto &name : vm_.sceneGraph().renderOrder()) {
        const auto *entity = vm_.sceneGraph().findEntity(name);
        if (entity && !entity->imagePath.empty() && assets_ &&
            assets_->contains(entity->imagePath))
          node.assets.push_back(entity->imagePath);
      }
      const auto voice = std::string(vm_.dialogueSystem().voicePath());
      if (!voice.empty() && assets_ && assets_->contains(voice))
        node.assets.push_back(voice);
    }
    nodes.push_back(std::move(node));
    for (const auto &label : chapter.labels) {
      Kotonoha::DebugNode entry{
          "n2 | chapter " + chapter.name + " | label " + label.name,
          "Label " + label.name + " (line " + std::to_string(label.line) + ")",
          {}};
      if (!impl_->nativeScriptId.empty())
        entry.assets.push_back(impl_->nativeScriptId);
      nodes.push_back(std::move(entry));
    }
  }
  return nodes;
}

void N2Runtime::debugJumpToNode(const std::string &id) {
  if (impl_->ponscripter) {
    impl_->ponscripter->debugJumpToNode(id);
    return;
  }
  if (isNsbActive()) {
    constexpr std::string_view nsbPrefix = "n2 | nsb ";
    if (id.compare(0, nsbPrefix.size(), nsbPrefix) == 0) {
      const auto scriptPath = id.substr(nsbPrefix.size());
      if (impl_->nsbVm->jumpToScript(scriptPath, "chapter.main")) {
        impl_->choiceActive = false;
        SetState(Kotonoha::GameState::Gameplay);
        return;
      }
    }
    throw std::invalid_argument("Unknown N2System NSB debug node: " + id);
  }
  constexpr std::string_view prefix = "n2 | chapter ";
  constexpr std::string_view labelSep = " | label ";
  if (id.compare(0, prefix.size(), prefix) != 0)
    throw std::invalid_argument("Unknown N2System debug node: " + id);
  const std::string_view body(id.data() + prefix.size(),
                              id.size() - prefix.size());
  const auto labelAt = body.find(labelSep);
  const auto chapterName = body.substr(0, labelAt);
  const auto *chapter = impl_->nativeIndex.findChapter(chapterName);
  if (!chapter)
    throw std::invalid_argument("Unknown N2System chapter: " + id);
  const auto label = labelAt == std::string_view::npos
                         ? std::string_view{}
                         : body.substr(labelAt + labelSep.size());
  // Reject all unknown targets *before* resetting the VM state.
  if (labelAt != std::string_view::npos &&
      (label.empty() || !chapter->findLabel(label)))
    throw std::invalid_argument("Unknown N2System label: " + id);
  if (vm_.currentChapter() != chapterName || label.empty())
    vm_.loadScript(impl_->nativeScript, chapterName, true);
  if (!label.empty() && !vm_.debugJumpToLabel(label))
    throw std::logic_error("N2System validated label jump failed");
  impl_->choiceActive = false;
  SetState(Kotonoha::GameState::Gameplay);
}

void N2Runtime::debugRestartScene() {
  if (impl_->ponscripter) {
    impl_->ponscripter->debugRestartScene();
    return;
  }
  debugJumpToNode(debugNode());
}

int N2Runtime::translationRoute() const {
  if (impl_->ponscripter)
    return impl_->ponscripter->translationRoute();
  const auto current = vm_.currentChapter();
  const auto &chapters = impl_->nativeIndex.chapters();
  for (std::size_t i = 0; i < chapters.size(); ++i)
    if (chapters[i].name == current)
      return static_cast<int>(i);
  return -1;
}

std::vector<int> N2Runtime::translationRoutes() const {
  if (impl_->ponscripter)
    return impl_->ponscripter->translationRoutes();
  std::vector<int> result;
  for (std::size_t i = 0; i < impl_->nativeIndex.chapters().size(); ++i)
    result.push_back(static_cast<int>(i));
  return result;
}

Kotonoha::Translation::SourceTexts N2Runtime::translationSources() const {
  if (impl_->ponscripter)
    return impl_->ponscripter->translationSources();
  // The standalone NsScript catalog uses real argument positions and ignores
  // audio filenames, control IDs and comments without executing the VM.
  return ExtractTranslationTexts(impl_->nativeIndex, impl_->nativeScript);
}

std::vector<std::string> N2Runtime::activeTranslationKeys() const {
  if (impl_->ponscripter)
    return impl_->ponscripter->activeTranslationKeys();
  std::vector<std::string> keys;
  const auto append = [&](const std::string &value) {
    if (!value.empty() &&
        std::find(keys.begin(), keys.end(), value) == keys.end())
      keys.push_back(value);
  };
  const auto &dlg =
      isNsbActive() ? impl_->nsbVm->dialogueSystem() : vm_.dialogueSystem();
  append(std::string(dlg.speaker()));
  append(std::string(dlg.fullText()));
  if (!isNsbActive() && vm_.hasPendingChoice())
    for (const auto &value : vm_.pendingChoiceOptions())
      append(value);
  return keys;
}

std::vector<Kotonoha::DebugAudioAsset> N2Runtime::debugSceneAudio() {
  if (impl_->ponscripter)
    return impl_->ponscripter->debugSceneAudio();
  const auto &dialogue =
      isNsbActive() ? impl_->nsbVm->dialogueSystem() : vm_.dialogueSystem();
  if (dialogue.voicePath().empty())
    return {};
  return {{std::string(dialogue.voicePath()), std::string(dialogue.speaker()),
           std::string(dialogue.fullText())}};
}

std::optional<Kotonoha::AudioClip>
N2Runtime::debugOriginalAudio(const std::string &id) {
  if (impl_->ponscripter)
    return impl_->ponscripter->debugOriginalAudio(id);
  return std::nullopt;
}

void N2Runtime::debugOverlayAssetChanged(const std::string &id) {
  if (impl_->ponscripter)
    impl_->ponscripter->debugOverlayAssetChanged(id);
  else if (assets_)
    assets_->clearCache();
}

} // namespace N2System
