#include <Kotonoha/Prefetch/NativeBackend.hpp>

#include <SDL3/SDL_log.h>

#include <exception>

namespace Kotonoha::Prefetch {

#ifndef __EMSCRIPTEN__
NativeBackend::NativeBackend(Warmer warmer, std::size_t maxPending)
    : warmer_(std::move(warmer)), maxPending_(maxPending) {
  worker_ = std::thread(&NativeBackend::run, this);
}

NativeBackend::~NativeBackend() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stopping_ = true;
  }
  cv_.notify_all();
  if (worker_.joinable())
    worker_.join();
}

bool NativeBackend::enabled() const noexcept { return true; }

void NativeBackend::prefetch(const NodeId &id) {
  if (id.empty())
    return;
  std::lock_guard<std::mutex> lock(mutex_);
  if (stopping_ || queue_.size() >= maxPending_)
    return;
  queue_.push_back(id);
  cv_.notify_one();
}

std::size_t NativeBackend::pending() const noexcept {
  std::lock_guard<std::mutex> lock(mutex_);
  return queue_.size();
}

void NativeBackend::setWarmer(Warmer warmer) {
  std::lock_guard<std::mutex> lock(mutex_);
  warmer_ = std::move(warmer);
}

void NativeBackend::run() {
  for (;;) {
    NodeId id;
    Warmer warmer;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
      if (stopping_ && queue_.empty())
        return;
      id = std::move(queue_.front());
      queue_.pop_front();
      warmer = warmer_;
    }
    if (!warmer)
      continue;
    try {
      warmer(id);
    } catch (const std::exception &error) {
      SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                   "Native prefetch failed for %s: %s", id.c_str(),
                   error.what());
    } catch (...) {
      SDL_LogDebug(SDL_LOG_CATEGORY_APPLICATION,
                   "Native prefetch failed for %s", id.c_str());
    }
  }
}
#else
NativeBackend::NativeBackend(Warmer, std::size_t) {}
NativeBackend::~NativeBackend() = default;
bool NativeBackend::enabled() const noexcept { return false; }
void NativeBackend::prefetch(const NodeId &) {}
std::size_t NativeBackend::pending() const noexcept { return 0; }
void NativeBackend::setWarmer(Warmer) {}
#endif

} // namespace Kotonoha::Prefetch
