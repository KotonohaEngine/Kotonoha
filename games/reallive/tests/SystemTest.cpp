// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include "RealLive/System.hpp"
#include <cassert>
#include <memory>
namespace {
std::string integer(int value) {
  std::string s = "$";
  s += char(255);
  for (int i = 0; i < 4; ++i)
    s += char(static_cast<unsigned>(value) >> (8 * i));
  return s;
}
std::string stringRef(int index) {
  return std::string("$", 1) + char(18) + '[' + integer(index) + ']';
}
std::unique_ptr<libreallive::CommandElement>
command(int op, std::initializer_list<std::string> args) {
  std::string s = "#";
  s += char(1);
  s += char(4);
  s += char(op);
  s += char(op >> 8);
  s += char(args.size());
  s += char(0);
  s += char(0);
  s += '(';
  bool first = true;
  for (const auto &p : args) {
    if (!first)
      s += ',';
    first = false;
    s += p;
  }
  s += ')';
  return std::unique_ptr<libreallive::CommandElement>(
      libreallive::BuildFunctionElement(s.c_str()));
}
} // namespace
int main() {
  RLMachine m;
  auto config = [](const std::string &key, int fallback) {
    if (key == "WINDOW.000.OPEN_ANM_TIME") return 450;
    if (key == "INIT_MESSAGE_SPEED") return 71;
    return fallback;
  };
  auto call = [&](int op, std::initializer_list<std::string> args) {
    return RealLive::systemCommand(m, *command(op, args), config,
        [](const std::string &key, int fallback, std::size_t index) {
          return key == "WINDOW_ATTR" ? 50 + static_cast<int>(index) : fallback;
        });
  };
  assert(call(0, {"\"Chapter\""}) && call(2, {stringRef(5)}));
  assert(m.GetStringValue(18, 5) == "Chapter");
  assert(call(1131, {"\"FOREGROUND\""}) && call(1133, {"\"BACKGROUND\""}));
  assert(call(1130, {stringRef(6)}) && call(1132, {stringRef(7)}));
  assert(m.GetStringValue(18, 6) == "FOREGROUND" &&
         m.GetStringValue(18, 7) == "BACKGROUND");
  assert(call(2600, {}) && m.store_register() == 71);
  assert(call(2612, {}) && m.store_register() == 52);
  assert(call(2257, {integer(1)}) && call(2357, {}) && m.store_register() == 1);
  assert(call(464, {integer(0)}) && m.store_register() == 450);
  assert(call(465, {integer(0), integer(1200)}));
  assert(call(464, {integer(0)}) && m.store_register() == 1200);
  assert(call(1301, {integer(0), "\"Yukito\""}));
  assert(call(1300, {integer(0), stringRef(1)}));
  assert(m.GetStringValue(18, 1) == "Yukito" &&
         RealLive::systemName(m, true, 0) == "Yukito");
  assert(call(1710, {integer(1), "\"Misuzu\""}));
  assert(call(1711, {integer(1), stringRef(2)}));
  assert(m.GetStringValue(18, 2) == "Misuzu");
  assert(call(2223, {integer(42)}));
  assert(call(2323, {}) && m.store_register() == 42);
  assert(call(461, {integer(0), integer(1)}));
  assert(call(460, {integer(0)}) && m.store_register() == 1);
  assert(call(
      2267, {integer(10), integer(20), integer(30), integer(180), integer(1)}));
  assert(call(2360, {}) && m.store_register() == 10);
  assert(call(2361, {}) && m.store_register() == 20);
  assert(call(2362, {}) && m.store_register() == 30);
  assert(call(2363, {}) && m.store_register() == 180);
  assert(call(2364, {}) && m.store_register() == 1);
  assert(call(2274, {integer(3), integer(0)}));
  assert(call(2374, {integer(3)}) && m.store_register() == 0);
  std::string interval = "a";
  interval += char(2);
  interval += '(';
  interval +=
      integer(0) + ',' + integer(10000) + ',' + integer(11) + ',' + integer(0);
  interval += ')';
  assert(call(800, {integer(5000), integer(0), integer(0), interval}) &&
         m.store_register() == 5);
  assert(call(800, {integer(10000), integer(0), integer(0), interval}) &&
         m.store_register() == 11);
  assert(!call(1700, {integer(0)}) && !call(1701, {integer(0)}) &&
         !call(1703, {integer(0)}) && !call(9876, {}));
}
