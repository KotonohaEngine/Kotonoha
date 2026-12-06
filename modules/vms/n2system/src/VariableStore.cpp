// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <N2System/VariableStore.hpp>
#include <algorithm>
#include <cctype>
#include <limits>
#include <initializer_list>
#include <utility>
#include <sstream>
#include <stdexcept>
#include <vector>

namespace N2System {

std::string VariableStore::normalizeName(std::string_view name) {
  std::string res(name);
  while (!res.empty() && (res.front() == ' ' || res.front() == '\t'))
    res.erase(res.begin());
  while (!res.empty() && (res.back() == ' ' || res.back() == '\t'))
    res.pop_back();
  return res;
}

void VariableStore::setInt(std::string_view name, int64_t value) {
  const auto norm = normalizeName(name);
  if (!norm.empty())
    integers_[norm] = value;
}

int64_t VariableStore::getInt(std::string_view name,
                              int64_t defaultValue) const {
  const auto norm = normalizeName(name);
  const auto it = integers_.find(norm);
  if (it != integers_.end())
    return it->second;
  return defaultValue;
}

void VariableStore::setString(std::string_view name, std::string_view value) {
  const auto norm = normalizeName(name);
  if (!norm.empty())
    strings_[norm] = std::string(value);
}

std::string VariableStore::getString(std::string_view name,
                                     std::string_view defaultValue) const {
  const auto norm = normalizeName(name);
  const auto it = strings_.find(norm);
  if (it != strings_.end())
    return it->second;
  return std::string(defaultValue);
}

void VariableStore::setFlag(std::string_view name, bool value) {
  const auto norm = normalizeName(name);
  if (!norm.empty())
    flags_[norm] = value;
}

bool VariableStore::getFlag(std::string_view name, bool defaultValue) const {
  const auto norm = normalizeName(name);
  const auto it = flags_.find(norm);
  if (it != flags_.end())
    return it->second;
  return defaultValue;
}

void VariableStore::set(std::string_view name, const VarValue &value) {
  const auto norm = normalizeName(name);
  if (norm.empty())
    return;
  integers_.erase(norm);
  strings_.erase(norm);
  flags_.erase(norm);
  if (norm.front() == '@') {
    if (const auto *p = std::get_if<std::string>(&value))
      strings_[norm] = *p;
    else if (const auto *p = std::get_if<int64_t>(&value))
      strings_[norm] = std::to_string(*p);
    else
      strings_[norm] = std::get<bool>(value) ? "true" : "false";
  } else if (norm.front() == '#') {
    if (const auto *p = std::get_if<bool>(&value))
      flags_[norm] = *p;
    else if (const auto *p = std::get_if<int64_t>(&value))
      flags_[norm] = *p != 0;
    else
      flags_[norm] = !std::get<std::string>(value).empty();
  } else if (const auto *p = std::get_if<std::string>(&value)) {
    strings_[norm] = *p;
  } else if (const auto *p = std::get_if<int64_t>(&value)) {
    integers_[norm] = *p;
  } else {
    // Preserve the numeric behavior of existing $ boolean assignments.
    integers_[norm] = std::get<bool>(value) ? 1 : 0;
  }
}

VarValue VariableStore::get(std::string_view name) const {
  const auto norm = normalizeName(name);
  if (!norm.empty() && norm.front() == '@')
    return getString(norm);
  if (!norm.empty() && norm.front() == '#')
    return getFlag(norm);
  if (const auto it = strings_.find(norm); it != strings_.end())
    return it->second;
  return getInt(norm);
}

bool VariableStore::has(std::string_view name) const {
  const auto norm = normalizeName(name);
  return integers_.count(norm) || strings_.count(norm) || flags_.count(norm);
}

void VariableStore::clear() {
  integers_.clear();
  strings_.clear();
  flags_.clear();
}

VarValue VariableStore::evaluate(std::string_view expr) const {
  std::string s(expr);
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
    s.erase(s.begin());
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t'))
    s.pop_back();

  if (s.empty())
    return int64_t(0);

  // Find the rightmost operator at a precedence level, ignoring quoted
  // strings, parenthesized subexpressions and unary signs. Splitting at the
  // rightmost operator makes operators of equal precedence left-associative.
  auto findBinary = [&](std::initializer_list<std::string_view> operators) {
    std::pair<std::size_t, std::string_view> found{std::string::npos, {}};
    char quote = 0;
    int depth = 0;
    char previous = 0;
    for (std::size_t i = 0; i < s.size(); ++i) {
      const char c = s[i];
      if (quote) {
        if (c == '\\' && i + 1 < s.size())
          ++i;
        else if (c == quote) {
          quote = 0;
          previous = c;
        }
        continue;
      }
      if (c == '"' || c == '\'') {
        quote = c;
        continue;
      }
      if (c == '(') {
        ++depth;
      } else if (c == ')') {
        --depth;
      } else if (depth == 0) {
        std::string_view op;
        const auto two = std::string_view(s).substr(i, 2);
        if (two == "||" || two == "&&" || two == "==" || two == "!=" ||
            two == "<=" || two == ">=")
          op = two;
        else if (std::string_view("+-*/%<>").find(c) != std::string_view::npos)
          op = std::string_view(s).substr(i, 1);
        if (!op.empty()) {
          const bool unary = (c == '+' || c == '-') &&
              (previous == 0 ||
               std::string_view("(+-*/%<>=!&|").find(previous) != std::string_view::npos);
          if (!unary && std::find(operators.begin(), operators.end(), op) != operators.end())
            found = {i, op};
          i += op.size() - 1;
        }
      }
      if (!std::isspace(static_cast<unsigned char>(c)))
        previous = c;
    }
    return found;
  };
  auto leftRight = [&](std::size_t pos, std::string_view op) {
    return std::make_pair(std::string_view(s).substr(0, pos),
                          std::string_view(s).substr(pos + op.size()));
  };

  if (auto [pos, op] = findBinary({"||"}); pos != std::string::npos) {
    auto [left, right] = leftRight(pos, op);
    return evaluateBool(left) || evaluateBool(right);
  }
  if (auto [pos, op] = findBinary({"&&"}); pos != std::string::npos) {
    auto [left, right] = leftRight(pos, op);
    return evaluateBool(left) && evaluateBool(right);
  }
  if (auto [pos, op] = findBinary({"==", "!="}); pos != std::string::npos) {
    auto [left, right] = leftRight(pos, op);
    const bool equal = evaluate(left) == evaluate(right);
    return op == "==" ? equal : !equal;
  }
  if (auto [pos, op] = findBinary({"<", "<=", ">", ">="}); pos != std::string::npos) {
    auto [left, right] = leftRight(pos, op);
    const auto a = evaluateInt(left), b = evaluateInt(right);
    if (op == "<") return a < b;
    if (op == "<=") return a <= b;
    if (op == ">") return a > b;
    return a >= b;
  }
  constexpr auto lo = std::numeric_limits<int64_t>::min();
  constexpr auto hi = std::numeric_limits<int64_t>::max();
  if (auto [pos, op] = findBinary({"+", "-"}); pos != std::string::npos) {
    auto [left, right] = leftRight(pos, op);
    if (op == "+" &&
        (std::holds_alternative<std::string>(evaluate(left)) ||
         std::holds_alternative<std::string>(evaluate(right))))
      return evaluateString(left) + evaluateString(right);
    const auto a = evaluateInt(left), b = evaluateInt(right);
    if (op == "+") {
      if ((b > 0 && a > hi - b) || (b < 0 && a < lo - b))
        return int64_t(0);
      return a + b;
    }
    if ((b < 0 && a > hi + b) || (b > 0 && a < lo + b))
      return int64_t(0);
    return a - b;
  }
  if (auto [pos, op] = findBinary({"*", "/", "%"}); pos != std::string::npos) {
    auto [left, right] = leftRight(pos, op);
    const auto a = evaluateInt(left), b = evaluateInt(right);
    if (op == "*") {
      if ((a > 0 && b > 0 && a > hi / b) ||
          (a > 0 && b < 0 && b < lo / a) ||
          (a < 0 && b > 0 && a < lo / b) ||
          (a < 0 && b < 0 && a < hi / b))
        return int64_t(0);
      return a * b;
    }
    if (b == 0 || (a == lo && b == -1))
      return int64_t(0);
    return op == "/" ? a / b : a % b;
  }

  if (s.front() == '!')
    return !evaluateBool(s.substr(1));
  if (s.front() == '(' && s.back() == ')')
    return evaluate(s.substr(1, s.size() - 2));
  // Operators were removed first, so adjacent quoted literals can be
  // compared or concatenated without mistaking the entire expression for one.
  if (s.size() >= 2 && ((s.front() == '"' && s.back() == '"') ||
                         (s.front() == '\'' && s.back() == '\''))) {
    std::string result;
    for (std::size_t i = 1; i + 1 < s.size(); ++i) {
      if (s[i] == '\\' && i + 2 < s.size() &&
          (s[i + 1] == s.front() || s[i + 1] == '\\'))
        ++i;
      result.push_back(s[i]);
    }
    return result;
  }
  if (s == "true" || s == "TRUE")
    return true;
  if (s == "false" || s == "FALSE")
    return false;

  // Numeric literal
  bool isNum = true;
  std::size_t startIdx = 0;
  if (s[0] == '-' || s[0] == '+')
    startIdx = 1;
  if (startIdx >= s.size())
    isNum = false;
  for (std::size_t i = startIdx; i < s.size(); ++i) {
    if (!std::isdigit(static_cast<unsigned char>(s[i]))) {
      isNum = false;
      break;
    }
  }
  if (isNum) {
    try {
      return std::stoll(s);
    } catch (...) {
      return int64_t(0);
    }
  }

  // Unary signs on nonliteral expressions.
  if (s.front() == '+' || s.front() == '-') {
    const auto value = evaluateInt(s.substr(1));
    if (s.front() == '+')
      return value;
    return value == lo ? int64_t(0) : -value;
  }

  // Variable lookup (NsScript variables start with $, @, or #)
  if (!s.empty() && (s[0] == '$' || s[0] == '@' || s[0] == '#'))
    return get(s);
  if (integers_.count(s) || strings_.count(s) || flags_.count(s))
    return get(s);
  return std::string(s);
}

bool VariableStore::evaluateBool(std::string_view expression) const {
  auto val = evaluate(expression);
  if (auto pb = std::get_if<bool>(&val))
    return *pb;
  if (auto pi = std::get_if<int64_t>(&val))
    return *pi != 0;
  if (auto ps = std::get_if<std::string>(&val))
    return !ps->empty() && *ps != "false" && *ps != "FALSE" && *ps != "0";
  return false;
}

int64_t VariableStore::evaluateInt(std::string_view expression) const {
  auto val = evaluate(expression);
  if (auto pi = std::get_if<int64_t>(&val))
    return *pi;
  if (auto pb = std::get_if<bool>(&val))
    return *pb ? 1 : 0;
  if (auto ps = std::get_if<std::string>(&val)) {
    try {
      return std::stoll(*ps);
    } catch (...) {
      return 0;
    }
  }
  return 0;
}

std::string VariableStore::evaluateString(std::string_view expression) const {
  auto val = evaluate(expression);
  if (auto ps = std::get_if<std::string>(&val))
    return *ps;
  if (auto pi = std::get_if<int64_t>(&val))
    return std::to_string(*pi);
  if (auto pb = std::get_if<bool>(&val))
    return *pb ? "true" : "false";
  return std::string();
}

} // namespace N2System
