// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>
namespace N2System {
enum class ArchiveFormat { AFS, NPA, SG_NPA };
struct ArchiveEntry {
  std::string name;
  // Physical start and logical (unpacked for compressed NPA) byte count.
  std::uint64_t offset = 0, size = 0;
  // Physical byte count inside the archive. Zero for AFS/SG-NPA and for
  // uncompressed NPA records where it equals size.
  std::uint64_t packedSize = 0;
  // Encrypted NPA: length of the substituted prefix (0x1000 + raw name
  // length); zero when the entry is not encrypted.
  std::uint32_t encryptedPrefix = 0;
  // Encrypted NPA: per-entry key derived from NameKey, raw name and size.
  std::uint8_t fileKey = 0;
};

// Neutral access to the solved substitution tables, used by synthetic tests
// and archive tooling. Contains no game assets, only cipher permutations.
const std::uint8_t *npaCipherTable(std::string_view name);

// Abstract random-access byte source for streaming archive reads without
// loading multi-hundred-megabyte archives into memory.
class ArchiveSource {
public:
  virtual ~ArchiveSource() = default;
  virtual std::uint64_t size() const = 0;
  virtual std::size_t readAt(std::uint64_t offset, std::uint8_t *buffer,
                             std::size_t count) const = 0;
};

// Read-only streaming AFS, classic NPA\x01 (including encrypted/compressed
// Nitroplus archives), and Steins;Gate SG-NPA reader.
// Legacy filename bytes are preserved; lookup folds ASCII and slashes.
class Archive {
public:
  explicit Archive(std::vector<std::uint8_t> bytes);
  explicit Archive(std::shared_ptr<ArchiveSource> source);

  ArchiveFormat format() const { return format_; }
  // Title-specific substitution table selected for encrypted NPA archives.
  // Empty for AFS/SG-NPA or unencrypted NPA files.
  std::string_view npaCipher() const noexcept { return npaCipher_; }
  const std::vector<ArchiveEntry> &entries() const { return entries_; }
  const ArchiveEntry *find(std::string_view name) const;
  bool contains(std::string_view name) const;
  std::vector<std::uint8_t> read(std::string_view name) const;
  std::vector<std::uint8_t> read(const ArchiveEntry &entry) const;
  // Import standard AFS "name,index" aliases; parsed transactionally.
  // Call while configuring mounts, before concurrent runtime reads.
  void addAfsNames(std::string_view ini);
  std::vector<std::string> names() const;
  // Read a range directly from the archive without copying the whole asset.
  // For SG-NPA entries, performs O(1) seekable XOR decryption in place; the
  // same is true for uncompressed encrypted NPA entries. Compressed NPA
  // entries must be inflated in full before a range can be served.
  std::size_t readAt(const ArchiveEntry &entry, std::uint64_t offset,
                     std::uint8_t *buffer, std::size_t capacity) const;
  static std::string normalize(std::string_view name);

private:
  void init();
  void parseAfs();
  void parseNpa();
  int detectNpaTable() const;
  void parseSgNpa();
  std::vector<std::uint8_t> inflateNpa(const ArchiveEntry &entry) const;
  void check(std::uint64_t offset, std::uint64_t size) const;
  std::vector<std::uint8_t> readSource(std::uint64_t offset,
                                       std::size_t size) const;
  void add(ArchiveEntry entry);

  std::shared_ptr<ArchiveSource> source_;
  std::uint64_t totalSize_ = 0;
  ArchiveFormat format_ = ArchiveFormat::AFS;
  // Index into the neutral NPA cipher table catalogue; auto-detected from
  // zlib headers / printable payloads when an encrypted NPA is parsed.
  int npaTable_ = 0;
  std::string_view npaCipher_;
  std::vector<ArchiveEntry> entries_;
  std::map<std::string, std::size_t> index_;
};
} // namespace N2System
