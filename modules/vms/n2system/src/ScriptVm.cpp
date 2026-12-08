// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <N2System/ScriptVm.hpp>
#include <algorithm>
#include <cctype>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace N2System {
namespace {

std::string quoted(std::string_view value) {
  std::string out = "\"";
  for (char ch : value) {
    if (ch == '\\' || ch == '"')
      out.push_back('\\');
    out.push_back(ch);
  }
  out.push_back('"');
  return out;
}

std::string_view trim(std::string_view text) {
  const auto first = text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos)
    return {};
  const auto last = text.find_last_not_of(" \t\r\n");
  return text.substr(first, last - first + 1);
}

std::string_view conditionOf(std::string_view text, std::string_view keyword) {
  text = trim(text);
  if (text.substr(0, keyword.size()) != keyword)
    return {};
  auto pos = keyword.size();
  while (pos < text.size() && std::isspace(static_cast<unsigned char>(text[pos])))
    ++pos;
  if (pos == text.size() || text[pos] != '(')
    return {};
  const auto begin = ++pos;
  int depth = 1;
  char quote = 0;
  for (; pos < text.size(); ++pos) {
    const char ch = text[pos];
    if (quote) {
      if (ch == '\\' && pos + 1 < text.size())
        ++pos;
      else if (ch == quote)
        quote = 0;
      continue;
    }
    if (ch == '"' || ch == '\'')
      quote = ch;
    else if (ch == '(')
      ++depth;
    else if (ch == ')' && --depth == 0)
      return text.substr(begin, pos - begin);
  }
  return {};
}

// Normalize statement boundaries without treating strings, comments or
// parenthesized arguments as code delimiters. This is a lexical front end
// for the existing lowerer, not a complete NSS AST/NSX compiler.
std::vector<std::string> statementLines(std::string_view source) {
  std::vector<std::string> lines;
  std::string current;
  char quote = 0;
  int parens = 0, brackets = 0;
  auto flush = [&] {
    auto body = trim(current);
    if (!body.empty()) lines.emplace_back(body);
    current.clear();
  };
  auto labelPrefix = [](std::string_view body) {
    body = trim(body);
    if (body.substr(0, 5) == "case ") body = trim(body.substr(5));
    if (body.empty()) return false;
    for (unsigned char c : body)
      if (!(std::isalnum(c) || c == '_' || c >= 128)) return false;
    return true;
  };
  // Remove a UTF-8 BOM before adding synthesized line boundaries.
  if (source.substr(0, 3) == "\xef\xbb\xbf") source.remove_prefix(3);
  for (std::size_t i = 0; i < source.size(); ++i) {
    const char c = source[i];
    if (quote) {
      current.push_back(c);
      if (c == '\\' && i + 1 < source.size())
        current.push_back(source[++i]);
      else if (c == quote) quote = 0;
      continue;
    }
    if (c == '"' || c == '\'') {
      quote = c;
      current.push_back(c);
      continue;
    }
    if (source.substr(i, 2) == "//") {
      const auto end = source.find_first_of("\r\n", i + 2);
      if (end == std::string_view::npos) break;
      i = end - 1;
      current.push_back(' ');
      continue;
    }
    if (source.substr(i, 2) == "/*") {
      const auto end = source.find("*/", i + 2);
      if (end == std::string_view::npos)
        throw std::runtime_error("N2System: unterminated NSS comment");
      i = end + 1;
      current.push_back(' ');
      continue;
    }
    if (c == '(') ++parens;
    if (c == ')') --parens;
    if (c == '[') ++brackets;
    if (c == ']') --brackets;
    const bool top = parens == 0 && brackets == 0;
    if (top && c == '{') {
      // A declaration or control header may put its brace on the next line.
      if (trim(current).empty() && !lines.empty()) {
        auto previous = trim(lines.back());
        const auto word = previous.substr(0, previous.find_first_of(" \t("));
        if (word == "chapter" || word == "scene" || word == "function" ||
            word == "if" || word == "else" || word == "while" || word == "select") {
          current = std::move(lines.back());
          lines.pop_back();
        }
      }
      current.push_back('{');
      flush();
    } else if (top && c == '}') {
      flush();
      lines.emplace_back("}");
    } else if (top && c == ';') {
      current.push_back(c);
      flush();
    } else if (top && c == ':' && labelPrefix(current)) {
      current.push_back(c);
      flush();
    } else if (c == '\r' || c == '\n') {
      if (top) flush();
      else current.push_back(' ');
    } else {
      current.push_back(c);
    }
  }
  if (quote) throw std::runtime_error("N2System: unterminated NSS string");
  flush();
  return lines;
}

