#pragma once

#include <Kotonoha/components/SubtitleScene.hpp>
#include <atomic>
#include <condition_variable>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <thread>

namespace Kotonoha {

// Node/event-relative subtitles shared by native interpreters and VN scripts.
// A file for the full active node takes precedence; a node-only file is the
// fallback for runtimes whose active node includes an event/position suffix.
class ForcedSubtitleRenderer final : public SubtitleScene {
  std::filesystem::path sourceDirectory_;
  std::filesystem::path localeDirectory_;
  std::string locale_;
  std::map<std::string, std::filesystem::path> subtitleCache;
  std::map<std::string, std::filesystem::path> legacySubtitleCache;
  std::map<std::string,
           std::map<std::string, std::filesystem::path>> dumpedSubtitles;
  std::filesystem::path activeFile;
  std::string lastLoadedNodeId;
  bool useNodeClock = false;
  // The recursive forced_subtitles/ walk runs on a background thread created
  // at construction so the first gameplay node never pays for it.
  mutable std::mutex cacheMutex_;
  std::condition_variable cacheCv_;
  std::thread cacheThread_;
  std::atomic<bool> cacheReady_{false};
  std::atomic<std::uint64_t> cacheGeneration_{0};
  std::uint64_t appliedGeneration_ = 0;
  void buildSubtitleCache();
  // Thread entry point: never let a filesystem/directory exception escape a
  // std::thread (that would terminate the process).
  void indexSubtitlesSafely();
  bool cacheIsReady() const noexcept {
    return cacheReady_.load(std::memory_order_acquire);
  }
  static std::string fileName(const std::string &nodeId);

public:
  explicit ForcedSubtitleRenderer(
      Engine &engine,
      const std::filesystem::path &explicitDirectory = {});
  ~ForcedSubtitleRenderer() override;
  // BCP-47 language/region identifier, e.g. pt-BR, ru or zh-CN. An empty
  // selection uses the original English root directory. Explicit "en" prefers
  // the English subdirectory, then its legacy root files. Other languages
  // never inherit root subtitles.
  void setLocale(const std::string &locale);
  const std::string &locale() const { return locale_; }
  void updateForActiveNode();
  void loadForNode(const std::string &nodeId);
  void reload();
  const std::filesystem::path &sourceDirectory() const { return sourceDirectory_; }
  const std::filesystem::path &activePath() const { return activeFile; }
  std::filesystem::path dumpForActiveNode();
};

} // namespace Kotonoha
