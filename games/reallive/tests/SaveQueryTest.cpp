// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include "RealLiveSaveQueries.hpp"
#include <iostream>
#include <stdexcept>
using namespace RealLive;
static void check(bool ok, const char *message) {
  if (!ok) throw std::runtime_error(message);
}
template <class F> static void rejects(F f) {
  try { f(); } catch (const std::exception &) { return; }
  throw std::runtime_error("Invalid save query accepted");
}
int main() {
  RLMemory live, saved;
  saved.SetIntValue(libreallive::IntMemRef(0, 4), 81);
  saved.SetIntValue(libreallive::IntMemRef(0, 5), -7);
  saved.SetStringValue(18, 1, std::string("A\0B", 3));
  live.SetIntValue(libreallive::IntMemRef(0, 7), 99);
  SavedFlagCopies copy;
  copy.addInteger(saved, {&live, 0, 4}, {&live, 0, 7}, 3);
  copy.addString(saved, {&live, 18, 1}, {&live, 18, 9}, 2);
  check(live.GetIntValue(libreallive::IntMemRef(0, 7)) == 99, "staged");
  copy.apply();
  check(live.GetIntValue(libreallive::IntMemRef(0, 7)) == 81 &&
        live.GetIntValue(libreallive::IntMemRef(0, 8)) == -7 &&
        live.GetIntValue(libreallive::IntMemRef(0, 9)) == 0, "integer copy");
  check(live.GetStringValue(18, 9) == std::string("A\0B", 3) &&
        live.GetStringValue(18, 10).empty(), "binary string copy");
  SavedFlagCopies packed;
  saved.SetIntValue(libreallive::IntMemRef(26, 15), 1);
  packed.addInteger(saved, {&live, 26, 15}, {&live, 26, 30}, 1);
  packed.apply();
  check(live.GetIntValue(libreallive::IntMemRef(26, 30)) == 1, "packed copy");
  rejects([&]{ copy.addInteger(saved, {&live, 0, -1}, {&live, 0, 0}, 1); });
  rejects([&]{ copy.addString(saved, {&live, 18, 0}, {&live, 18, 0}, -1); });
  rejects([&]{ copy.addString(saved, {&live, 18, 0}, {&live, 18, 0}, 100001); });
  std::string snapshot = "AIRSES02";
  snapshot.append("x\0y", 3);
  std::ostringstream out;
  out << "REALLIVE-PRESENTATION-7 " << std::quoted(snapshot) << " remainder";
  check(presentationSaveSnapshot(out.str()) == snapshot, "binary snapshot prefix");
  rejects([&]{ (void)presentationSaveSnapshot("REALLIVE-PRESENTATION-9 \"AIRSES02\""); });
  rejects([&]{ (void)presentationSaveSnapshot("REALLIVE-PRESENTATION-7 AIRSES02"); });
  const auto stamp = saveFileCalendar(std::filesystem::file_time_type::clock::now());
  check(stamp[0] >= 1970 && stamp[1] >= 1 && stamp[1] <= 12, "file calendar");
  std::cout << "RealLive save queries passed\n";
}
