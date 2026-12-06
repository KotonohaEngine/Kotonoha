// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <RealLive/Compression.hpp>
#include <algorithm>
#include <cstdint>
#include <istream>
#include <map>
#include <ostream>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace RealLive {

inline std::string cgmName(std::string_view filename) {
  const auto slash = filename.find_last_of("/\\");
  if (slash != std::string_view::npos)
    filename.remove_prefix(slash + 1);
  std::string name(filename);
  for (char &ch : name)
    if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
  if (name.size() > 4 &&
      (name.substr(name.size() - 4) == ".G00" ||
       name.substr(name.size() - 4) == ".PDT"))
    name.resize(name.size() - 4);
  return name;
}

class CgmTable {
  std::map<std::string, int> entries_;
  std::set<int> flags_;
  std::set<int> viewed_;
  static std::uint32_t read32(const std::vector<std::uint8_t> &b,
                              std::size_t offset) {
    std::uint32_t result = 0;
    for (unsigned i = 0; i < 4; ++i)
      result |= std::uint32_t(b.at(offset + i)) << (i * 8);
    return result;
  }
public:
  static constexpr std::size_t maxEntries = 1000000;
  static CgmTable decode(const std::vector<std::uint8_t> &bytes) {
    if (bytes.size() < 0x28 ||
        std::string_view(reinterpret_cast<const char *>(bytes.data()), 7) !=
            "CGTABLE")
      throw std::runtime_error("Invalid RealLive CGM header");
    const std::size_t stride = bytes[7] == '2' ? 60 : 36;
    const std::size_t count = read32(bytes, 0x10);
    if (count > maxEntries)
      throw std::runtime_error("RealLive CGM record limit");
    CgmTable result;
    if (!count) return result;
    // The CGM payload begins with an eight-byte LZ header; its mask
    // starts at the same offset as the shared scenario decoder.
    std::vector<std::uint8_t> compressed(bytes.begin() + 0x20, bytes.end());
    const auto decoded = decompressRl(compressed, count * stride);
    for (std::size_t i = 0; i < count; ++i) {
      const auto offset = i * stride;
      auto begin = decoded.begin() + static_cast<std::ptrdiff_t>(offset);
      auto end = std::find(begin, begin + 32, std::uint8_t(0));
      const std::string name(begin, end);
      const auto flag = read32(decoded, offset + 32);
      if (name.empty() || flag > 0x7fffffffu)
        throw std::runtime_error("Invalid RealLive CGM record");
      const auto normalized = cgmName(name);
      if (normalized.empty()) throw std::runtime_error("Empty CGM name");
      const auto inserted = result.entries_.emplace(normalized, int(flag));
      if (!inserted.second && inserted.first->second != int(flag))
        throw std::runtime_error("Conflicting RealLive CGM entry");
      result.flags_.insert(int(flag));
    }
    return result;
  }
  int total() const { return static_cast<int>(entries_.size()); }
  int viewed() const { return static_cast<int>(viewed_.size()); }
  int percent() const { return total() ? viewed() * 100 / total() : 0; }
  int flag(std::string_view name) const {
    const auto it = entries_.find(cgmName(name));
    return it == entries_.end() ? -1 : it->second;
  }
  int status(std::string_view name) const {
    const int id = flag(name);
    return id < 0 ? -1 : int(viewed_.count(id) != 0);
  }
  bool mark(int id) {
    return flags_.count(id) != 0 && viewed_.insert(id).second;
  }
  const std::set<int> &flags() const { return flags_; }
  const std::set<int> &viewedFlags() const { return viewed_; }
  void merge(const std::set<int> &ids) {
    for (int id : ids) mark(id);
  }
};

inline void writeCgmProgress(std::ostream &out, const std::set<int> &flags) {
  if (flags.size() > CgmTable::maxEntries)
    throw std::runtime_error("RealLive CGM progress limit");
  out << "REALLIVE-CGM-PROGRESS-1\n" << flags.size() << '\n';
  for (int id : flags) {
    if (id < 0) throw std::runtime_error("Invalid CGM progress flag");
    out << id << '\n';
  }
  if (!out) throw std::runtime_error("Cannot write CGM progress");
}

inline std::set<int> readCgmProgress(std::istream &in) {
  std::string magic;
  std::size_t count = 0;
  if (!(in >> magic >> count) || magic != "REALLIVE-CGM-PROGRESS-1" ||
      count > CgmTable::maxEntries)
    throw std::runtime_error("Invalid CGM progress header");
  std::set<int> flags;
  for (std::size_t i = 0; i < count; ++i) {
    int id = -1;
    if (!(in >> id) || id < 0 || !flags.insert(id).second)
      throw std::runtime_error("Invalid CGM progress flag");
  }
  in >> std::ws;
  if (!in.eof()) throw std::runtime_error("Trailing CGM progress data");
  return flags;
}
} // namespace RealLive
