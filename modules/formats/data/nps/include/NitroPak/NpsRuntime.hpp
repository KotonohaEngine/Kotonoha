// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <NitroPak/NpsScript.hpp>

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace NitroPak {

// Neutral execution state for one NPS script. Platform-independent: the caller
// decides how long a wait lasts and how a background or dialogue is presented.
class NpsRuntime {
public:
  enum class StepKind {
    End,
    Background,
    Clear,
    Transition,
    Bgm,
    External,
    Wait,
    Choice,
    Text
  };

  struct Step {
    StepKind kind = StepKind::End;
    std::string text;
    std::string parameter; // background src, transition effect, BGM id
  };

  void load(std::vector<NpsCommand> commands);

  // Consumes statements until a presentation boundary is reached. Repeated
  // calls resume after the previous boundary.
  Step advance();

  // Consecutive CHOICE statements collected by the last Choice step.
  const std::vector<NpsCommand> &choices() const noexcept { return choices_; }
  // Resolves HREF to a MARKER, sets $selected_choice and resumes there.
  // Returns the destination label (empty when unresolved).
  std::string select(std::size_t index);

  const std::map<std::string, std::string> &variables() const noexcept {
    return variables_;
  }
  std::size_t cursor() const noexcept { return index_; }
  // Side-effect-free hint for straight-line script flow. Choice, external
  // script, and marker boundaries stop prediction to avoid warming other paths.
  std::optional<std::string> nextPredictableBackground() const;

private:
  std::vector<NpsCommand> commands_;
  std::map<std::string, std::size_t> markers_;
  std::map<std::string, std::string> variables_;
  std::vector<NpsCommand> choices_;
  std::size_t index_ = 0;

  void applyOperator(const std::string &value);
};

} // namespace NitroPak
