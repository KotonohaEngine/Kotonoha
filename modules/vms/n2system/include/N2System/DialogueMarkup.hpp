// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace N2System {

// Offsets index the flattened UTF-8 text in bytes. A renderer may consume
// ranges and timed commands without reparsing attributes or inventing glyphs.
struct DialogueMarkupRange {
  std::string kind;
  std::size_t begin = 0, end = 0;
  std::map<std::string, std::string> attributes;
};
struct DialogueMarkupCommand {
  std::string kind;
  std::size_t offset = 0;
  std::map<std::string, std::string> attributes;
};
struct DialogueMarkup {
  std::string text;
  std::vector<DialogueMarkupRange> ranges;
  std::vector<DialogueMarkupCommand> commands;
  std::vector<std::string> diagnostics;
};

namespace markup_detail {
inline bool space(char c) {
  return std::isspace(static_cast<unsigned char>(c)) != 0;
}
inline std::string lower(std::string_view v) {
  std::string result(v);
  for (char &c : result)
    if (c >= 'A' && c <= 'Z')
      c = static_cast<char>(c - 'A' + 'a');
  return result;
}
inline std::size_t closingBracket(std::string_view s, std::size_t from) {
  char quote = 0;
  for (std::size_t i = from; i < s.size(); ++i) {
    const char c = s[i];
    if (quote) {
      if (c == quote) quote = 0;
    } else if (c == '"' || c == '\'') {
      quote = c;
    } else if (c == '>') {
      return i;
    }
  }
  return std::string_view::npos;
}
struct Tag {
  std::string name;
  std::map<std::string, std::string> attrs;
  bool closing = false, selfClosing = false;
};
inline Tag readTag(std::string_view raw) {
  Tag t;
  std::size_t p = 0;
  auto skip = [&] { while (p < raw.size() && space(raw[p])) ++p; };
  skip();
  if (p < raw.size() && raw[p] == '/') { t.closing = true; ++p; }
  const auto begin = p;
  while (p < raw.size() && !space(raw[p]) && raw[p] != '/') ++p;
  t.name = lower(raw.substr(begin, p - begin));
  while (p < raw.size()) {
    skip();
    if (p == raw.size()) break;
    if (raw[p] == '/') { t.selfClosing = true; ++p; continue; }
    const auto keyStart = p;
    while (p < raw.size() && !space(raw[p]) && raw[p] != '=' && raw[p] != '/') ++p;
    auto key = lower(raw.substr(keyStart, p - keyStart));
    skip();
    if (p == raw.size() || raw[p] != '=') {
      if (p == keyStart) ++p;
      continue; // PRE envelope may contain a bare @box name.
    }
    ++p;
    skip();
    char q = 0;
    if (p < raw.size() && (raw[p] == '"' || raw[p] == '\'')) q = raw[p++];
    const auto valueStart = p;
    while (p < raw.size() && (q ? raw[p] != q : !space(raw[p]))) ++p;
    if (p > valueStart && !q && raw[p - 1] == '/' && p == raw.size()) {
      t.selfClosing = true;
      t.attrs.emplace(std::move(key), std::string(raw.substr(valueStart, p - valueStart - 1)));
    } else {
      t.attrs.emplace(std::move(key), std::string(raw.substr(valueStart, p - valueStart)));
    }
    if (q && p < raw.size()) ++p;
  }
  return t;
}
inline bool style(std::string_view tag) {
  return tag == "font" || tag == "span" || tag == "ruby" ||
         tag == "i" || tag == "u";
}
} // namespace markup_detail

