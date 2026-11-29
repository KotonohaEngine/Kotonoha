#pragma once

#include <Kotonoha/Prefetch/Backend.hpp>

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <utility>

namespace Kotonoha::Prefetch {

// Native counterpart to WasmBackend. A bounded worker drains predicted node
// IDs and hands them to a caller-supplied warmer (typically AssetProvider's
// decoded-surface staging cache). The queue is bounded so a long prediction
// plan can never grow without limit, and the warmer always runs off the
// render thread. Disabled under Emscripten, where WasmBackend owns dispatch.
class NativeBackend final : public Backend {
public:
  using Warmer = std::function<void(const NodeId &)>;

  explicit NativeBackend(Warmer warmer = {}, std::size_t maxPending = 8);
  ~NativeBackend() override;

  bool enabled() const noexcept override;
  void beginDispatch() noexcept override {}
  void prefetch(const NodeId &id) override;
  void endDispatch() noexcept override {}

  std::size_t pending() const noexcept;
  void setWarmer(Warmer warmer);

private:
#ifndef __EMSCRIPTEN__
  void run();

  Warmer warmer_;
  mutable std::mutex mutex_;
  std::condition_variable cv_;
  std::deque<NodeId> queue_;
  std::thread worker_;
  std::size_t maxPending_ = 8;
  bool stopping_ = false;
#endif
};

} // namespace Kotonoha::Prefetch
