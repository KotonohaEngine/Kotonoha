#include <NitroPak/NpsScript.hpp>

#include <algorithm>
#include <cctype>
#include <utility>

namespace NitroPak {
namespace {

std::string trim(const std::string &value) {
  auto begin = value.begin();
  while (begin != value.end() &&
         std::isspace(static_cast<unsigned char>(*begin)))
    ++begin;
  auto end = value.end();
  while (end != begin && std::isspace(static_cast<unsigned char>(*(end - 1))))
    --end;
  return std::string(begin, end);
}

std::string unquote(const std::string &value) {
  if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
    return value.substr(1, value.size() - 2);
  return value;
}

} // namespace

std::vector<NpsCommand> parseNps(const std::string &text) {
  std::vector<NpsCommand> result;
  std::size_t cursor = 0;
  while (cursor <= text.size()) {
    const auto end = text.find('\n', cursor);
    const auto stop = end == std::string::npos ? text.size() : end;
    std::string line = trim(text.substr(cursor, stop - cursor));
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    cursor = end == std::string::npos ? text.size() + 1 : end + 1;

    if (line.empty() || line.compare(0, 2, "//") == 0)
      continue;
    if (line.front() == '<') {
      if (line.size() > 2 && line[1] == '/')
        continue;
      const auto close = line.find('>');
      if (close == std::string::npos)
        continue;
      NpsCommand command;
      const auto inside = trim(line.substr(1, close - 1));
      std::size_t nameEnd = 0;
      while (nameEnd < inside.size() &&
             !std::isspace(static_cast<unsigned char>(inside[nameEnd])))
        ++nameEnd;
      command.tag = inside.substr(0, nameEnd);
      std::transform(command.tag.begin(), command.tag.end(),
                     command.tag.begin(), [](unsigned char c) {
                       return static_cast<char>(std::tolower(c));
                     });
      std::size_t p = nameEnd;
      while (p < inside.size()) {
        while (p < inside.size() &&
               std::isspace(static_cast<unsigned char>(inside[p])))
          ++p;
        if (p >= inside.size())
          break;
        auto eq = inside.find('=', p);
        if (eq == std::string::npos)
          break;
        const auto keyStart = p;
        p = eq + 1;
        std::string value;
        if (p < inside.size() && inside[p] == '"') {
          const auto last = inside.find('"', p + 1);
          if (last == std::string::npos)
            break;
          value = inside.substr(p + 1, last - p - 1);
          p = last + 1;
        } else {
          while (p < inside.size() &&
                 !std::isspace(static_cast<unsigned char>(inside[p])))
            value.push_back(inside[p++]);
        }
        auto key = trim(inside.substr(keyStart, eq - keyStart));
        std::transform(key.begin(), key.end(), key.begin(),
                       [](unsigned char c) {
                         return static_cast<char>(std::tolower(c));
                       });
        command.attributes[std::move(key)] = unquote(std::move(value));
      }
      result.push_back(std::move(command));
    } else {
      NpsCommand command;
      command.text = std::move(line);
      result.push_back(std::move(command));
    }
  }
  return result;
}

} // namespace NitroPak
