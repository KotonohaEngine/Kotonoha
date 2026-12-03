// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <Kotonoha/core/AssetProvider.hpp>

#include <algorithm>
#include <string>
#include <vector>

namespace N2System {

// The PAK provider normalizes case and separators, so callers can use these
// logical paths directly. A title's real entry script is usually main.nps;
// minigame_start.nps is a sub-script reached from that menu, not a boot script.
inline std::string nitroTitleStartScript(
    const Kotonoha::AssetProvider &assets) {
  static constexpr const char *kCandidates[] = {
      "script/main.nps",  "script/start.nps", "script/title.nps",
      "script/game.nps",  "script/boot.nps",  "script/index.nps",
      "script/menu.nps",  "script/minigame_start.nps"};

  for (const char *candidate : kCandidates)
    if (assets.contains(candidate))
      return candidate;

  const auto isNps = [](const std::string &path) {
    if (path.size() < 4)
      return false;
    std::string tail = path.substr(path.size() - 4);
    std::transform(tail.begin(), tail.end(), tail.begin(),
                   [](unsigned char c) { return static_cast<char>(c | 0x20); });
    return tail == ".nps";
  };
  const auto prefer = [](const std::string &path) {
    std::string lower = path;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char c) { return static_cast<char>(c | 0x20); });
    return lower.find("minigame") == std::string::npos;
  };

  const std::vector<std::string> scripts = assets.list("script/");
  for (const std::string &path : scripts)
    if (isNps(path) && prefer(path))
      return path;
  for (const std::string &path : scripts)
    if (isNps(path))
      return path;

  for (const std::string &path : assets.list())
    if (isNps(path) && prefer(path))
      return path;
  return {};
}

// NPS HREFs may use backslashes and uppercase extensions inside the archive.
inline std::string nitroTitleScriptPath(const std::string &href) {
  std::string path = href;
  std::replace(path.begin(), path.end(), '\\', '/');
  if (path.find('/') != std::string::npos)
    return path;
  return "script/" + path;
}

} // namespace N2System
