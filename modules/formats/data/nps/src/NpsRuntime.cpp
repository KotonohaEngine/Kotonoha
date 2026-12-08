#include <NitroPak/NpsRuntime.hpp>

#include <algorithm>
#include <cctype>

namespace NitroPak {
namespace {

bool isNpsHref(const std::string &href) {
  if (href.size() < 4)
    return false;
  std::string tail = href.substr(href.size() - 4);
  for (char &ch : tail)
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return tail == ".nps";
}

} // namespace

void NpsRuntime::applyOperator(const std::string &value) {
  // OPERATOR="ambitionOP=0;flag=1" assigns neutral string variables. Values
  // stay strings: the script never executes code in the shared module.
  std::size_t cursor = 0;
  while (cursor < value.size()) {
    const auto end = value.find(';', cursor);
    const auto stop = end == std::string::npos ? value.size() : end;
    const auto item = value.substr(cursor, stop - cursor);
    cursor = end == std::string::npos ? value.size() : end + 1;
    const auto eq = item.find('=');
    if (eq == std::string::npos)
      continue;
    auto key = item.substr(0, eq);
    auto data = item.substr(eq + 1);
    const auto trim = [](std::string &text) {
      const auto first = text.find_first_not_of(" \t\r\n");
      const auto last = text.find_last_not_of(" \t\r\n");
      text = first == std::string::npos
                 ? std::string{}
                 : text.substr(first, last - first + 1);
    };
    trim(key);
    trim(data);
    if (!key.empty())
      variables_[key] = data;
  }
}

void NpsRuntime::load(std::vector<NpsCommand> commands) {
  commands_ = std::move(commands);
  markers_.clear();
  variables_.clear();
  choices_.clear();
  index_ = 0;
  for (std::size_t i = 0; i < commands_.size(); ++i) {
    if (commands_[i].tag != "marker")
      continue;
    const auto name = commands_[i].attributes.find("name");
    if (name != commands_[i].attributes.end())
      markers_[name->second] = i + 1;
  }
}

std::optional<std::string> NpsRuntime::nextPredictableBackground() const {
  if (!choices_.empty())
    return std::nullopt;
  for (std::size_t i = index_; i < commands_.size(); ++i) {
    const auto &command = commands_[i];
    if (command.tag == "marker" || command.tag == "choice")
      return std::nullopt;
    if (command.tag == "a") {
      const auto href = command.attributes.find("href");
      if (href != command.attributes.end() && isNpsHref(href->second))
        return std::nullopt;
    }
    if (command.tag == "background" || command.tag == "bg") {
      const auto source = command.attributes.find("src");
      if (source != command.attributes.end() && !source->second.empty())
        return source->second;
      return std::nullopt;
    }
  }
  return std::nullopt;
}

NpsRuntime::Step NpsRuntime::advance() {
  while (index_ < commands_.size()) {
    const auto &command = commands_[index_++];
    const auto attribute = [&](const char *key) -> std::string {
      const auto it = command.attributes.find(key);
      return it == command.attributes.end() ? std::string{} : it->second;
    };
    if (command.tag == "marker")
      continue;
    if (!command.text.empty()) {
      Step step;
      step.kind = StepKind::Text;
      step.text = command.text;
      return step;
    }
    if (command.tag == "choice") {
      choices_.clear();
      for (std::size_t i = index_ - 1;
           i < commands_.size() && commands_[i].tag == "choice"; ++i) {
        choices_.push_back(commands_[i]);
        ++index_;
      }
      Step step;
      step.kind = StepKind::Choice;
      return step;
    }
    const auto op = command.attributes.find("operator");
    if (op != command.attributes.end())
      applyOperator(op->second);
    if (command.tag == "a") {
      const auto href = command.attributes.find("href");
      if (href != command.attributes.end() && isNpsHref(href->second)) {
        Step step;
        step.kind = StepKind::External;
        step.parameter = href->second;
        return step;
      }
    }
    if (command.tag == "background" || command.tag == "bg") {
      Step step;
      step.kind = StepKind::Background;
      step.parameter = attribute("src");
      return step;
    }
    if (command.tag == "clear") {
      Step step;
      step.kind = StepKind::Clear;
      return step;
    }
    if (command.tag == "wait") {
      Step step;
      step.kind = StepKind::Wait;
      step.parameter = attribute("time");
      return step;
    }
    if (command.tag == "bgm") {
      Step step;
      step.kind = StepKind::Bgm;
      step.parameter = attribute("src");
      return step;
    }
    if (command.tag == "wipe") {
      Step step;
      step.kind = StepKind::Transition;
      step.parameter = attribute("effect");
      return step;
    }
    // Unknown tags are inert metadata; keep walking the command stream.
  }
  Step step;
  step.kind = StepKind::End;
  return step;
}

std::string NpsRuntime::select(std::size_t index) {
  std::string destination;
  if (index < choices_.size()) {
    const auto href = choices_[index].attributes.find("href");
    if (href != choices_[index].attributes.end())
      destination = href->second;
  }
  variables_["$selected_choice"] = std::to_string(index);
  choices_.clear();
  const auto marker = markers_.find(destination);
  if (marker != markers_.end())
    index_ = marker->second;
  return destination;
}

} // namespace NitroPak
