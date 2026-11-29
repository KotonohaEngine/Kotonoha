#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <vector>

namespace NitroPak {

// One NitroSystem NPS statement. Plain text lines are kept as `text` with an
// empty tag; comments and closing tags are ignored.
struct NpsCommand {
  std::string tag;
  std::unordered_map<std::string, std::string> attributes;
  std::string text;
};

// Parses a Shift-JIS-decoded NPS script into neutral commands. Pure stdlib;
// no engine types and no game data.
std::vector<NpsCommand> parseNps(const std::string &text);

} // namespace NitroPak
