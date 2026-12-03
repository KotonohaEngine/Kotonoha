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
      if (ch == quote)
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

// Authored NSS scripts assign variables and branch on them. The strict call
// indexer only executes function invocations, so translate the small control
// subset used by title/menu scripts into generated host calls and labels
// before indexing. Loops run once: title selection assigns the destination
// variable inside its first pass, which the following `if` then observes.
std::string expandControlFlow(std::string source) {
  std::vector<std::string> input, output;
  std::istringstream in(source);
  for (std::string line; std::getline(in, line);)
    input.push_back(line);

  struct Block {
    int id = 0;
    bool closed = false;
  };
  std::vector<Block> blocks;
  std::size_t nextId = 0;
  auto emitBranch = [&](std::string_view line, std::string_view keyword) {
    const auto condition = conditionOf(line, keyword);
    if (condition.empty())
      return false;
    const std::string id = std::to_string(nextId++);
    const std::string truth = "__nss_true_" + id;
    const std::string otherwise = "__nss_false_" + id;
    const std::string end = "__nss_end_" + id;
    output.push_back("__if(" + quoted(condition) + ", " + quoted(truth) +
                     ", " + quoted(otherwise) + ");");
    output.push_back(truth + ":");
    blocks.push_back({static_cast<int>(nextId - 1), false});
    return true;
  };

  for (std::size_t i = 0; i < input.size(); ++i) {
    const std::string &line = input[i];
    const auto body = trim(line);
    if (body == "}") {
      if (!blocks.empty()) {
        auto &block = blocks.back();
        const auto next = i + 1 < input.size() ? trim(input[i + 1]) : "";
        const bool hasElse = next.substr(0, 4) == "else";
        if (!hasElse) {
          output.push_back("__nss_end_" + std::to_string(block.id) + ":");
          block.closed = true;
        }
      }
      output.push_back(line);
      continue;
    }
    if (body.substr(0, 7) == "else if") {
      if (!blocks.empty()) {
        const auto id = std::to_string(blocks.back().id);
        output.push_back("__goto(" + quoted("__nss_end_" + id) + ");");
        output.push_back("__nss_false_" + id + ":");
        blocks.pop_back();
      }
      if (emitBranch(body, "else if"))
        continue;
    }
    if (body.substr(0, 4) == "else" &&
        body.find('{') != std::string_view::npos) {
      if (!blocks.empty()) {
        const auto id = std::to_string(blocks.back().id);
        output.push_back("__goto(" + quoted("__nss_end_" + id) + ");");
        output.push_back("__nss_false_" + id + ":");
      }
      continue;
    }
    if (body.substr(0, 2) == "if" && emitBranch(body, "if"))
      continue;
    if (body.substr(0, 5) == "while" && emitBranch(body, "while"))
      continue;

    if (!body.empty() && (body[0] == '$' || body[0] == '#' ||
                          body[0] == '@')) {
      const auto eq = body.find('=');
      const auto semi = body.find(';');
      if (eq != std::string_view::npos &&
          semi != std::string_view::npos && eq < semi) {
        const auto name = trim(body.substr(0, eq));
        const auto expression = trim(body.substr(eq + 1, semi - eq - 1));
        if (!name.empty() && !expression.empty()) {
          output.push_back("__assign(" + quoted(name) + ", " +
                           quoted(expression) + ");");
          continue;
        }
      }
    }
    output.push_back(line);
  }
  std::ostringstream joined;
  for (const auto &line : output)
    joined << line << '\n';
  return joined.str();
}

} // namespace

void ScriptVm::loadScript(std::string source, std::string_view initialChapter,
                          bool permissive) {
  source_ = expandControlFlow(std::move(source));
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
  for (const auto &[name, entity] : sceneGraph_.entities()) {
    if (entity.type == EntityType::Choice && !entity.choiceOptions.empty())
      return entity.choiceOptions;
  }
  return {};
}

void ScriptVm::selectChoice(int index) {
  caseCutoff_ = 0;
  selectEndLabel_.clear();
  std::string choiceEntityName;
  std::string selectedOption;
  for (const auto &[name, entity] : sceneGraph_.entities()) {
    if (entity.type == EntityType::Choice && !entity.choiceOptions.empty()) {
      choiceEntityName = name;
      if (index >= 0 &&
          static_cast<std::size_t>(index) < entity.choiceOptions.size())
        selectedOption = entity.choiceOptions[index];
      break;
    }
  }

  if (!choiceEntityName.empty()) {
    sceneGraph_.destroyEntity(choiceEntityName);
  }

  variables_.setInt("$selected_choice", index);
  variables_.setString("@selected_option", selectedOption);

  // Source-level select/case blocks are represented as indexed case labels.
  // Jump into the chosen branch and skip the remaining cases through the
  // generated end label, mirroring the compiled Select/CaseStrategy flow.
  if (executor_ && !selectedOption.empty()) {
    const auto &indexMeta = executor_->index();
    const auto *chapter = indexMeta.findChapter(executor_->chapterName());
    const auto *info = chapter ? chapter->findCase(selectedOption) : nullptr;
    const auto *endLabel = info ? chapter->findLabel(info->endLabel) : nullptr;
    if (info && endLabel && executor_->jumpToLabel(selectedOption)) {
      // Stop before the next case body, not at the select's closing brace.
      const auto *chosen = chapter->findLabel(selectedOption);
      std::size_t cutoff = endLabel->offset;
      for (const auto &candidate : chapter->cases) {
        const auto *label = chapter->findLabel(candidate.name);
        if (label && chosen && label->offset > chosen->offset &&
            label->offset < cutoff)
          cutoff = label->offset;
      }
      caseCutoff_ = cutoff;
      selectEndLabel_ = info->endLabel;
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
  if (func == "CreateSprite" || func == "LoadImage" ||
      func == "CreateTexture") {
    if (!args.empty()) {
      std::string name = args[0];
      std::string path =
          args.size() > 1 ? variables_.evaluateString(args[1]) : "";
      auto *e = sceneGraph_.createEntity(name, EntityType::Sprite);
      e->imagePath = path;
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
        // name as the selectable option so the generic choice scene can show
        // the menu and the VM can jump to the matching case on selection.
        e->choiceOptions.push_back(variables_.evaluateString(name));
      } else {
        for (std::size_t i = 1; i < args.size(); ++i)
          e->choiceOptions.push_back(variables_.evaluateString(args[i]));
      }
    }
    return {VmActionKind::Pause, {}};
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