// Parse the dialogue subset of NsScript. The initial PRE/@box envelope
// is not a literal PRE node: its contents contain the real dialogue markup.
// Unknown tags are diagnosed and their surrounding text remains readable.
inline DialogueMarkup parseDialogueMarkup(std::string_view source,
                                           bool nsbEnvelope = false) {
  using namespace markup_detail;
  DialogueMarkup result;
  std::vector<DialogueMarkupRange> open;
  std::size_t i = 0;
  if (nsbEnvelope && source.size() >= 4 && lower(source.substr(0, 4)) == "<pre") {
    const auto end = closingBracket(source, 1);
    if (end != std::string_view::npos) {
      const auto tag = readTag(source.substr(1, end - 1));
      if (tag.name == "pre") i = end + 1;
    }
  }
  // The NSB envelope starts with an optional [textNNNNN] block identifier.
  if (nsbEnvelope && source.substr(i, 5) == "[text") {
    const auto end = source.find(']', i + 5);
    if (end != std::string_view::npos && end - i < 24) {
      i = end + 1;
      while (i < source.size() && (source[i] == '\r' || source[i] == '\n')) ++i;
    }
  }
  auto append = [&](char c) {
    if (c != '\r') result.text.push_back(c);
  };
  while (i < source.size()) {
    if (source[i] == '<') {
      const auto end = closingBracket(source, i + 1);
      if (end == std::string_view::npos) {
        result.diagnostics.emplace_back("unterminated tag");
        result.text.append(source.substr(i));
        break;
      }
      auto tag = readTag(source.substr(i + 1, end - i - 1));
      i = end + 1;
      if (tag.closing) {
        if (tag.name == "pre" && nsbEnvelope) continue;
        if (!open.empty() && open.back().kind == tag.name) {
          open.back().end = result.text.size();
          result.ranges.push_back(std::move(open.back()));
          open.pop_back();
        } else if (style(tag.name)) {
          result.diagnostics.push_back("unmatched closing tag: " + tag.name);
        }
        continue;
      }
      if (tag.name == "br") {
        result.text.push_back('\n');
      } else if (tag.name == "voice" || tag.name == "k" || tag.name == "?") {
        const bool voice = tag.name == "voice";
        result.commands.push_back({std::move(tag.name), result.text.size(), std::move(tag.attrs)});
        if (voice) {
          if (i < source.size() && source[i] == '\r') ++i;
          if (i < source.size() && source[i] == '\n') ++i;
        }
      } else if (style(tag.name)) {
        DialogueMarkupRange range{std::move(tag.name), result.text.size(),
                                  result.text.size(), std::move(tag.attrs)};
        if (tag.selfClosing) result.ranges.push_back(std::move(range));
        else open.push_back(std::move(range));
      } else if (tag.name == "pre") {
        // Literal PRE content is not interpreted as markup.
        const auto rest = lower(source.substr(i));
        const auto close = rest.find("</pre>");
        if (close == std::string::npos) {
          result.text.append(source.substr(i));
          result.diagnostics.emplace_back("unterminated pre");
          break;
        }
        result.text.append(source.substr(i, close));
        i += close + 6;
      } else {
        result.diagnostics.push_back("unsupported tag: " + tag.name);
      }
      continue;
    }
    if (source.substr(i, 2) == "//") {
      const auto end = source.find_first_of("\r\n", i + 2);
      if (end == std::string_view::npos) break;
      i = end;
      while (i < source.size() && (source[i] == '\r' || source[i] == '\n')) ++i;
      continue;
    }
    if ((source[i] == '&' || source[i] == '\\') && i + 1 < source.size() &&
        (source[i + 1] == '.' || source[i + 1] == ',')) {
      append(source[i + 1]);
      i += 2;
      continue;
    }
    append(source[i++]);
  }
  for (auto &range : open) {
    result.diagnostics.push_back("unclosed tag: " + range.kind);
    range.end = result.text.size();
    result.ranges.push_back(std::move(range));
  }
  std::stable_sort(result.ranges.begin(), result.ranges.end(),
      [](const DialogueMarkupRange &a, const DialogueMarkupRange &b) {
        return a.begin != b.begin ? a.begin < b.begin : a.end > b.end;
      });
  return result;
}
} // namespace N2System
