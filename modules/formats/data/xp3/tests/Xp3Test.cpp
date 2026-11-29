// Synthetic XP3 headers plus optional local protected archives.
#include <Kirikiri/Xp3.hpp>

#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

void require(bool value, const std::string &message) {
  if (!value)
    throw std::runtime_error(message);
}

std::vector<std::uint8_t> build() {
  return {'X', 'P', '3', 0x0d, 0x0a, 0x1a, 0x0a, 0x00,
          0x17, 0x00, 0x00, 0x00, 0, 0, 0, 0};
}

} // namespace

int main() {
  try {
    Kirikiri::Xp3Header header;
    std::string error;
    require(Kirikiri::parseXp3Header(build(), &header, &error),
            "synthetic XP3 header must parse: " + error);
    require(header.standardMagic && header.fileSize == 16,
            "synthetic XP3 fields must round-trip");

    auto bad = build();
    bad[0] = 0;
    require(!Kirikiri::parseXp3Header(bad, &header, &error),
            "non-XP3 magic must be rejected");
    require(!Kirikiri::parseXp3Header(std::vector<std::uint8_t>(4, 0),
                                      &header, &error),
            "truncated header must be rejected");

    // PackinOne-protected headers keep the outer XP3 prefix but alter the
    // trailing magic bytes; the parser must still recognise the container.
    auto altered = build();
    altered[5] = 0x20;
    altered[7] = 0x1a;
    require(Kirikiri::parseXp3Header(altered, &header, &error) &&
                !header.standardMagic,
            "altered XP3 magic must be reported but accepted");

    {
      std::vector<std::uint8_t> withIndex = build();
      const std::uint8_t index[] = {
          0x58, 0x50, 0x33, 0x03, 0x27, 0x00, 0x00, 0x00,
          0x01, 0, 0, 0, 0, 0, 0, 0,          // one entry
          0x00, 0x00, 0x00, 0x00,            // flags
          0x10, 0, 0, 0, 0, 0, 0, 0,          // offset 16
          0x04, 0, 0, 0, 0, 0, 0, 0,          // packed size 4
          0x04, 0, 0, 0, 0, 0, 0, 0,          // logical size 4
          0x01, 0x00, 'a'};
      withIndex.insert(withIndex.end(), std::begin(index), std::end(index));
      withIndex.insert(withIndex.end(), 4, 0x11);
      Kirikiri::Xp3Directory directory;
      require(Kirikiri::recoverXp3Directory(withIndex, &directory, &error),
              "synthetic XP3 directory must recover: " + error);
      require(directory.entries.size() == 1 &&
                  directory.entries[0].offset == 16 &&
                  directory.entries[0].packedSize == 4 &&
                  directory.entries[0].name == "a",
              "synthetic XP3 entry fields must round-trip");
    }

    const char *sample = std::getenv("XP3_SAMPLE");
    if (sample) {
      std::ifstream file(sample, std::ios::binary);
      require(file.good(), "XP3_SAMPLE must be readable");
      file.seekg(0, std::ios::end);
      const auto size = file.tellg();
      file.seekg(0, std::ios::beg);
      std::vector<std::uint8_t> head(64);
      file.read(reinterpret_cast<char *>(head.data()), head.size());
      Kirikiri::Xp3Header local;
      require(Kirikiri::parseXp3Header(head, &local, &error),
              "local XP3 header must parse: " + error);
      std::cout << "local XP3 bytes=" << size
                << " magic=" << int(local.magic[5]) << ","
                << int(local.magic[7])
                << " standard=" << local.standardMagic << "\n";

      const auto tailBytes = static_cast<std::size_t>(std::min<std::int64_t>(
          size, 8ll * 1024 * 1024));
      file.seekg(static_cast<std::int64_t>(size) -
                     static_cast<std::int64_t>(tailBytes),
                 std::ios::beg);
      std::vector<std::uint8_t> tail(tailBytes);
      file.read(reinterpret_cast<char *>(tail.data()), tail.size());
      std::cout << "local XP3 readable_index="
                << (Kirikiri::hasReadableIndex(tail) ? 1 : 0) << "\n";
    }

    std::cout << "XP3 header regressions passed\n";
    return 0;
  } catch (const std::exception &failure) {
    std::cerr << "XP3 header regression: " << failure.what() << '\n';
    return 1;
  }
}
