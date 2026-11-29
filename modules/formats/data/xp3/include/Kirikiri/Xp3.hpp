#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Kirikiri {

// Outer header of a Kirikiri XP3 container, including the altered magic seen
// in PackinOne-protected titles. Only verifiable outer bytes are exposed; the
// encrypted index and payloads are deliberately not guessed.
struct Xp3Header {
  std::array<std::uint8_t, 8> magic{};
  std::uint64_t fileSize = 0;
  bool standardMagic = false;
};

bool parseXp3Header(const std::vector<std::uint8_t> &bytes, Xp3Header *out,
                    std::string *error);

// Searches a bounded window for the readable XP3 index chunk signature;
// protected archives return false without claiming the index is absent.
bool hasReadableIndex(const std::vector<std::uint8_t> &bytes);

struct Xp3Entry {
  std::uint32_t flags = 0;
  std::uint64_t offset = 0;
  std::uint64_t packedSize = 0;
  std::uint64_t logicalSize = 0;
  std::string name;
};
struct Xp3Directory {
  std::uint64_t entryCount = 0;
  std::vector<Xp3Entry> entries;
};
// Recovers a readable XP3 index with strict bounds checks. Returns false for
// protected archives whose index chunk is absent or malformed; a false result
// is not evidence that the entries themselves do not exist.
bool recoverXp3Directory(const std::vector<std::uint8_t> &bytes,
                         Xp3Directory *out, std::string *error);

} // namespace Kirikiri
