// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
// Independent C++17 reader for NitroSystem version-3 .pak archives.
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace NitroPak {

// One TOC record. `name` keeps the original Shift-JIS/CP932 bytes; callers
// that need UTF-8 should decode it through the engine text loader.
struct PakEntry {
  std::string name;
  std::uint64_t offset = 0;     // Offset inside the post-TOC data region.
  std::uint64_t size = 0;       // Plaintext byte count.
  std::uint64_t packedSize = 0; // Stored byte count (0 for raw entries).
  bool compressed = false;      // zlib stream vs. XOR-obfuscated stored bytes.
  std::uint8_t key[4] = {};     // Repeating XOR key used by stored entries.
};

// Read-only version-3 PAK reader. The in-memory parser uses C++17 and zlib;
// openFile uses the shared SDL-backed FileSystem source, also in standalone tests.
class PakArchive {
public:
  using RangeReader =
      std::function<std::vector<std::uint8_t>(std::uint64_t, std::size_t)>;
  static constexpr std::uint32_t kVersion3 = 3;
  static constexpr std::size_t kHeaderSize = 276;

  explicit PakArchive(std::vector<std::uint8_t> bytes);
  PakArchive(std::vector<std::uint8_t> headerAndToc,
             std::uint64_t archiveSize, RangeReader readRange);
  PakArchive(const std::uint8_t *data, std::size_t size);
  static PakArchive openFile(const std::filesystem::path &path);

  std::uint32_t version() const { return version_; }
  const std::string &title() const { return title_; }
  const std::vector<PakEntry> &entries() const { return entries_; }
  std::size_t dataOffset() const { return dataOffset_; }
  std::size_t dataSize() const { return dataSize_; }

  const PakEntry *find(std::string_view name) const;
  bool contains(std::string_view name) const;
  std::vector<std::string> names() const;
  std::vector<std::uint8_t> read(std::string_view name) const;
  std::vector<std::uint8_t> read(const PakEntry &entry) const;
  std::optional<std::pair<std::uint64_t, std::uint64_t>>
  storedRange(std::string_view name) const;

  // Fold '\\' to '/' and ASCII uppercase to lowercase for lookups.
  static std::string normalize(std::string_view name);

private:
  void parse();
  std::vector<std::uint8_t> readEntry(const PakEntry &entry) const;

  std::vector<std::uint8_t> bytes_;
  std::uint64_t archiveSize_ = 0;
  RangeReader readRange_;
  std::uint32_t version_ = 0;
  std::string title_;
  std::size_t dataOffset_ = 0;
  std::size_t dataSize_ = 0;
  std::vector<PakEntry> entries_;
  std::map<std::string, std::size_t> index_;
};

} // namespace NitroPak
