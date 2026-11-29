#pragma once

#include <Kotonoha/Filesystem/StoragePaths.hpp>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace Kotonoha::Integrations {

// Default Discord Application ID registered for Kotonoha. Individual game
// runtimes may supply their own registered ID via Runtime::presenceDescriptor().
inline constexpr const char *kDefaultDiscordApplicationId =
    "1576311973816049664";

// Global opt-out shared by the system settings and the debug menu. Sessions
// observe it on their worker and disconnect/reconnect without a restart.
inline std::atomic<bool> &richPresenceEnabled() noexcept {
  static std::atomic<bool> enabled{true};
  return enabled;
}
inline void setRichPresencePreference(bool enabled);

// Single owner of the opt-in: update the in-process flag and the shared file
// so every frontend and detached host observes the same decision.
inline void setRichPresenceEnabled(bool enabled) {
  richPresenceEnabled().store(enabled, std::memory_order_release);
  setRichPresencePreference(enabled);
}

inline std::atomic<std::uint64_t> &richPresencePreferenceGeneration() noexcept {
  static std::atomic<std::uint64_t> generation{0};
  return generation;
}

enum class RichPresencePreferenceState { Missing, Off, On };

inline RichPresencePreferenceState
readRichPresencePreferenceFile(const std::filesystem::path &path) noexcept {
  try {
    if (path.empty())
      return RichPresencePreferenceState::Missing;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec) || ec)
      return RichPresencePreferenceState::Missing;
    std::ifstream file(path, std::ios::binary);
    if (!file.is_open())
      return RichPresencePreferenceState::Missing;
    char bytes[5]{};
    file.read(bytes, sizeof(bytes));
    const auto count = file.gcount();
    if (file.eof() && count == 3 && bytes[0] == 'o' && bytes[1] == 'n' &&
        bytes[2] == '\n')
      return RichPresencePreferenceState::On;
    if (file.eof() && count == 4 && bytes[0] == 'o' && bytes[1] == 'f' &&
        bytes[2] == 'f' && bytes[3] == '\n')
      return RichPresencePreferenceState::Off;
    return RichPresencePreferenceState::Off;
  } catch (...) {
    return RichPresencePreferenceState::Missing;
  }
}

// Persisted opt-in shared by native launchers, detached game hosts and game
// processes. Uses the un-isolated launcher Documents directory so per-game
// KOTONOHA_USER_DATA_DIR save isolation never hides the user's setting.
inline std::filesystem::path richPresencePreferencePath(bool create = false) {
  return Kotonoha::sharedDocumentsDirectory("me.hirameki.kotonoha", create) /
         "discord-presence.txt";
}

inline RichPresencePreferenceState richPresencePreferenceState() noexcept {
  try {
    return readRichPresencePreferenceFile(richPresencePreferencePath(false));
  } catch (...) {
    return RichPresencePreferenceState::Missing;
  }
}

// Sampled preference state. Readers never touch the filesystem; RichPresence's
// worker refreshes the sample on its heartbeat, and writers refresh it eagerly.
inline std::atomic<int> &richPresencePreferenceCache() noexcept {
  static std::atomic<int> state{-1}; // -1 == not sampled yet
  return state;
}

inline std::atomic<std::uint64_t> &richPresencePreferenceCacheTime() noexcept {
  static std::atomic<std::uint64_t> ms{0};
  return ms;
}

inline std::uint64_t richPresenceNowMs() noexcept {
  using namespace std::chrono;
  return static_cast<std::uint64_t>(
      duration_cast<milliseconds>(steady_clock::now().time_since_epoch())
          .count());
}

inline void refreshRichPresencePreferenceCache(bool force = false) noexcept {
  const auto now = richPresenceNowMs();
  const auto last =
      richPresencePreferenceCacheTime().load(std::memory_order_acquire);
  if (!force && last != 0 && now >= last && now - last < 1000)
    return;
  richPresencePreferenceCache().store(
      static_cast<int>(richPresencePreferenceState()),
      std::memory_order_release);
  richPresencePreferenceCacheTime().store(now, std::memory_order_release);
}

inline RichPresencePreferenceState cachedRichPresencePreference() noexcept {
  const int value = richPresencePreferenceCache().load(std::memory_order_acquire);
  if (value < 0)
    return RichPresencePreferenceState::Missing;
  return static_cast<RichPresencePreferenceState>(value);
}

inline bool richPresencePreferenceEnabled() noexcept {
  refreshRichPresencePreferenceCache();
  return cachedRichPresencePreference() == RichPresencePreferenceState::On;
}

