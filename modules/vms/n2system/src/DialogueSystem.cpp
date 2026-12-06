// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <N2System/DialogueSystem.hpp>
#include <algorithm>
#include <cmath>
#include <utility>

namespace N2System {

void DialogueSystem::rebuildCharacterBoundaries() {
  characterEnds_.clear();
  characterEnds_.reserve(text_.size());
  const auto byte = [this](std::size_t i) {
    return static_cast<unsigned char>(text_[i]);
  };
  for (std::size_t i = 0; i < text_.size();) {
    const auto c = byte(i);
    std::size_t width = c >= 0xc2 && c <= 0xdf ? 2 :
                        c >= 0xe0 && c <= 0xef ? 3 :
                        c >= 0xf0 && c <= 0xf4 ? 4 : 1;
    if (width > text_.size() - i)
      width = 1;
    if (width > 1) {
      for (std::size_t j = 1; j < width; ++j) {
        if ((byte(i + j) & 0xc0) != 0x80) {
          width = 1;
          break;
        }
      }
      // Reject overlong encodings, surrogates and values above U+10FFFF.
      if (width > 1 &&
          ((c == 0xe0 && byte(i + 1) < 0xa0) ||
           (c == 0xed && byte(i + 1) >= 0xa0) ||
           (c == 0xf0 && byte(i + 1) < 0x90) ||
           (c == 0xf4 && byte(i + 1) >= 0x90)))
        width = 1;
    }
    i += width;
    characterEnds_.push_back(i);
  }
}

void DialogueSystem::setTypewriterSpeed(float charsPerSec) {
  if (!std::isfinite(charsPerSec))
    return;
  typewriterSpeed_ = std::max(0.0f, charsPerSec);
  // Changing speed must not rewind or jump the currently revealed text.
  typewriterElapsed_ = typewriterSpeed_ > 0.0f
      ? static_cast<float>(visibleCharCount_) / typewriterSpeed_ : 0.0f;
}

void DialogueSystem::setDialogue(std::string_view speaker,
                                 std::string_view text,
                                 std::string_view voicePath) {
  speaker_ = std::string(speaker);
  text_ = std::string(text);
  rebuildCharacterBoundaries();
  voicePath_ = std::string(voicePath);

  visibleCharCount_ = 0;
  typewriterElapsed_ = 0.0f;
  isTyping_ = !text_.empty();
  isWaitingForKey_ = false;

  if (!text_.empty()) {
    backlog_.push_back({speaker_, text_, voicePath_});
    if (backlog_.size() > 500)
      backlog_.erase(backlog_.begin());
  }
}

void DialogueSystem::appendBacklog(std::string_view text) {
  if (text.empty()) return;
  // The host already logs the active dialogue; avoid duplicate native entries.
  if (!backlog_.empty() && text == text_ &&
      backlog_.back().text == text && backlog_.back().speaker == speaker_ &&
      backlog_.back().voicePath == voicePath_)
    return;
  if (text == text_)
    backlog_.push_back({speaker_, std::string(text), voicePath_});
  else
    backlog_.push_back({{}, std::string(text), {}});
  if (backlog_.size() > 500) backlog_.erase(backlog_.begin());
}

void DialogueSystem::restore(std::string speaker, std::string text,
                             std::string voice,
                             std::vector<DialogueBacklogEntry> backlog,
                             std::size_t visibleChars, float charsPerSecond,
                             bool typing, bool waiting) {
  speaker_ = std::move(speaker);
  text_ = std::move(text);
  rebuildCharacterBoundaries();
  voicePath_ = std::move(voice);
  if (backlog.size() > 500)
    backlog.erase(backlog.begin(), backlog.end() - 500);
  backlog_ = std::move(backlog);
  // Legacy completed saves stored UTF-8 byte length; clamp that value.
  visibleCharCount_ = std::min(visibleChars, totalCharCount());
  typewriterSpeed_ = 30.0f;
  setTypewriterSpeed(charsPerSecond);
  isTyping_ = typing && visibleCharCount_ < totalCharCount();
  isWaitingForKey_ = waiting;
}

void DialogueSystem::clearDialogue() {
  speaker_.clear();
  text_.clear();
  characterEnds_.clear();
  typewriterElapsed_ = 0.0f;
  voicePath_.clear();
  visibleCharCount_ = 0;
  isTyping_ = false;
  isWaitingForKey_ = false;
}

void DialogueSystem::finishTyping() {
  visibleCharCount_ = totalCharCount();
  isTyping_ = false;
}

void DialogueSystem::setWaitKey() {
  finishTyping();
  isWaitingForKey_ = true;
}

bool DialogueSystem::advance() {
  if (isTyping_) {
    finishTyping();
    return true;
  }
  if (isWaitingForKey_) {
    isWaitingForKey_ = false;
    return true;
  }
  return false;
}

void DialogueSystem::update(float dtSeconds) {
  if (!isTyping_ || typewriterSpeed_ <= 0.0f ||
      !std::isfinite(dtSeconds) || dtSeconds <= 0.0f)
    return;
  typewriterElapsed_ += dtSeconds;
  const double count = static_cast<double>(typewriterElapsed_) * typewriterSpeed_;
  if (count >= static_cast<double>(totalCharCount())) {
    finishTyping();
  } else {
    visibleCharCount_ = std::max(visibleCharCount_, static_cast<std::size_t>(count));
  }
}

std::string DialogueSystem::visibleText() const {
  if (visibleCharCount_ == 0)
    return {};
  if (visibleCharCount_ >= totalCharCount())
    return text_;
  return text_.substr(0, characterEnds_[visibleCharCount_ - 1]);
}

} // namespace N2System