std::string expandControlFlow(std::string source) {
  auto input = statementLines(source);

  enum class Kind { Ordinary, If, Else, Loop };
  struct Block {
    Kind kind;
    std::string id;
    std::string end;
  };
  std::vector<Block> blocks;
  std::size_t nextId = 0;
  std::ostringstream out;
  auto label = [&](const std::string &name) { out << name << ":\n"; };
  auto jump = [&](const std::string &name) {
    out << "__goto(" << quoted(name) << ");\n";
  };
  auto openBranch = [&](std::string_view condition, Kind kind,
                        std::string chainEnd = {}) {
    const auto id = std::to_string(nextId++);
    const auto end = chainEnd.empty() ? "__nss_end_" + id : chainEnd;
    const auto truth = "__nss_true_" + id;
    const auto otherwise = "__nss_false_" + id;
    if (kind == Kind::Loop)
      label("__nss_test_" + id);
    out << "__if(" << quoted(condition) << ", " << quoted(truth)
        << ", " << quoted(otherwise) << ");\n";
    label(truth);
    blocks.push_back({kind, id, end});
  };
  auto assignment = [&](std::string_view body) {
    if (body.empty() || (body.front() != '$' && body.front() != '#' &&
                         body.front() != '@'))
      return false;
    // Require a simple variable target; do not rewrite arbitrary expressions.
    std::size_t pos = 1;
    while (pos < body.size() &&
           (std::isalnum(static_cast<unsigned char>(body[pos])) ||
            body[pos] == '_' || static_cast<unsigned char>(body[pos]) >= 128))
      ++pos;
    if (pos == 1)
      return false;
    const auto name = body.substr(0, pos);
    auto rest = trim(body.substr(pos));
    if (rest.empty() || rest.back() != ';')
      return false;
    rest = trim(rest.substr(0, rest.size() - 1));
    std::string expression;
    if (rest == "++" || rest == "--") {
      expression = std::string(name) + (rest == "++" ? " + 1" : " - 1");
    } else if (rest.size() >= 2 && rest[1] == '=' &&
               std::string_view("+-*/%").find(rest[0]) != std::string_view::npos) {
      expression = std::string(name) + " " + rest[0] + " (" +
                   std::string(trim(rest.substr(2))) + ")";
    } else if (!rest.empty() && rest[0] == '=' &&
               (rest.size() == 1 || rest[1] != '=')) {
      expression = std::string(trim(rest.substr(1)));
    } else {
      return false;
    }
    if (expression.empty())
      return false;
    out << "__assign(" << quoted(name) << ", " << quoted(expression) << ");\n";
    return true;
  };

  for (std::size_t i = 0; i < input.size(); ++i) {
    auto body = trim(input[i]);
    if (body == "}" && !blocks.empty()) {
      auto block = std::move(blocks.back());
      blocks.pop_back();
      if (block.kind == Kind::Ordinary) {
        out << input[i] << '\n';
        continue;
      }
      if (block.kind == Kind::Loop) {
        jump("__nss_test_" + block.id);
        label("__nss_false_" + block.id);
        label(block.end);
        continue;
      }
      if (block.kind == Kind::If) {
        std::size_t next = i + 1;
        while (next < input.size() && trim(input[next]).empty())
          ++next;
        const auto following = next < input.size() ? trim(input[next])
                                                   : std::string_view{};
        const auto condition = conditionOf(following, "else if");
        if (!following.empty() && following.back() == '{' &&
            (!condition.empty() || trim(following.substr(0, following.size()-1)) == "else")) {
          jump(block.end);
          label("__nss_false_" + block.id);
          if (!condition.empty())
            openBranch(condition, Kind::If, block.end);
          else
            blocks.push_back({Kind::Else, {}, block.end});
          i = next;
          continue;
        }
        label("__nss_false_" + block.id);
      }
      label(block.end);
      continue;
    }

    if (!body.empty() && body.back() == '{') {
      if (body.compare(0, 6, "select") == 0 &&
          (body.size() == 6 || body[6] == '{' ||
           std::isspace(static_cast<unsigned char>(body[6])) != 0)) {
        // Yield only after the script has built the visual choice entities
        // preceding this select block. Pausing at CreateChoice() interrupts
        // title-menu setup before its sprites and hit regions are created.
        out << "__select();\n";
        blocks.push_back({Kind::Ordinary, {}, {}});
        out << input[i] << '\n';
        continue;
      }
      if (auto condition = conditionOf(body, "if"); !condition.empty()) {
        openBranch(condition, Kind::If);
        continue;
      }
      if (auto condition = conditionOf(body, "while"); !condition.empty()) {
        openBranch(condition, Kind::Loop);
        continue;
      }
      blocks.push_back({Kind::Ordinary, {}, {}});
    }
    if (body == "return;") {
      out << "Return();\n";
      continue;
    }
    if (body == "break;" || body == "continue;") {
      bool lowered = false;
      for (auto it = blocks.rbegin(); it != blocks.rend(); ++it) {
        // Do not accidentally bind a select/case break to an outer loop.
        if (it->kind == Kind::Ordinary)
          break;
        if (it->kind == Kind::Loop) {
          jump(body == "break;" ? it->end : "__nss_test_" + it->id);
          lowered = true;
          break;
        }
      }
      if (lowered)
        continue;
    }
    if (assignment(body))
      continue;
    out << input[i] << '\n';
  }
  return out.str();
}