inline bool richPresenceActive() noexcept {
  // The shared persisted preference is authoritative; a process-local flag
  // must never veto an external re-enable.
  return richPresencePreferenceEnabled();
}

inline void setRichPresencePreference(bool enabled) {
  Kotonoha::writeTextFileAtomically(richPresencePreferencePath(true).string(),
                                    enabled ? "on\n" : "off\n");
  richPresencePreferenceGeneration().fetch_add(1, std::memory_order_release);
  refreshRichPresencePreferenceCache(true);
}

inline std::string sanitizePresenceText(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  for (unsigned char ch : text) {
    if (ch < 0x20 || ch == 0x7f)
      continue;
    if (ch == '/' || ch == '\\') {
      out.push_back(' ');
      continue;
    }
    out.push_back(static_cast<char>(ch));
  }
  while (!out.empty() && out.front() == ' ')
    out.erase(out.begin());
  while (!out.empty() && out.back() == ' ')
    out.pop_back();
  constexpr std::size_t kMaxBytes = 128;
  if (out.size() > kMaxBytes) {
    std::size_t limit = kMaxBytes;
    while (limit > 0 &&
           (static_cast<unsigned char>(out[limit]) & 0xC0) == 0x80)
      --limit;
    out.resize(limit);
  }
  return out;
}

// Game-provided, sanitized identity for the Engine-owned presence session.
// Games only supply the data; session lifetime and IPC live in KotonohaEngine.
struct PresenceDescriptor {
  std::string applicationId;
  std::string largeImage;
  std::string name;
};

// A transport runs exclusively on its session's worker. All calls must have
// bounded latency. Only player-facing, sanitized strings belong here.
class PresenceTransport {
public:
  virtual ~PresenceTransport() = default;
  virtual bool connect() = 0;
  virtual bool healthy() = 0;
  virtual bool publish(const std::string &details, const std::string &state,
                       std::int64_t start) = 0;
  virtual void clear() = 0;
  virtual void close() noexcept = 0;
};

bool desktopPresenceAvailable() noexcept;
std::unique_ptr<PresenceTransport> discordDesktop(std::string applicationId,
                                                  std::string largeImage, std::string largeText = {});

#ifdef KOTONOHA_ANDROID_DISCORD_RPC
bool androidPresenceAvailable() noexcept;
std::unique_ptr<PresenceTransport> discordAndroid(std::string applicationId,
                                                  std::string largeImage,
                                                  std::string applicationName);
#endif

inline bool platformPresenceAvailable() noexcept {
#ifdef KOTONOHA_ANDROID_DISCORD_RPC
  return androidPresenceAvailable();
#else
  return desktopPresenceAvailable();
#endif
}

inline std::unique_ptr<PresenceTransport> discordPlatform(
    std::string applicationId, std::string largeImage,
    std::string applicationName = {}) {
#ifdef KOTONOHA_ANDROID_DISCORD_RPC
  return discordAndroid(std::move(applicationId), std::move(largeImage),
                        std::move(applicationName));
#else
  (void)applicationName;
  return discordDesktop(std::move(applicationId), std::move(largeImage));
#endif
}

class RichPresence final {
public:
  using Duration = std::chrono::milliseconds;
  struct Timing {
    Duration interval{5000};
    Duration retry{1000};
    Duration maxRetry{60000};
    Duration heartbeat{1000};
  };

  // Curated, player-facing activity states. Games may omit setDetails()
  // and set the state only; the game name is always published as details.
  enum class State { Menu, Loading, Gameplay };

  RichPresence(std::unique_ptr<PresenceTransport>, std::int64_t start, Timing,
               std::string gameName = {});
  ~RichPresence();
  void setDetails(std::string details);
  void setState(State state) noexcept;

  // Install a preference probe executed on the worker's heartbeat turn.
  // EnginePresence uses it so the render thread never stats/reads files.
  void setPreferenceSampler(std::function<bool()> sampler) {
    std::lock_guard<std::mutex> lock(samplerMutex_);
    sampler_ = std::move(sampler);
    preferenceSampled_.store(false, std::memory_order_release);
  }
  bool hasPreferenceSample() const noexcept {
    return preferenceSampled_.load(std::memory_order_acquire);
  }
  bool preferenceAllowed() const noexcept {
    return preferenceAllowed_.load(std::memory_order_acquire);
  }

private:
  void run() noexcept;
  std::unique_ptr<PresenceTransport> transport_;
  const std::int64_t start_;
  const Timing timing_;
  std::mutex mutex_;
  std::condition_variable changed_;
  std::string gameName_;
  std::string desired_;
  State state_ = State::Gameplay;
  bool stopping_ = false;
  std::thread worker_;
  std::mutex samplerMutex_;
  std::function<bool()> sampler_;
  std::atomic<bool> preferenceSampled_{false};
  std::atomic<bool> preferenceAllowed_{false};
};

