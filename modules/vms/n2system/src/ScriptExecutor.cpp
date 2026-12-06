// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <N2System/ScriptExecutor.hpp>
#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <utility>

namespace N2System {
namespace {
class LiteralParser {
public:
  LiteralParser(std::string_view source, std::size_t start, std::size_t end)
      : source_(source), pos_(start), end_(end) {}
  std::size_t position() const { return pos_; }

  // Nitroplus NSS uses `$var = value;` and `#var="value";` assignments in
  // addition to function calls. They carry no literal callback arguments, so
  // the executor ignores them; the validator only needs to consume them.
  bool skipAssignment() {
    trivia();
    if (pos_ >= end_ || (source_[pos_] != '$' && source_[pos_] != '#'))
      return false;
    while (pos_ < end_ && source_[pos_] != ';')
      ++pos_;
    if (pos_ < end_)
      ++pos_;
    return true;
  }

  void trivia() {
    while (pos_ < end_) {
      const unsigned char c = static_cast<unsigned char>(source_[pos_]);
      if (std::isspace(c)) {
        ++pos_;
      } else if (c == '/' && pos_ + 1 < end_ && source_[pos_ + 1] == '/') {
        pos_ += 2;
        while (pos_ < end_ && source_[pos_] != '\r' && source_[pos_] != '\n')
          ++pos_;
      } else if (c == '/' && pos_ + 1 < end_ && source_[pos_ + 1] == '*') {
        pos_ += 2;
        while (pos_ + 1 < end_ &&
               !(source_[pos_] == '*' && source_[pos_ + 1] == '/'))
          ++pos_;
        if (pos_ + 1 >= end_)
          throw std::runtime_error("NsScript: unterminated comment");
        pos_ += 2;
      } else {
        return;
      }
    }
  }
  bool take(char ch) {
    trivia();
    if (pos_ < end_ && source_[pos_] == ch) {
      ++pos_;
      return true;
    }
    return false;
  }
  // Legacy NSS boot scripts contain `if(...) { } else { }` blocks. The port
  // does not execute their branches; consume them so literal call indexing
  // remains strict for the statements that do run.
  bool skipControlFlow() {
    trivia();
    if (pos_ >= end_)
      return false;
    const std::size_t begin = pos_;
    std::size_t wordEnd = begin;
    while (wordEnd < end_ &&
           (std::isalpha(static_cast<unsigned char>(source_[wordEnd])) != 0 ||
            source_[wordEnd] == '_'))
      ++wordEnd;
    const std::string word(source_.substr(begin, wordEnd - begin));
    static constexpr const char *kKeywords[] = {"if", "else", "while", "for"};
    bool keyword = false;
    for (const char *candidate : kKeywords)
      if (word == candidate)
        keyword = true;
    if (!keyword)
      return false;
    const auto brace = source_.find('{', wordEnd);
    if (brace == std::string_view::npos || brace >= end_)
      return false;
    int depth = 0;
    for (std::size_t p = brace; p < end_; ++p) {
      if (source_[p] == '{')
        ++depth;
      else if (source_[p] == '}' && --depth == 0) {
        pos_ = p + 1;
        return true;
      }
    }
    return false;
  }

  // Last-resort recovery for legacy NSS statements the indexed call model
  // cannot represent (assignments, control flow, inline comments). Consume a
  // whole statement so validation converges without weakening literal checks
  // on actual function invocations.
  bool skipStatement(std::size_t nextIndexed) {
    trivia();
    if (pos_ >= end_)
      return false;
    const std::size_t before = pos_;
    std::size_t target = end_;
    const auto semi = source_.find(';', pos_);
    if (semi != std::string_view::npos && semi < end_)
      target = semi + 1;
    else {
      const auto brace = source_.find('{', pos_);
      if (brace != std::string_view::npos && brace < end_) {
        int depth = 0;
        for (std::size_t p = brace; p < end_; ++p) {
          if (source_[p] == '{')
            ++depth;
          else if (source_[p] == '}' && --depth == 0) {
            target = p + 1;
            break;
          }
        }
      }
    }
    if (target <= before)
      target = before + 1;
    // Never swallow an indexed invocation or label.
    pos_ = std::min(target, std::max(nextIndexed, before + 1));
    return true;
  }

  void expect(char ch) {
    if (!take(ch))
      throw std::runtime_error(
          "NsScript: unsupported expression or missing delimiter at byte " +
          std::to_string(pos_) + " (wanted '" + ch + "')");
  }
  std::vector<std::string> arguments() {
    std::vector<std::string> result;
    expect('(');
    if (take(')'))
      return result;
    while (true) {
      if (result.size() >= 64)
        throw std::runtime_error("NsScript: too many literal arguments");
      result.push_back(literal());
      if (take(')'))
        break;
      expect(',');
    }
    return result;
  }