bool isImageCommand(std::string_view name) {
  return name == "CreateSprite" || name == "LoadImage" ||
         name == "CreateTexture";
}

struct CaseRange {
  const Label *start;
  const Label *end;
  std::size_t cutoff;
};

std::optional<CaseRange> choiceCaseRange(const Chapter &chapter,
                                         std::string_view option) {
  const auto *info = chapter.findCase(option);
  const auto *start = chapter.findLabel(option);
  const auto *end = info ? chapter.findLabel(info->endLabel) : nullptr;
  if (!start || !end)
    return std::nullopt;
  auto cutoff = end->offset;
  for (const auto &candidate : chapter.cases) {
    const auto *label = chapter.findLabel(candidate.name);
    if (label && label->offset > start->offset && label->offset < cutoff)
      cutoff = label->offset;
  }
  return CaseRange{start, end, cutoff};
}

} // namespace

void ScriptVm::loadScript(std::string source, std::string_view initialChapter,
                          bool permissive) {
  source_ = expandControlFlow(std::move(source));
  hasSelectBlocks_ = source_.find("__select();") != std::string::npos;
  waitingForChoice_ = false;
  executor_ = std::make_unique<ScriptExecutor>(
      source_, initialChapter,
      [this](const Invocation &inv, const std::vector<std::string> &args) {
        return handleInvocation(inv, args);
      },
      permissive);
}

std::size_t ScriptVm::step(std::size_t budget) {
  if (!executor_)
    return 0;
  if (dialogueSystem_.isWaitingForKey())
    return 0;
  return executor_->run(budget);
}

void ScriptVm::update(float dtSeconds) {
  sceneGraph_.update(dtSeconds);
  audioSystem_.update(dtSeconds);
  dialogueSystem_.update(dtSeconds);
}

bool ScriptVm::advance() {
  if (dialogueSystem_.advance()) {
    if (!dialogueSystem_.isWaitingForKey() && !dialogueSystem_.isTyping()) {
      resume();
    }
    return true;
  }
  return false;
}

bool ScriptVm::paused() const {
  return executor_ ? executor_->paused() : false;
}

bool ScriptVm::finished() const {
  return executor_ ? executor_->finished() : true;
}

void ScriptVm::resume() {
  if (executor_)
    executor_->resume();
}

std::string_view ScriptVm::currentChapter() const {
  return executor_ ? executor_->chapterName() : "";
}

std::size_t ScriptVm::predictivePosition() const {
  const auto *next = executor_ ? executor_->next() : nullptr;
  return next ? next->offset : source_.size();
}

std::optional<std::string> ScriptVm::literalImage(const Invocation &inv) const {
  auto path = executor_->quotedArgument(inv, 1);
  // The runtime also uses these prefixes for variables and image aliases.
  if (path && !path->empty() && path->find_first_of("@$#") == 0)
    return std::nullopt;
  return path;
}