// Engine-owned wrapper: games only supply identity/details, the library owns
// the IPC session lifetime and the shared opt-in.
class EnginePresence final {
public:
  EnginePresence() = default;
  EnginePresence(const EnginePresence &) = delete;
  EnginePresence &operator=(const EnginePresence &) = delete;
  ~EnginePresence() { session_.reset(); }

  // Called once per Engine iteration. Lazily opens/closes the session from the
  // shared preference and publishes only curated game-provided text.
  void update(const PresenceDescriptor &descriptor, std::string_view details,
              RichPresence::State state = RichPresence::State::Gameplay,
              const std::filesystem::path &fallbackSettingsPath = {}) {
    if (!richPresenceEnabled().load(std::memory_order_acquire) ||
        !isPreferenceAllowed(fallbackSettingsPath)) {
      resetSession();
      return;
    }

    std::string appId = descriptor.applicationId;
    if (appId.empty())
      appId = kDefaultDiscordApplicationId;
    if (appId == kDefaultDiscordApplicationId) {
      if (const char *overrideId = std::getenv("KOTONOHA_DISCORD_APP_ID");
          overrideId && *overrideId)
        appId = overrideId;
    }
    if (appId.empty()) {
      resetSession();
      return;
    }

    const std::string gameName = sanitizePresenceText(descriptor.name);
    const std::string detailText = sanitizePresenceText(details);
    if (gameName.empty() && detailText.empty()) {
      resetSession();
      return;
    }

    if (!session_ || applicationId_ != appId || gameName_ != gameName ||
        largeImage_ != descriptor.largeImage) {
      if (!platformPresenceAvailable()) {
        resetSession();
        return;
      }
      auto transport = discordPlatform(appId, descriptor.largeImage, gameName);
      if (!transport) {
        resetSession();
        return;
      }
      session_ = std::make_unique<RichPresence>(
          std::move(transport), std::time(nullptr), RichPresence::Timing{},
          gameName);
      // The fallback discord-presence.txt probe runs on RichPresence's
      // worker, so update() below stays lock-free and disk-free.
      session_->setPreferenceSampler([fallbackSettingsPath] {
        // Runs on the RichPresence worker: refresh both the global sample
        // (for UI readers) and the fallback-file decision used by Engine.
        refreshRichPresencePreferenceCache(true);
        const auto shared = cachedRichPresencePreference();
        if (shared == RichPresencePreferenceState::On)
          return true;
        if (shared == RichPresencePreferenceState::Missing &&
            !fallbackSettingsPath.empty())
          return readRichPresencePreferenceFile(
                     fallbackSettingsPath.parent_path() /
                     "discord-presence.txt") ==
                 RichPresencePreferenceState::On;
        return false;
      });
      applicationId_ = std::move(appId);
      gameName_ = gameName;
      largeImage_ = descriptor.largeImage;
      sentDetails_.clear();
      hasSentState_ = false;
    }
    if (!detailText.empty() && detailText != sentDetails_) {
      session_->setDetails(detailText);
      sentDetails_ = detailText;
    }
    if (!hasSentState_ || state != sentState_) {
      session_->setState(state);
      sentState_ = state;
      hasSentState_ = true;
    }
  }

private:
  void resetSession() {
    session_.reset();
    applicationId_.clear();
    gameName_.clear();
    largeImage_.clear();
    sentDetails_.clear();
    hasSentState_ = false;
  }

  bool isPreferenceAllowed(
      const std::filesystem::path &fallbackSettingsPath) noexcept {
    if (session_ && session_->hasPreferenceSample())
      return session_->preferenceAllowed();
    const auto shared = cachedRichPresencePreference();
    if (shared == RichPresencePreferenceState::On)
      return true;
    // Nothing on disk is read here. When the shared preference is absent we
    // optimistically allow a session so its worker can sample the fallback
    // file; the worker disconnects it on the next heartbeat if it says "off".
    return shared == RichPresencePreferenceState::Missing &&
           !fallbackSettingsPath.empty() &&
           richPresenceEnabled().load(std::memory_order_acquire);
  }

  std::unique_ptr<RichPresence> session_;
  std::string applicationId_;
  std::string gameName_;
  std::string largeImage_;
  std::string sentDetails_;
  RichPresence::State sentState_ = RichPresence::State::Gameplay;
  bool hasSentState_ = false;
};

} // namespace Kotonoha::Integrations
