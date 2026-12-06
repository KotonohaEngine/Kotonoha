#include "SchoolDaysDiscordPresence.hpp"
#include "SchoolDaysPresencePreference.hpp"
#include "SchoolDaysRuntime.hpp"

#include <Kotonoha/Filesystem/StoragePaths.hpp>

#include <ctime>

namespace SchoolDays {
void DiscordPresence::start(const std::filesystem::path &settingsPath) noexcept {
  using namespace Kotonoha::Integrations;
  try {
    // The game owns its per-profile opt-in; the native launcher shares one
    // global opt-in across detached hosts. Either one enables the session.
    const bool gameOptIn = readPresencePreference(settingsPath);
    const bool launcherOptIn = richPresencePreferenceEnabled();
    if (!platformPresenceAvailable() || (!gameOptIn && !launcherOptIn))
      return;
    // The application icon is already registered. A separate presence asset
    // key is not confirmed; do not send an unregistered large_image key.
    auto transport =
        discordPlatform("1575710571171684434", {}, "School Days HQ");
    session_ = std::make_unique<RichPresence>(
        std::move(transport), std::time(nullptr), RichPresence::Timing{},
        "School Days HQ");
    session_->setState(RichPresence::State::Loading);
  } catch (...) {
    // Presence is optional, including on hosts unable to create a worker.
  }
}

void DiscordPresence::update(Runtime &runtime) noexcept {
  if (!session_)
    return;
  try {
    using State = Kotonoha::Integrations::RichPresence::State;
    switch (runtime.GetState()) {
    case Kotonoha::GameState::Splash:
      session_->setState(State::Loading);
      break;
    case Kotonoha::GameState::Menu:
      session_->setState(State::Menu);
      break;
    case Kotonoha::GameState::Gameplay:
      session_->setState(State::Gameplay);
      break;
    }
    // The resolver returns catalog strings with static lifetime.
    const auto details = runtime.presenceDetails();
    if (last_ != details) {
      session_->setDetails(std::string(details));
      last_ = details;
    }
  } catch (...) {
    session_.reset();
  }
}
} // namespace SchoolDays