std::vector<std::string> ScriptVm::predictiveImages() const {
  if (finished())
    return {};
  const auto *chapter = executor_->index().findChapter(currentChapter());
  if (!chapter)
    return {};
  auto scan = [&](std::size_t start, std::size_t end) {
    std::vector<std::string> images;
    const auto &calls = chapter->invocations;
    auto inv = std::lower_bound(
        calls.begin(), calls.end(), start,
        [](const Invocation &call, std::size_t offset) {
          return call.offset < offset;
        });
    for (int count = 0; count < 64 && inv != calls.end() && inv->offset < end;
         ++count, ++inv) {
      const auto &name = inv->function;
      if (isImageCommand(name)) {
        auto path = literalImage(*inv);
        if (path && !path->empty() &&
            std::find(images.begin(), images.end(), *path) == images.end())
          images.push_back(std::move(*path));
      } else if (name != "SetPosition" && name != "MovePosition" &&
                 name != "SetOpacity" && name != "Fade" && name != "SetScale" &&
                 name != "Zoom" && name != "SetDialogue" &&
                 name != "Dialogue" && name != "Talk" && name != "Message") {
        break; // Waits, calls, branches and unknown statements.
      }
    }
    return images;
  };

  const auto options = pendingChoiceOptions();
  if (options.empty())
    return scan(predictivePosition(), caseCutoff_ ? caseCutoff_ : chapter->end);
  if (options.size() > 16)
    return {};
  const Label *selectEnd = nullptr;
  std::vector<std::string> common;
  for (const auto &option : options) {
    const auto branch = choiceCaseRange(*chapter, option);
    if (!branch || (selectEnd && branch->end != selectEnd))
      return {};
    auto images = scan(branch->start->offset, branch->cutoff);
    if (!selectEnd) {
      selectEnd = branch->end;
      common = std::move(images);
    } else {
      common.erase(std::remove_if(common.begin(), common.end(),
                                  [&](const std::string &path) {
                                    return std::find(images.begin(),
                                                     images.end(), path) ==
                                           images.end();
                                  }),
                   common.end());
    }
    if (common.empty())
      break;
  }
  return common;
}

bool ScriptVm::debugJumpToLabel(std::string_view label) {
  if (!executor_ || !executor_->jumpToLabel(label))
    return false;
  dialogueSystem_.clearDialogue();
  executor_->resume();
  return true;
}

bool ScriptVm::hasPendingChoice() const {
  for (const auto &[name, entity] : sceneGraph_.entities()) {
    if (entity.type == EntityType::Choice && !entity.choiceOptions.empty())
      return true;
  }
  return false;
}

std::vector<std::string> ScriptVm::pendingChoiceOptions() const {
  if (waitingForChoice_ && executor_) {
    const auto *chapter = executor_->index().findChapter(currentChapter());
    std::vector<std::string> nativeOptions;
    if (chapter) {
      for (const auto &candidate : chapter->cases) {
        const auto *entity = sceneGraph_.findEntity(candidate.name);
        if (entity && entity->type == EntityType::Choice)
          nativeOptions.push_back(candidate.name);
      }
    }
    if (!nativeOptions.empty())
      return nativeOptions;
  }

  for (const auto &[name, entity] : sceneGraph_.entities()) {
    if (entity.type == EntityType::Choice && !entity.choiceOptions.empty())
      return entity.choiceOptions;
  }
  return {};
}

