// Synthetic compiled TJS2100 vectors derived from REA of nekopara_vol0.exe.
#include <Kirikiri/Tjs2100.hpp>

#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool value, const std::string &message) {
  if (!value)
    throw std::runtime_error(message);
}

void put32(std::vector<std::uint8_t> &out, std::uint32_t value) {
  for (std::size_t b = 0; b < 4; ++b)
    out.push_back(static_cast<std::uint8_t>(value >> (8 * b)));
}

void append(std::vector<std::uint8_t> &out, const char *text,
            std::size_t length) {
  for (std::size_t i = 0; i < length; ++i)
    out.push_back(static_cast<std::uint8_t>(text[i]));
}

std::vector<std::uint8_t> build() {
  std::vector<std::uint8_t> out;
  append(out, "TJS2100", 8);
  put32(out, 0x24); // 12 + (8+4) + (8+4)
  append(out, "DATA", 4);
  put32(out, 12);
  append(out, "data", 4);
  append(out, "OBJS", 4);
  put32(out, 12);
  append(out, "code", 4);
  return out;
}

} // namespace

int main() {
  try {
    Kirikiri::TjsCompiled compiled;
    std::string error;
    require(Kirikiri::parseTjs2100(build(), &compiled, &error),
            "synthetic TJS2100 must parse: " + error);
    require(compiled.declaredSize == 0x24 && compiled.chunks.size() == 2 &&
                compiled.chunks[0].tag == "DATA" &&
                compiled.chunks[0].payload == std::vector<std::uint8_t>(
                    {'d', 'a', 't', 'a'}) &&
                compiled.chunks[1].tag == "OBJS",
            "TJS2100 chunks must round-trip");
    auto bad = build();
    bad[0] = 0;
    require(!Kirikiri::parseTjs2100(bad, &compiled, &error),
            "bad magic must be rejected");
    bad = build();
    bad[8] = 0xff;
    require(!Kirikiri::parseTjs2100(bad, &compiled, &error),
            "out-of-range declared size must be rejected");
    require(!Kirikiri::parseTjs2100(std::vector<std::uint8_t>(8, 0), &compiled,
                                    &error),
            "truncated header must be rejected");

    bad = build();
    bad[16] = 4;
    require(!Kirikiri::parseTjs2100(bad, &compiled, &error),
            "chunk size shorter than its header must fail");
    bad = build();
    bad.push_back(0);
    require(!Kirikiri::parseTjs2100(bad, &compiled, &error),
            "trailing bytes must fail");
    bad = build();
    bad[24] = 'X';
    require(!Kirikiri::parseTjs2100(bad, &compiled, &error),
            "invalid object chunk tag must fail");

    std::cout << "TJS2100 container regressions passed\n";
    return 0;
  } catch (const std::exception &failure) {
    std::cerr << "TJS2100 container regression: " << failure.what() << '\n';
    return 1;
  }
}