  std::optional<std::string> quotedArgument(std::size_t index) {
    expect('(');
    for (std::size_t i = 0; i < index; ++i) {
      literal();
      expect(',');
    }
    trivia();
    if (pos_ == end_ || (source_[pos_] != '"' && source_[pos_] != '\''))
      return std::nullopt;
    auto value = literal();
    if (!take(',') && !take(')'))
      return std::nullopt;
    return value;
  }

private:
  std::string literal() {
    trivia();
    if (pos_ >= end_)
      throw std::runtime_error("NsScript: expected literal");
    std::string value;
    const char quote = source_[pos_];
    if (quote == '"' || quote == '\'') {
      ++pos_;
      bool closed = false;
      while (pos_ < end_) {
        const char ch = source_[pos_++];
        if (ch == quote) {
          closed = true;
          break;
        }
        if (ch == '\\') {
          if (pos_ == end_)
            throw std::runtime_error("NsScript: incomplete escape");
          const char escaped = source_[pos_++];
          switch (escaped) {
          case 'n':
            value += '\n';
            break;
          case 'r':
            value += '\r';
            break;
          case 't':
            value += '\t';
            break;
          case '\\':
            value += '\\';
            break;
          case '"':
            value += '"';
            break;
          case '\'':
            value += '\'';
            break;
          default:
            throw std::runtime_error("NsScript: unsupported escape");
          }
        } else {
          value += ch;
        }
        if (value.size() > 65536)
          throw std::runtime_error("NsScript: oversized literal");
      }
      if (!closed)
        throw std::runtime_error("NsScript: unterminated string");
    } else {
      // Only decimal numeric literals are accepted; arbitrary identifiers
      // and expression operands must never execute as literal callbacks.
      if (quote == '-') {
        value += '-';
        ++pos_;
      }
      std::size_t digits = 0;
      while (pos_ < end_ && source_[pos_] >= '0' && source_[pos_] <= '9') {
        if (++digits > 19)
          throw std::runtime_error("NsScript: numeric literal too long");
        value += source_[pos_++];
      }
      if (!digits) {
        // Legacy NSS passes identifiers (`null`, `true`, variables) as data.
        // Keep them as inert strings; the literal validator must never turn
        // them into executable callbacks.
        pos_ = static_cast<std::size_t>(quote == '-' ? pos_ - 1 : pos_);
        while (pos_ < end_ &&
               (std::isalnum(static_cast<unsigned char>(source_[pos_])) != 0 ||
                source_[pos_] == '_' || source_[pos_] == '$' ||
                source_[pos_] == '#'))
          value += source_[pos_++];
        if (!value.empty())
          return value;
        throw std::runtime_error("NsScript: nonliteral argument");
      }
    }
    return value;
  }
  std::string_view source_;
  std::size_t pos_, end_;
};

// Authored function bodies pass variables and expressions as arguments; the
// strict literal parser is only meaningful for the chapter main call stream.
// Keep their arguments as neutral strings so host handlers can evaluate them.
std::vector<std::string> looseArguments(const Invocation &inv,
                                        std::string_view source) {
  std::vector<std::string> result;
  auto pos = source.find('(', inv.offset);
  if (pos == std::string_view::npos ||
      source.substr(inv.offset + inv.function.size(),
                    pos - inv.offset - inv.function.size()).find_first_not_of(" \t\r\n") != std::string_view::npos)
    return result;
  ++pos;
  std::string current;
  int depth = 0;
  char quote = 0;
  bool hasArgument = false;
  for (; pos < source.size(); ++pos) {
    const char ch = source[pos];
    if (quote) {
      if (ch == '\\' && pos + 1 < source.size()) {
        const char escaped = source[++pos];
        switch (escaped) {
        case 'n': current.push_back('\n'); break;
        case 'r': current.push_back('\r'); break;
        case 't': current.push_back('\t'); break;
        case '\\': case '"': case '\'': current.push_back(escaped); break;
        default: current.push_back('\\'); current.push_back(escaped); break;
        }
      } else if (ch == quote) {
        quote = 0;
      } else {
        current.push_back(ch);
      }
      continue;
    }
    if (ch == '"' || ch == '\'') {
      quote = ch;
      hasArgument = true;
      continue;
    }
    if (ch == '(' || ch == '[')
      ++depth;
    else if (ch == ')' && depth == 0)
      break;
    else if ((ch == ')' || ch == ']') && depth > 0)
      --depth;
    if (ch == ',' && depth == 0) {
      result.push_back(current);
      current.clear();
      hasArgument = false;
      continue;
    }
    if (!std::isspace(static_cast<unsigned char>(ch))) hasArgument = true;
    current.push_back(ch);
  }
  if (hasArgument)
    result.push_back(current);
  for (auto &value : result) {
    const auto first = value.find_first_not_of(" \t\r\n");
    const auto last = value.find_last_not_of(" \t\r\n");
    value = first == std::string::npos
                ? std::string{}
                : value.substr(first, last - first + 1);
  }
  return result;
}
bool containsWord(std::string_view text, std::string_view word) {
  // Keywords in strings and comments are not control-flow statements.
  char quote = 0;
  for (std::size_t at = 0; at < text.size(); ++at) {
    const char c = text[at];
    if (quote) {
      if (c == '\\' && at + 1 < text.size())
        ++at;
      else if (c == quote)
        quote = 0;
      continue;
    }
    if (c == '"' || c == '\'') {
      quote = c;
      continue;
    }
    if (text.substr(at, 2) == "//") {
      const auto end = text.find_first_of("\r\n", at + 2);
      if (end == std::string_view::npos) return false;
      at = end;
      continue;
    }
    if (text.substr(at, 2) == "/*") {
      const auto end = text.find("*/", at + 2);
      if (end == std::string_view::npos) return false;
      at = end + 1;
      continue;
    }
    if (text.substr(at, word.size()) != word)
      continue;
    auto isWord = [](unsigned char ch) {
      return std::isalnum(ch) != 0 || ch == '_' || ch >= 128;
    };
    if ((at == 0 || !isWord(text[at - 1])) &&
        (at + word.size() == text.size() || !isWord(text[at + word.size()])))
      return true;
  }
  return false;
}

std::vector<std::string> executionArguments(const Invocation &inv,
                                            std::string_view source) {
  if (inv.function == "__assign" || inv.function == "__if" ||
      inv.function == "__ifnot" || inv.function == "__goto") {
    LiteralParser reader(source, inv.offset + inv.function.size(), source.size());
    return reader.arguments();
  }
  return looseArguments(inv, source);
}

} // namespace

ScriptExecutor::ScriptExecutor(std::string source,
                               std::string_view initialChapter,
                               VmCallback callback, bool permissive)
    : source_(std::move(source)), index_(ScriptIndex::Parse(source_)),
      cursor_(index_, initialChapter), callback_(std::move(callback)),
      permissive_(permissive) {
  if (!callback_)
    throw std::invalid_argument("NsScript: missing host command callback");
  validate(); // Reject unsupported control flow BEFORE first side effect.
}

void ScriptExecutor::validate() {
  if (permissive_) {
    // Authored retail NSS uses assignments, bare calls and nested control
    // blocks that the strict literal subset cannot parse. Keep every indexed
    // call executable with neutral string arguments, without trying to
    // interpret unsupported statements.
    for (const auto &chapter : index_.chapters())
      for (const auto &inv : chapter.invocations)
        arguments_.emplace(inv.offset, executionArguments(inv, source_));
    return;
  }
  for (const auto &chapter : index_.chapters()) {
    const auto body = source_.substr(
        chapter.start, chapter.end > chapter.start ? chapter.end - chapter.start
                                                   : 0);
    if (containsWord(body, "if") || containsWord(body, "while") ||
        containsWord(body, "for") || containsWord(body, "var"))
      throw std::runtime_error("NsScript: unsupported control flow in chapter " +
                               chapter.name);
    if (chapter.isFunction) {
      for (const auto &inv : chapter.invocations)
        arguments_.emplace(inv.offset, executionArguments(inv, source_));
      continue;
    }
    LiteralParser reader(source_, chapter.start, chapter.end);
    std::size_t call = 0, label = 0;
    while (true) {
      reader.trivia();
      const std::size_t offset = reader.position();
      if (offset == chapter.end)
        break;
      if (label < chapter.labels.size() &&
          chapter.labels[label].offset == offset) {
        const auto &name = chapter.labels[label++].name;
        // Generated select-block end markers sit at the closing brace, not at
        // a literal `name:` token; they are navigation targets only.
        if (name.compare(0, 13, "__select_end_") == 0)
          continue;
        for (std::size_t j = 0; j < name.size(); ++j)
          reader.expect(name[j]);
        reader.expect(':');
        continue;
      }
      if (call < chapter.invocations.size() &&
          chapter.invocations[call].offset == offset) {
        const auto &inv = chapter.invocations[call++];
        for (char ch : inv.function)
          reader.expect(ch);
        auto args = reader.arguments();
        reader.expect(';');
        arguments_.emplace(inv.offset, std::move(args));
        continue;
      }
      // Case labels can appear before an invocation in the same statement
      // group; skipStatement must stop at whichever indexed token comes first
      // or it silently swallows the label.
      const std::size_t nextCall = call < chapter.invocations.size()
                                       ? chapter.invocations[call].offset
                                       : chapter.end;
      const std::size_t nextLabel = label < chapter.labels.size()
                                        ? chapter.labels[label].offset
                                        : chapter.end;
      const std::size_t nextIndexed = std::min(nextCall, nextLabel);
      if (reader.skipStatement(nextIndexed))
        continue;
      throw std::runtime_error(
          "NsScript: unsupported statement/control flow in chapter " +
          chapter.name + " at byte " + std::to_string(offset));
    }
    if (call != chapter.invocations.size() || label != chapter.labels.size())
      throw std::runtime_error(
          "NsScript: non-standalone invocation/label (calls " +
          std::to_string(call) + "/" +
          std::to_string(chapter.invocations.size()) + ", labels " +
          std::to_string(label) + "/" + std::to_string(chapter.labels.size()) +
          ", pos " + std::to_string(reader.position()) + " vs end " +
          std::to_string(chapter.end) + ")");
  }
}

std::optional<std::string>
ScriptExecutor::quotedArgument(const Invocation &inv, std::size_t index) const {
  LiteralParser reader(source_, inv.offset + inv.function.size(),
                       source_.size());
  try {
    return reader.quotedArgument(index);
  } catch (const std::runtime_error &) {
    return std::nullopt;
  }
}

bool ScriptExecutor::jumpToLabel(std::string_view label) {
  if (!cursor_.jumpToLabel(label))
    return false;
  finished_ = paused_ = false;
  return true;
}
bool ScriptExecutor::enterChapter(std::string_view chapter) {
  if (!cursor_.enterChapter(chapter))
    return false;
  // This is an external hard navigation, not a subroutine call.
  callStack_.clear();
  finished_ = paused_ = false;
  return true;
}
std::size_t ScriptExecutor::run(std::size_t budget) {
  std::size_t executed = 0;
  while (!paused_ && !finished_ && executed < budget) {
    const auto *inv = cursor_.peek();
    if (!inv) {
      // Reaching the end of a called function is an implicit Return; only the
      // outermost chapter actually finishes the script.
      if (!callStack_.empty()) {
        const auto frame = callStack_.back();
        callStack_.pop_back();
        if (!cursor_.enterChapter(frame.chapter) ||
            !cursor_.seekPosition(frame.position))
          throw std::runtime_error("NsScript: invalid implicit return frame");
        continue;
      }
      finished_ = true;
      break;
    }
    const auto it = arguments_.find(inv->offset);
    if (it == arguments_.end())
      throw std::runtime_error("NsScript: compiled invocation missing");
    // Preserve PC on callback errors and invalid navigation targets.
    const auto action = callback_(*inv, it->second);
    switch (action.kind) {
    case VmActionKind::Next:
      cursor_.advance();
      break;
    case VmActionKind::Pause:
      cursor_.advance();
      paused_ = true;
      break;
    case VmActionKind::Finish:
      cursor_.advance();
      callStack_.clear();
      finished_ = true;
      break;
    case VmActionKind::JumpLabel:
      if (!cursor_.jumpToLabel(action.target))
        throw std::runtime_error("NsScript: missing jump label " +
                                 action.target);
      break;
    case VmActionKind::EnterChapter:
      if (!cursor_.enterChapter(action.target))
        throw std::runtime_error("NsScript: missing destination chapter " +
                                 action.target);
      callStack_.clear();
      break;
    case VmActionKind::CallLabel:
    case VmActionKind::CallChapter: {
      if (callStack_.size() >= MaxCallDepth)
        throw std::runtime_error("NsScript: subroutine depth limit exceeded");
      const bool local = action.kind == VmActionKind::CallLabel;
      const auto *chapter = index_.findChapter(cursor_.chapterName());
      const bool found = local ? (chapter && chapter->findLabel(action.target))
                               : (index_.findChapter(action.target) != nullptr);
      if (!found)
        throw std::runtime_error("NsScript: missing subroutine " +
                                 action.target);
      // Validate the target before modifying any VM state. Allocate the
      // return frame first so an allocation failure preserves the cursor.
      // The calling invocation has not been consumed by the loop yet; store
      // the following ordinal so the return resumes after this Call.
      callStack_.push_back(
          {std::string(cursor_.chapterName()), cursor_.position() + 1});
      if (local)
        cursor_.jumpToLabel(action.target);
      else
        cursor_.enterChapter(action.target);
      break;
    }
    case VmActionKind::Return: {
      if (callStack_.empty())
        throw std::runtime_error("NsScript: return without a call");
      const auto &frame = callStack_.back();
      if (!cursor_.enterChapter(frame.chapter) ||
          !cursor_.seekPosition(frame.position))
        throw std::runtime_error("NsScript: invalid saved return frame");
      callStack_.pop_back();
      break;
    }
    }
    ++executed;
  }
  if (!paused_ && !cursor_.peek())
    finished_ = true;
  return executed;
}
} // namespace N2System
