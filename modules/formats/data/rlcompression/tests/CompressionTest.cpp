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

// Encodes a token stream with the same repeating 256-byte XOR mask as the
// original compressor. Small fixtures never wrap the mask; this one crosses
// it several times, like a real scenario bytecode block.
struct LongVector {
  std::vector<std::uint8_t> encoded;
  std::string expected;
};

LongVector longVector() {
  LongVector vector;
  vector.encoded.assign(8, 0);
  std::size_t mask = 8;
  const auto put = [&](std::uint8_t raw) {
    vector.encoded.push_back(raw ^ RealLive::kXorMask[mask++ % 256]);
  };

  std::size_t token = 0;
  std::uint8_t flag = 0;
  std::vector<std::uint8_t> payload;
  const auto flush = [&]() {
    put(flag);
    for (const auto byte : payload)
      put(byte);
    flag = 0;
    payload.clear();
  };
  const auto literal = [&](std::uint8_t byte) {
    if (token != 0 && token % 8 == 0)
      flush();
    flag = static_cast<std::uint8_t>(flag | (1u << (token % 8)));
    payload.push_back(byte);
    vector.expected.push_back(static_cast<char>(byte));
    ++token;
  };
  const auto backref = [&](std::size_t distance, std::size_t count) {
    if (token != 0 && token % 8 == 0)
      flush();
    const unsigned code = static_cast<unsigned>(distance << 4) |
                          static_cast<unsigned>(count - 2);
    payload.push_back(static_cast<std::uint8_t>(code));
    payload.push_back(static_cast<std::uint8_t>(code >> 8));
    const std::size_t start = vector.expected.size() - distance;
    for (std::size_t i = 0; i < count; ++i)
      vector.expected.push_back(vector.expected[start + i]);
    ++token;
  };

  for (std::size_t i = 0; i < 300; ++i)
    literal(static_cast<std::uint8_t>(0x41 + i % 26));
  for (std::size_t i = 0; i < 160; ++i) {
    backref(1 + i % 7, 2 + i % 5);
    literal(static_cast<std::uint8_t>(0x30 + i % 10));
  }
  if (!payload.empty())
    flush();
  return vector;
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

    const auto longCase = longVector();
    const auto longDecoded =
        RealLive::decompressRl(longCase.encoded, longCase.expected.size());
    require(std::string(longDecoded.begin(), longDecoded.end()) ==
                longCase.expected,
            "XOR mask must repeat every 256 bytes across long scripts");

    RealLive::XorKey longKey[] = {
        {{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16}, 512, 16},
        {{}, -1, 0}};
    std::string keyed = longCase.expected;
    for (std::size_t i = 0; i < longKey[0].length; ++i)
      keyed[longKey[0].offset + i] ^= static_cast<char>(longKey[0].key[i]);
    const auto keyedDecoded = RealLive::decompressRl(
        longCase.encoded, longCase.expected.size(), longKey);
    require(std::string(keyedDecoded.begin(), keyedDecoded.end()) == keyed,
            "per-game XOR applies after a wrapped long decode");

    std::cout << "RealLive shared compression regressions passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "RealLive shared compression regression: " << error.what()
              << '\n';
    return 1;
  }
}
