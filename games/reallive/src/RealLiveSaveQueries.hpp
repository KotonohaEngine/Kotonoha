// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include "machine/reference.h"
#include <RealLive/IntegerRanges.hpp>
#include <RealLive/Calendar.hpp>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <utility>
#include <vector>

namespace RealLive {

// Read only the VM state from a Kotonoha presentation save. The caller
// validates the complete snapshot in an isolated Session before accessing it.
inline std::string presentationSaveSnapshot(const std::string &data) {
  std::istringstream in(data);
  std::string version, snapshot;
  if (!(in >> version) || version.size() != 23 ||
      version.compare(0, 22, "REALLIVE-PRESENTATION-") != 0 ||
      version.back() < '1' || version.back() > '8')
    throw std::runtime_error("Invalid RealLive presentation save version");
  in >> std::ws;
  if (in.peek() != '"' || !(in >> std::quoted(snapshot)) ||
      snapshot.size() < 8 || snapshot.size() > 64u * 1024u * 1024u ||
      (snapshot.compare(0, 8, "AIRSES01") && snapshot.compare(0, 8, "AIRSES02")))
    throw std::runtime_error("Invalid RealLive presentation snapshot");
  return snapshot;
}

inline CalendarFields saveFileCalendar(std::filesystem::file_time_type timestamp) {
  using namespace std::chrono;
  // C++17 lacks file_clock::to_sys. Sample the two clocks together, retaining
  // the file modification time as a portable fallback for legacy .vn saves.
  const auto systemNow = system_clock::now();
  const auto fileNow = std::filesystem::file_time_type::clock::now();
  return localCalendarFields(systemNow +
      duration_cast<system_clock::duration>(timestamp - fileNow));
}

class SavedFlagCopies {
  std::vector<std::pair<IntReferenceIterator, int>> integers_;
  std::vector<std::pair<StringReferenceIterator, std::string>> strings_;
  static constexpr std::size_t maxCopies = 100000;
  static void range(int bank, int index, int count) {
    if (count < 0 || bank < 0 || index < 0 ||
        static_cast<std::int64_t>(index) + count > 1000001)
      throw std::out_of_range("Invalid RealLive saved flag range");
  }
  void budget(int count) const {
    if (count < 0 || static_cast<std::size_t>(count) >
        maxCopies - integers_.size() - strings_.size())
      throw std::out_of_range("RealLive saved flag copy limit");
  }
public:
  void addInteger(const RLMemory &saved, IntReferenceIterator src,
                  IntReferenceIterator dst, int count) {
    budget(count);
    range(src.bank(), src.index(), count);
    range(dst.bank(), dst.index(), count);
    checkedIntegerSequence(src, 1, static_cast<std::size_t>(count));
    checkedIntegerSequence(dst, 1, static_cast<std::size_t>(count));
    const libreallive::IntMemRef source(src.bank(), src.index());
    const libreallive::IntMemRef target(dst.bank(), dst.index());
    if (source.type() > 4 || target.type() > 4)
      throw std::out_of_range("Invalid RealLive saved integer access");
    for (int n = 0; n < count; ++n)
      integers_.emplace_back(dst + n,
          saved.GetIntValue(libreallive::IntMemRef(src.bank(), src.index() + n)));
  }
  void addString(const RLMemory &saved, StringReferenceIterator src,
                 StringReferenceIterator dst, int count) {
    budget(count);
    range(src.bank(), src.index(), count);
    range(dst.bank(), dst.index(), count);
    for (int n = 0; n < count; ++n) {
      auto found = saved.strings.find({src.bank(), src.index() + n});
      strings_.emplace_back(dst + n,
          found == saved.strings.end() ? std::string{} : found->second);
    }
  }
  void apply() {
    for (const auto &entry : integers_) *entry.first = entry.second;
    for (const auto &entry : strings_) *entry.first = entry.second;
  }
};
} // namespace RealLive