void ScriptVm::selectChoice(int index) {
  const auto options = pendingChoiceOptions();
  const bool selectingNativeEntity =
      waitingForChoice_ && index >= 0 &&
      static_cast<std::size_t>(index) < options.size() &&
      sceneGraph_.findEntity(options[static_cast<std::size_t>(index)]) &&
      sceneGraph_.findEntity(options[static_cast<std::size_t>(index)])->type ==
          EntityType::Choice;
  waitingForChoice_ = false;
  caseCutoff_ = 0;
  selectEndLabel_.clear();
  std::string choiceEntityName;
  std::string selectedOption;
  if (index >= 0 && static_cast<std::size_t>(index) < options.size()) {
    selectedOption = options[static_cast<std::size_t>(index)];
    if (selectingNativeEntity) {
      choiceEntityName = selectedOption;
    } else {
      for (const auto &[name, entity] : sceneGraph_.entities()) {
        if (entity.type == EntityType::Choice && !entity.choiceOptions.empty()) {
          choiceEntityName = name;
          break;
        }
      }
    }
  }

  if (selectingNativeEntity) {
    std::vector<std::string> choiceEntities;
    for (const auto &[name, entity] : sceneGraph_.entities())
      if (entity.type == EntityType::Choice)
        choiceEntities.push_back(name);
    for (const auto &name : choiceEntities)
      sceneGraph_.destroyEntity(name);
  } else if (!choiceEntityName.empty()) {
    sceneGraph_.destroyEntity(choiceEntityName);
  }

  variables_.setInt("$selected_choice", index);
  variables_.setString("@selected_option", selectedOption);

  // Source-level select/case blocks are represented as indexed case labels.
  // Jump into the chosen branch and skip the remaining cases through the
  // generated end label, mirroring the compiled Select/CaseStrategy flow.
  if (executor_ && !selectedOption.empty()) {
    const auto *chapter = executor_->index().findChapter(currentChapter());
    const auto branch = chapter ? choiceCaseRange(*chapter, selectedOption)
                                : std::nullopt;
    if (branch && executor_->jumpToLabel(selectedOption)) {
      caseCutoff_ = branch->cutoff;
      selectEndLabel_ = branch->end->name;
    }
  }
  resume();
}

