// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include "RealLive/Script.hpp"
#include <functional>
namespace RealLive {
// Pure system state uses integer bank26 and string banks26(global names),
// 27(local names),28(edit text). Session snapshots preserve these banks.
bool systemCommand(RLMachine &, const libreallive::CommandElement &,
                   const std::function<int(const std::string &, int)> &config,
                   const std::function<int(const std::string &, int,
                                           std::size_t)> &indexedConfig = {});
// Internal presentation string bank serialized by Session.
inline constexpr int kPresentationStringBank = 29;
inline constexpr int kTitleString = 0, kDefaultGrpString = 1, kDefaultBgrString = 2;
std::string systemName(RLMachine &, bool global, int index);
} // namespace RealLive