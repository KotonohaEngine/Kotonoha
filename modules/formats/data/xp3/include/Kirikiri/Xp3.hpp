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

} // namespace Kirikiri