VmAction ScriptVm::handleInvocation(const Invocation &inv,
                                    const std::vector<std::string> &args) {
  if (caseCutoff_ && inv.offset >= caseCutoff_) {
    const std::string endLabel = selectEndLabel_;
    caseCutoff_ = 0;
    selectEndLabel_.clear();
    return {VmActionKind::JumpLabel, endLabel};
  }
  const auto &func = inv.function;

  // Generated control-flow builtins. They are emitted by expandControlFlow()
  // and never appear in authored scripts.
  if (func == "__assign") {
    if (args.size() >= 2)
      variables_.set(args[0], variables_.evaluate(args[1]));
    return {VmActionKind::Next, {}};
  }
  if (func == "__if" || func == "__ifnot") {
    if (args.size() < 3)
      return {VmActionKind::Next, {}};
    bool take = variables_.evaluateBool(args[0]);
    if (func == "__ifnot")
      take = !take;
    return {VmActionKind::JumpLabel, take ? args[1] : args[2]};
  }
  if (func == "__goto") {
    if (!args.empty())
      return {VmActionKind::JumpLabel, args[0]};
    return {VmActionKind::Next, {}};
  }
  if (func == "__select") {
    waitingForChoice_ = hasPendingChoice();
    return {waitingForChoice_ ? VmActionKind::Pause : VmActionKind::Next, {}};
  }

  // Jump / Subroutine Flow Control
  if (func == "Goto" || func == "Jump") {
    if (!args.empty())
      return {VmActionKind::JumpLabel, args[0]};
  }
  if (func == "Chapter") {
    if (!args.empty())
      return {VmActionKind::EnterChapter, args[0]};
  }
  if (func == "Call") {
    if (!args.empty())
      return {VmActionKind::CallChapter, args[0]};
  }
  if (func == "CallLocal") {
    if (!args.empty())
      return {VmActionKind::CallLabel, args[0]};
  }
  if (func == "Return") {
    return {VmActionKind::Return, {}};
  }
  if (func == "End" || func == "Finish") {
    return {VmActionKind::Finish, {}};
  }

  const auto resolveStr = [this](const std::string &arg) -> std::string {
    if (!arg.empty() && (arg[0] == '@' || arg[0] == '$' || arg[0] == '#' ||
                         arg[0] == '"' || arg[0] == '\'')) {
      return variables_.evaluateString(arg);
    }
    return arg;
  };

  // Dialogue Commands
  if (func == "SetDialogue" || func == "Dialogue" || func == "Talk" ||
      func == "Message") {
    std::string speaker, text, voice;
    if (args.size() == 1) {
      text = resolveStr(args[0]);
    } else if (args.size() == 2) {
      speaker = resolveStr(args[0]);
      text = resolveStr(args[1]);
    } else if (args.size() >= 3) {
      speaker = resolveStr(args[0]);
      text = resolveStr(args[1]);
      voice = resolveStr(args[2]);
    }
    dialogueSystem_.setDialogue(speaker, text, voice);
    if (!voice.empty())
      audioSystem_.playVoice(voice);
    return {VmActionKind::Next, {}};
  }

  if (func == "ClearDialogue" || func == "ClearMessage") {
    dialogueSystem_.clearDialogue();
    return {VmActionKind::Next, {}};
  }

  if (func == "WaitKey" || func == "WaitClick") {
    dialogueSystem_.setWaitKey();
    return {VmActionKind::Pause, {}};
  }

  // Graphics & Entities
  if (func == "CreateTexture") {
    // Nitroplus NSS uses CreateTexture(name, priority, x, y, path), unlike
    // the simpler CreateSprite(name, path) alias below.
    if (args.size() >= 5) {
      auto *e = sceneGraph_.createEntity(args[0], EntityType::Sprite);
      e->z = static_cast<float>(variables_.evaluateInt(args[1]));
      e->x = static_cast<float>(variables_.evaluateInt(args[2]));
      e->y = static_cast<float>(variables_.evaluateInt(args[3]));
      e->imagePath = resolveStr(args[4]);
      e->visible = true;
      e->opacity = 1.0f;
      sceneGraph_.setPriority(e->name, e->z);
    }
    return {VmActionKind::Next, {}};
  }

  if (isImageCommand(func)) {
    if (!args.empty()) {
      std::string name = args[0];
      auto *e = sceneGraph_.createEntity(name, EntityType::Sprite);
      if (auto path = literalImage(inv))
        e->imagePath = std::move(*path);
      else
        e->imagePath =
            args.size() > 1 ? variables_.evaluateString(args[1]) : "";
    }
    return {VmActionKind::Next, {}};
  }

  if (func == "CreateText") {
    if (!args.empty()) {
      std::string name = args[0];
      std::string text =
          args.size() > 1 ? variables_.evaluateString(args[1]) : "";
      auto *e = sceneGraph_.createEntity(name, EntityType::Text);
      e->text = text;
    }
    return {VmActionKind::Next, {}};
  }

  if (func == "CreateChoice" || func == "SelectChoice" || func == "Choice") {
    if (!args.empty()) {
      std::string name = args[0];
      auto *e = sceneGraph_.createEntity(name, EntityType::Choice);
      if (args.size() == 1) {
        // NitroSystem title menus call CreateChoice(entityName) and let the
        // following `select` block provide the case labels. Expose the entity
        // name as a fallback option for scripts without a select block.
        e->choiceOptions.push_back(variables_.evaluateString(name));
      } else {
        for (std::size_t i = 1; i < args.size(); ++i)
          e->choiceOptions.push_back(variables_.evaluateString(args[i]));
      }
    }
    if (!hasSelectBlocks_) {
      waitingForChoice_ = true;
      return {VmActionKind::Pause, {}};
    }
    return {VmActionKind::Next, {}};
  }

  if (func == "SetPosition" || func == "MovePosition") {
    if (args.size() >= 3) {
      std::string name = args[0];
      float x = static_cast<float>(variables_.evaluateInt(args[1]));
      float y = static_cast<float>(variables_.evaluateInt(args[2]));
      float duration = args.size() >= 4
                           ? static_cast<float>(variables_.evaluateInt(args[3]))
                           : 0.0f;
      sceneGraph_.moveEntity(name, x, y, duration);
    }
    return {VmActionKind::Next, {}};
  }

  if (func == "SetOpacity" || func == "Fade") {
    if (args.size() >= 2) {
      std::string name = args[0];
      float opacity =
          static_cast<float>(variables_.evaluateInt(args[1])) / 255.0f;
      if (opacity > 1.0f)
        opacity = 1.0f;
      float duration = args.size() >= 3
                           ? static_cast<float>(variables_.evaluateInt(args[2]))
                           : 0.0f;
      sceneGraph_.fadeEntity(name, opacity, duration);
    }
    return {VmActionKind::Next, {}};
  }

  if (func == "SetScale" || func == "Zoom") {
    if (args.size() >= 3) {
      std::string name = args[0];
      float sx = static_cast<float>(variables_.evaluateInt(args[1])) / 100.0f;
      float sy = static_cast<float>(variables_.evaluateInt(args[2])) / 100.0f;
      float duration = args.size() >= 4
                           ? static_cast<float>(variables_.evaluateInt(args[3]))
                           : 0.0f;
      sceneGraph_.zoomEntity(name, sx, sy, duration);
    }
    return {VmActionKind::Next, {}};
  }

  if (func == "SetAlias") {
    if (args.size() >= 2) {
      sceneGraph_.setAlias(args[0], args[1]);
    }
    return {VmActionKind::Next, {}};
  }

  if (func == "Destroy" || func == "Delete") {
    if (!args.empty()) {
      sceneGraph_.destroyEntity(args[0]);
    }
    return {VmActionKind::Next, {}};
  }

  if (func == "Clear") {
    sceneGraph_.clear();
    return {VmActionKind::Next, {}};
  }

  // Audio Commands
  if (func == "PlayBgm" || func == "Bgm") {
    if (!args.empty()) {
      std::string path = variables_.evaluateString(args[0]);
      float fade = args.size() > 1
                       ? static_cast<float>(variables_.evaluateInt(args[1]))
                       : 0.0f;
      audioSystem_.playBgm(path, true, fade);
    }
    return {VmActionKind::Next, {}};
  }

  if (func == "StopBgm") {
    float fade = !args.empty()
                     ? static_cast<float>(variables_.evaluateInt(args[0]))
                     : 0.0f;
    audioSystem_.stopBgm(fade);
    return {VmActionKind::Next, {}};
  }

  if (func == "PlayVoice" || func == "Voice") {
    if (!args.empty()) {
      std::string path = variables_.evaluateString(args[0]);
      audioSystem_.playVoice(path);
    }
    return {VmActionKind::Next, {}};
  }

  if (func == "StopVoice") {
    audioSystem_.stopVoice();
    return {VmActionKind::Next, {}};
  }

  if (func == "PlaySE" || func == "SE") {
    if (!args.empty()) {
      std::string path = variables_.evaluateString(args[0]);
      int ch = args.size() > 1
                   ? static_cast<int>(variables_.evaluateInt(args[1]))
                   : 0;
      audioSystem_.playSe(path, ch);
    }
    return {VmActionKind::Next, {}};
  }

  // Variable Assignments & Setters
  if (func == "Set" || func == "SetVariable" || func == "VarSet") {
    if (args.size() >= 2) {
      std::string varName = args[0];
      auto val = variables_.evaluate(args[1]);
      variables_.set(varName, val);
    }
    return {VmActionKind::Next, {}};
  }

  if (func == "SetFlag") {
    if (args.size() >= 2) {
      std::string flagName = args[0];
      bool val = variables_.evaluateBool(args[1]);
      variables_.setFlag(flagName, val);
    }
    return {VmActionKind::Next, {}};
  }

  // User-defined functions are indexed as chapters by ScriptIndex. Calling
  // one pushes a return frame, so `ShowTitle()` / `TitleSelect()` execute their
  // authored bodies before the caller resumes. Built-ins above take priority.
  if (executor_ && executor_->index().findChapter(func))
    return {VmActionKind::CallChapter, func};

  return {VmActionKind::Next, {}};
}

SaveData ScriptVm::saveState() const {
  SaveData data;
  data.chapterName = std::string(currentChapter());
  data.position = executor_ ? executor_->remaining() : 0;
  data.integers = variables_.integers();
  data.strings = variables_.strings();
  data.flags = variables_.flags();
  data.activeSpeaker = std::string(dialogueSystem_.speaker());
  data.activeText = std::string(dialogueSystem_.fullText());
  data.activeVoice = std::string(dialogueSystem_.voicePath());
  data.backlog = dialogueSystem_.backlog();
  return data;
}

bool ScriptVm::loadState(const SaveData &data) {
  if (data.chapterName.empty() || !executor_)
    return false;

  variables_.clear();
  for (const auto &[k, v] : data.integers)
    variables_.setInt(k, v);
  for (const auto &[k, v] : data.strings)
    variables_.setString(k, v);
  for (const auto &[k, v] : data.flags)
    variables_.setFlag(k, v);

  dialogueSystem_.setDialogue(data.activeSpeaker, data.activeText,
                              data.activeVoice);

  return executor_->enterChapter(data.chapterName);
}

} // namespace N2System
