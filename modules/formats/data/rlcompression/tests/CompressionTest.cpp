// Synthetic RealLive XOR/LZSS vectors; no proprietary data is required.
#include <RealLive/Compression.hpp>

#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {

void require(bool result, const char *message) {
  if (!result)
    throw std::runtime_error(message);
}

std::vector<std::uint8_t> literals(std::string_view value) {
  require(!value.empty() && value.size() <= 8, "literal fixture length");
  std::vector<std::uint8_t> encoded(9, 0);
  encoded[8] = static_cast<std::uint8_t>((1u << value.size()) - 1u);
  for (std::size_t i = 0; i < value.size(); ++i)
    encoded.push_back(
        static_cast<std::uint8_t>(value[i]) ^ RealLive::kXorMask[9 + i]);
  return encoded;
}

std::string decode(const std::vector<std::uint8_t> &bytes, std::size_t size,
                   const RealLive::XorKey *key = nullptr) {
  const auto out = RealLive::decompressRl(bytes, size, key);
  return std::string(out.begin(), out.end());
}

template <typename F> void rejects(F operation, const char *message) {
  bool threw = false;
  try {
    operation();
  } catch (const std::runtime_error &) {
    threw = true;
  }
  require(threw, message);
}

} // namespace

int main() {
  try {
    const auto abc = literals("ABC");
    require(decode(abc, 3) == "ABC", "literals decode correctly");
    require(decode(abc, 0).empty(), "empty output is accepted");
    auto trailing = abc;
    trailing.push_back('X');
    require(decode(trailing, 3) == "ABC",
            "trailing archive padding stays compatible");

    auto repeated = literals("AB");
    repeated[8] = 0x03; // bit 2 is a back-reference
    repeated.push_back(0x24 ^ RealLive::kXorMask[11]);
    repeated.push_back(0x00 ^ RealLive::kXorMask[12]);
    require(decode(repeated, 8) == "ABABABAB",
            "overlapping LZ back-references decode correctly");

    auto missingLiteral = abc;
    missingLiteral.pop_back();
    rejects([&] { (void)decode(missingLiteral, 3); },
            "incomplete literal payload must be rejected");
    rejects([&] { (void)decode(std::vector<std::uint8_t>(8, 0), 1); },
            "truncated archive header must be rejected");

    std::vector<std::uint8_t> zeroDistance(9, 0);
    zeroDistance.push_back(RealLive::kXorMask[9]);
    zeroDistance.push_back(RealLive::kXorMask[10]);
    rejects([&] { (void)decode(zeroDistance, 2); },
            "zero-distance back-reference must be rejected");

    std::vector<std::uint8_t> tooFar(9, 0);
    tooFar.push_back(0x10 ^ RealLive::kXorMask[9]);
    tooFar.push_back(RealLive::kXorMask[10]);
    rejects([&] { (void)decode(tooFar, 2); },
            "back-reference before output must be rejected");

    auto nine = literals("ABCDEFGH");
    nine.push_back(0x01 ^ RealLive::kXorMask[17]);
    nine.push_back('I' ^ RealLive::kXorMask[18]);
    require(decode(nine, 9) == "ABCDEFGHI",
            "decoder must reload flags at token boundaries");
    nine.pop_back();
    rejects([&] { (void)decode(nine, 9); },
            "truncated final token must be rejected");

    RealLive::XorKey key[] = {{{}, 256, 16}, {{}, -1, 0}};
    require(decode(abc, 3, key) == "ABC",
            "short scripts skip per-game XOR ranges safely");

    std::cout << "RealLive shared compression regressions passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "RealLive shared compression regression: " << error.what()
              << '\n';
    return 1;
  }
}
