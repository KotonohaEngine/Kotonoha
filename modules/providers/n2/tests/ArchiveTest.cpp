// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <N2System/Archive.hpp>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>
namespace {
using Bytes = std::vector<std::uint8_t>;
void require(bool condition,
             const char *message = "archive verification failed") {
  if (!condition)
    throw std::runtime_error(message);
}
void put32(Bytes &d, std::uint32_t v) {
  for (int j = 0; j < 4; ++j)
    d.push_back(static_cast<std::uint8_t>(v >> (8 * j)));
}
void set32(Bytes &d, std::size_t p, std::uint32_t v) {
  for (int j = 0; j < 4; ++j)
    d.at(p + j) = static_cast<std::uint8_t>(v >> (8 * j));
}
void add(Bytes &d, const std::string &s) {
  d.insert(d.end(), s.begin(), s.end());
}
template <typename F> void rejects(F fn) {
  bool failed = false;
  try {
    fn();
  } catch (const std::exception &) {
    failed = true;
  }
  require(failed);
}
Bytes afs() {
  Bytes d = {'A', 'F', 'S', 0};
  put32(d, 2);
  put32(d, 124);
  put32(d, 3);
  put32(d, 127);
  put32(d, 4);
  put32(d, 28);
  d.resize(124);
  const std::string n1 = "first.dat", n2 = "SECOND.DAT";
  for (std::size_t i = 0; i < n1.size(); ++i)
    d[28 + i] = n1[i];
  for (std::size_t i = 0; i < n2.size(); ++i)
    d[76 + i] = n2[i];
  add(d, "oneTWO!");
  return d;
}
std::uint8_t crypt(std::uint32_t ch, std::uint32_t entry, std::uint32_t first,
                   std::uint32_t second) {
  const std::uint32_t keys = first * second;
  std::uint32_t v = 0xfcu * ch;
  for (int shift : {24, 16, 8, 0})
    v -= shift ? keys >> shift : keys & 255u;
  for (int shift : {24, 16, 8, 0})
    v -= shift ? entry >> shift : entry;
  return static_cast<std::uint8_t>(v);
}
Bytes npa() {
  Bytes d = {'N', 'P', 'A', 1, 0, 0, 0};
  const std::uint32_t first = 7, second = 13;
  put32(d, first);
  put32(d, second);
  d.push_back(0);
  d.push_back(0);
  put32(d, 1);
  put32(d, 0);
  put32(d, 1);
  for (int j = 0; j < 8; ++j)
    d.push_back(0);
  put32(d, 0);
  const std::string name = "DIR\\Sample.TXT";
  put32(d, static_cast<std::uint32_t>(name.size()));
  for (std::size_t i = 0; i < name.size(); ++i)
    d.push_back(static_cast<std::uint8_t>(static_cast<std::uint8_t>(name[i]) -
                                          crypt(i, 0, first, second)));
  d.push_back(2);
  put32(d, 9);
  put32(d, 0);
  put32(d, 4);
  put32(d, 4);
  set32(d, 37, static_cast<std::uint32_t>(d.size() - 41));
  add(d, "GOOD");
  return d;
}

// Nitroplus decryption table solved from the Hanachirasu samples (see
// src/Archive.cpp). Tests use it to build encrypted synthetic fixtures.
const std::uint8_t kNpaTable[256] = {
    0x59, 0x19, 0x06, 0xBA, 0xB1, 0x69, 0x1D, 0x14, 0x36, 0xE1, 0x5A, 0xF0,
    0x97, 0x7D, 0xAD, 0xE6, 0x1C, 0x37, 0xD2, 0xC0, 0xE3, 0xC5, 0xA5, 0x64,
    0xA7, 0x7A, 0xD3, 0x2A, 0x87, 0x20, 0xC7, 0xCA, 0x4B, 0x50, 0x40, 0xD7,
    0xB4, 0xB2, 0x9C, 0xAC, 0x82, 0x32, 0x76, 0x9E, 0xDA, 0x56, 0xC2, 0x6A,
    0xE4, 0x2D, 0xE5, 0xC6, 0x18, 0x0A, 0xED, 0x46, 0x15, 0xC3, 0x27, 0x67,
    0xFF, 0x78, 0x8A, 0xEF, 0x11, 0xA9, 0x0F, 0x10, 0xF7, 0x07, 0x2F, 0x3A,
    0xCC, 0xA2, 0x63, 0x25, 0xEB, 0x0E, 0x9B, 0x08, 0xD8, 0x3D, 0x95, 0x43,
    0x1F, 0x71, 0xD9, 0x75, 0x62, 0x9D, 0x39, 0xA0, 0x1B, 0x47, 0x21, 0x9F,
    0x74, 0xDC, 0x4C, 0xE8, 0x34, 0x8E, 0x83, 0xD4, 0xB0, 0x3F, 0x6B, 0x4E,
    0x8B, 0xFC, 0x5D, 0x66, 0xF2, 0x22, 0x1A, 0x3E, 0x0C, 0x41, 0x03, 0x35,
    0x42, 0x05, 0xE7, 0x91, 0x92, 0x85, 0xFB, 0xA1, 0x65, 0x99, 0x94, 0xE0,
    0x8F, 0x00, 0x7F, 0x4A, 0xE9, 0xB6, 0x57, 0xDE, 0x26, 0x9A, 0x6F, 0xAA,
    0xFE, 0xF5, 0x24, 0x2E, 0x30, 0xDB, 0x58, 0x04, 0xEC, 0x5F, 0x4D, 0x88,
    0x4F, 0x5B, 0x31, 0xBC, 0xBB, 0x6D, 0x54, 0xAE, 0x09, 0x01, 0x28, 0xA8,
    0xF3, 0x0D, 0xA3, 0x45, 0x49, 0x48, 0xCF, 0x84, 0x3B, 0x68, 0xA4, 0xF1,
    0xEE, 0x2B, 0xFD, 0x7C, 0xA6, 0xD6, 0xE2, 0x5C, 0x12, 0xB8, 0xB3, 0x6C,
    0x8D, 0x89, 0xBF, 0xF9, 0xF8, 0x81, 0x77, 0x6E, 0x44, 0xAB, 0xCD, 0x7B,
    0xDD, 0xC1, 0x51, 0x96, 0x55, 0xF6, 0x02, 0xBD, 0x60, 0x73, 0x23, 0x72,
    0xAF, 0x33, 0xD1, 0xCB, 0xD5, 0xC8, 0xCE, 0xF4, 0x80, 0x8C, 0xFA, 0x13,
    0xC9, 0xD0, 0x2C, 0x1E, 0x90, 0x29, 0x86, 0x38, 0xB9, 0x7E, 0x3C, 0xDF,
    0x5E, 0xB7, 0x79, 0xB5, 0x16, 0xC4, 0x52, 0x0B, 0x93, 0x98, 0x17, 0x61,
    0xBE, 0xEA, 0x53, 0x70,
};

std::uint8_t npaFileKey(std::uint32_t first, std::uint32_t second,
                        const std::string &rawName, std::uint32_t unpacked) {
  std::uint32_t key = 0x87654321u;
  for (unsigned char c : rawName)
    key -= c;
  key *= static_cast<std::uint32_t>(rawName.size());
  key += first * second;
  key *= unpacked;
  return static_cast<std::uint8_t>(key);
}

struct NpaSpec {
  std::string name;
  Bytes data;
  bool compressed = false;
};

Bytes makeNpa(std::uint32_t first, std::uint32_t second, bool compressedFlag,
              bool encryptedFlag, const std::vector<NpaSpec> &specs,
              const Bytes &zlibPayload,
              const std::uint8_t *tableData = kNpaTable) {
  std::uint8_t encryptTable[256] = {};
  for (std::size_t i = 0; i < 256; ++i)
    encryptTable[tableData[i]] = static_cast<std::uint8_t>(i);

  Bytes table, data;
  for (std::size_t index = 0; index < specs.size(); ++index) {
    const auto &spec = specs[index];
    put32(table, static_cast<std::uint32_t>(spec.name.size()));
    for (std::size_t j = 0; j < spec.name.size(); ++j)
      table.push_back(static_cast<std::uint8_t>(
          static_cast<std::uint8_t>(spec.name[j]) -
          crypt(static_cast<std::uint32_t>(j),
                static_cast<std::uint32_t>(index), first, second)));
    table.push_back(2); // file
    put32(table, 0);    // folder id
    put32(table, static_cast<std::uint32_t>(data.size()));
    const auto &payload = spec.compressed ? zlibPayload : spec.data;
    put32(table, static_cast<std::uint32_t>(payload.size()));
    put32(table, static_cast<std::uint32_t>(spec.data.size()));
    if (encryptedFlag) {
      const auto unpacked = static_cast<std::uint32_t>(spec.data.size());
      const auto key = npaFileKey(first, second, spec.name, unpacked);
      const auto prefix = std::min<std::size_t>(
          payload.size(), 0x1000u + spec.name.size());
      for (std::size_t i = 0; i < prefix; ++i)
        data.push_back(encryptTable[(payload[i] + key +
                                     static_cast<std::uint8_t>(i)) &
                                    0xffu]);
      data.insert(data.end(), payload.begin() + prefix, payload.end());
    } else {
      data.insert(data.end(), payload.begin(), payload.end());
    }
  }

  Bytes archive = {'N', 'P', 'A', 1, 0, 0, 0};
  put32(archive, first);
  put32(archive, second);
  archive.push_back(compressedFlag ? 1 : 0);
  archive.push_back(encryptedFlag ? 1 : 0);
  put32(archive, static_cast<std::uint32_t>(specs.size()));
  put32(archive, 0);
  put32(archive, static_cast<std::uint32_t>(specs.size()));
  for (int i = 0; i < 8; ++i)
    archive.push_back(0);
  put32(archive, static_cast<std::uint32_t>(table.size()));
  archive.insert(archive.end(), table.begin(), table.end());
  archive.insert(archive.end(), data.begin(), data.end());
  return archive;
}

Bytes pattern(std::size_t size) {
  Bytes out;
  out.reserve(size);
  for (std::size_t i = 0; i < size; ++i)
    out.push_back(static_cast<std::uint8_t>(i * 37 + 11));
  return out;
}

// zlib stream for 512 bytes of 0x41.
const Bytes kZlibA = {0x78, 0x9C, 0x73, 0x74, 0x1C, 0x05, 0x23, 0x19,
                      0x00, 0x00, 0x4A, 0x9E, 0x82, 0x01};
} // namespace

int main() {
  const auto a = afs();
  N2System::Archive archive(a);
  require(archive.format() == N2System::ArchiveFormat::AFS);
  require(archive.entries().size() == 2);
  require(archive.contains("FIRST.DAT"));
  require(archive.read("first.dat") == Bytes({'o', 'n', 'e'}));
  require(archive.read("second.dat") == Bytes({'T', 'W', 'O', '!'}));
  std::uint8_t chunk[4] = {};
  const auto *first = archive.find("first.dat");
  require(first != nullptr);
  require(archive.readAt(*first, 1, chunk, sizeof(chunk)) == 2);
  require(chunk[0] == 'n' && chunk[1] == 'e');
  require(archive.readAt(*first, 3, chunk, sizeof(chunk)) == 0);
  require(archive.readAt(*first, 999, chunk, sizeof(chunk)) == 0);
  rejects([&] { (void)archive.readAt(*first, 0, nullptr, 1); });
  archive.addAfsNames("2\nscenes/first.ks,0\r\nvoice/track.ogg,1\n");
  require(archive.contains("SCENES/FIRST.KS"), "AFS alias lookup failed");
  require(archive.read("scenes/first.ks") == Bytes({'o', 'n', 'e'}),
          "AFS alias pointed to incorrect entry");
  require(archive.contains("VOICE/track.ogg"),
          "AFS second filename alias missing");
  require(archive.names().size() == 4,
          "AFS original and alias names not listed");
  rejects([&] { archive.addAfsNames("1\n../escape,0\n"); });
  rejects([&] { archive.addAfsNames("1\nscenes/../escape,0\n"); });
  rejects([&] { archive.addAfsNames("1\nscenes/./escape,0\n"); });
  rejects([&] { archive.addAfsNames("1\nscenes//escape,0\n"); });
  rejects([&] { archive.addAfsNames("1\nscenes\\\\escape,0\n"); });
  rejects([&] { archive.addAfsNames("1\nC:/escape,0\n"); });
  rejects([&] {
    archive.addAfsNames(std::string("1\nvoice/") + std::string(1, '\0') +
                        "track,0\n");
  });
  require(!archive.contains("scenes/../escape") &&
              !archive.contains("scenes//escape"),
          "unsafe AFS alias must never enter the archive index");
  rejects([&] { archive.addAfsNames("1\nscenes/first.ks,1\n"); });
  rejects([&] { archive.addAfsNames("1\ninvalid,999999\n"); });
  require(!archive.contains("invalid"), "bad AFS INI partially mutated names");
  auto badAfs = a;
  set32(badAfs, 8, 99999);
  rejects([&] { N2System::Archive invalid(badAfs); });
  badAfs = a;
  set32(badAfs, 24, 99999);
  rejects([&] { N2System::Archive invalid(badAfs); });
  badAfs = a;
  set32(badAfs, 4, 0xffffffff);
  rejects([&] { N2System::Archive invalid(badAfs); });

  // The same path validation also applies to names decoded from NPA data,
  // not just external AFS filename tables. The name offset begins at byte
  // 45, with the per-byte NPA encoding intact.
  const auto n = npa();
  N2System::Archive packed(n);
  require(packed.format() == N2System::ArchiveFormat::NPA);
  require(packed.entries().size() == 1);
  require(packed.contains("dir/sample.txt"));
  require(packed.read("DIR\\Sample.TXT") == Bytes({'G', 'O', 'O', 'D'}));
  auto badNpa = n;
  set32(badNpa, 25, 2);
  rejects([&] { N2System::Archive invalid(badNpa); });
  badNpa = n;
  set32(badNpa, 37, 999999);
  rejects([&] { N2System::Archive invalid(badNpa); });
  badNpa = n;
  badNpa.pop_back();
  rejects([&] { N2System::Archive invalid(badNpa); });
  for (const std::string bad :
       {"DIR/../FILE.TXT", "DIR/./FILE.TXT", "DIR//FILE.TXT", "C:/FILE.TXT"}) {
    auto broken = npa();
    // Keep the NPA record length constant; malformed name contents are
    // decoded with the same per-byte key as ordinary filenames.
    const std::size_t nameLength = broken[41];
    const std::string candidate =
        bad.size() <= nameLength
            ? bad + std::string(nameLength - bad.size(), 'x')
            : bad.substr(0, nameLength);
    for (std::size_t j = 0; j < nameLength; ++j)
      broken[45 + j] = static_cast<std::uint8_t>(
          static_cast<std::uint8_t>(candidate[j]) -
          crypt(static_cast<std::uint32_t>(j), 0, 7, 13));
    rejects([&] { N2System::Archive invalid(broken); });
  }
  // Encrypted NPA: substitution table over the first 0x1000 + raw-name
  // bytes, with a per-entry key. The tail is stored unencrypted.
  {
    std::string longName = "CG\\Encrypted.png";
    Bytes longData = pattern(5000);
    const std::uint8_t png[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    std::memcpy(longData.data(), png, sizeof(png));
    Bytes shortData(96, 'B');
    const auto fixture = makeNpa(7, 13, false, true,
                                 {{longName, longData, false},
                                  {"NSS\\Short.nss", shortData, false}},
                                 {});
    N2System::Archive encrypted(fixture);
    require(encrypted.format() == N2System::ArchiveFormat::NPA);
    require(encrypted.npaCipher() == "hanachirasu");
    require(encrypted.entries().size() == 2);
    const auto *entry = encrypted.find(longName);
    require(entry != nullptr && entry->size == longData.size());
    require(entry->encryptedPrefix == 0x1000u + longName.size(),
            "encrypted NPA prefix length mismatch");
    require(entry->fileKey == npaFileKey(7, 13, longName,
                                         static_cast<std::uint32_t>(
                                             longData.size())));
    const auto decoded = encrypted.read(*entry);
    require(decoded == longData,
            "encrypted NPA entry did not decrypt");
    require(encrypted.read("cg/encrypted.png") == longData);
    require(encrypted.read("nss/short.nss") == shortData);
    const auto boundary = static_cast<std::size_t>(entry->encryptedPrefix);
    std::uint8_t slice[32] = {};
    for (const std::size_t at :
         {std::size_t(0), boundary - 4, boundary, boundary + 64}) {
      require(encrypted.readAt(*entry, at, slice, sizeof(slice)) ==
                  sizeof(slice),
              "short seekable read from encrypted NPA");
      require(std::memcmp(slice, longData.data() + at, sizeof(slice)) == 0,
              "encrypted NPA seekable decryption mismatch");
    }
  }

  // Compressed NPA entries are zlib streams; they may also be encrypted.
  for (const bool encryptedFlag : {false, true}) {
    Bytes plain(512, 'A');
    const auto fixture = makeNpa(7, 13, true, encryptedFlag,
                                 {{"NSS\\boot.nss", plain, true}}, kZlibA);
    N2System::Archive compressed(fixture);
    const auto *entry = compressed.find("nss/boot.nss");
    require(entry != nullptr);
    require(entry->size == plain.size() && entry->packedSize == kZlibA.size());
    require(compressed.read(*entry) == plain,
            "compressed NPA entry did not inflate");
    std::uint8_t slice[16] = {};
    require(compressed.readAt(*entry, 100, slice, sizeof(slice)) ==
                sizeof(slice));
    require(std::memcmp(slice, plain.data() + 100, sizeof(slice)) == 0,
            "compressed NPA seekable read mismatch");
  }

  // Title-specific cipher detection: Demonbane uses a different permutation.
  // The solver has no game-specific path knowledge: the zlib header alone must
  // select the right table and the compressed entry must inflate correctly.
  {
    const auto *demonTable = N2System::npaCipherTable("demonbane");
    require(demonTable != nullptr, "Demonbane cipher table missing");
    Bytes plain(512, 'A');
    const auto fixture =
        makeNpa(7, 13, true, true, {{"NSS\\boot.nss", plain, true}}, kZlibA,
                demonTable);
    N2System::Archive compressed(fixture);
    require(compressed.npaCipher() == "demonbane",
            "zlib header must select the Demonbane table");
    require(compressed.read("nss/boot.nss") == plain,
            "Demonbane table decrypted compressed entry incorrectly");
  }

  // Uncompressed images carry a stronger table-identification signal than
  // printable first bytes: use their format magic to disambiguate ciphers.
  {
    const auto *demonTable = N2System::npaCipherTable("demonbane");
    require(demonTable != nullptr, "Demonbane cipher table missing");
    Bytes png(64, 0);
    const std::uint8_t signature[8] = {0x89, 'P', 'N', 'G',
                                       0x0D, 0x0A, 0x1A, 0x0A};
    std::memcpy(png.data(), signature, sizeof(signature));
    const auto fixture = makeNpa(7, 13, false, true,
                                 {{"CG\\title.png", png, false}}, {},
                                 demonTable);
    N2System::Archive imageArchive(fixture);
    require(imageArchive.npaCipher() == "demonbane",
            "PNG signature must select the Demonbane table");
    require(imageArchive.read("cg/title.png") == png,
            "Demonbane table must decrypt uncompressed PNG data");
  }

  // A corrupt zlib stream is reported at read time, not at open time.
  {
    Bytes plain(512, 'A');
    auto broken = makeNpa(7, 13, true, false,
                          {{"NSS\\boot.nss", plain, true}}, kZlibA);
    const auto at = std::search(broken.begin(), broken.end(), kZlibA.begin(),
                                kZlibA.end());
    require(at != broken.end());
    *(at + 5) ^= 0xff;
    N2System::Archive invalid(broken);
    rejects([&] { (void)invalid.read("nss/boot.nss"); });
  }
  std::cout << "N2System AFS/NPA archive tests passed\n";

  // Steins;Gate SG-NPA format test (UTF-16LE filenames + O(1) seekable XOR).
  {
    const std::uint8_t sgKey[8] = {0xBD, 0xAA, 0xBC, 0xB4,
                                   0xAB, 0xB6, 0xBC, 0xB4};
    auto put64 = [](Bytes &d, std::uint64_t v) {
      for (int j = 0; j < 8; ++j)
        d.push_back(static_cast<std::uint8_t>(v >> (8 * j)));
    };
    auto utf16le = [](std::string_view ascii) {
      Bytes out;
      for (unsigned char c : ascii) {
        out.push_back(c);
        out.push_back(0);
      }
      return out;
    };

    const Bytes nameBytes = utf16le("NSS\\0_Boot.nsb");
    const std::string payload = "Hello, Steins;Gate streaming XOR payload!";

    Bytes hdr;
    put32(hdr, 1);
    put32(hdr, static_cast<std::uint32_t>(nameBytes.size()));
    hdr.insert(hdr.end(), nameBytes.begin(), nameBytes.end());
    put32(hdr, static_cast<std::uint32_t>(payload.size()));
    const std::uint64_t dataOffset = 4 + hdr.size() + 8;
    put64(hdr, dataOffset);

    Bytes encryptedHdr = hdr;
    for (std::size_t i = 0; i < encryptedHdr.size(); ++i)
      encryptedHdr[i] ^= sgKey[i & 7u];

    Bytes sgArchive;
    put32(sgArchive, static_cast<std::uint32_t>(encryptedHdr.size()));
    sgArchive.insert(sgArchive.end(), encryptedHdr.begin(), encryptedHdr.end());
    for (std::size_t i = 0; i < payload.size(); ++i)
      sgArchive.push_back(static_cast<std::uint8_t>(payload[i]) ^
                          sgKey[i & 7u]);

    N2System::Archive sg(sgArchive);
    require(sg.format() == N2System::ArchiveFormat::SG_NPA);
    require(sg.entries().size() == 1);
    require(sg.contains("nss/0_boot.nsb"));
    const auto full = sg.read("NSS/0_BOOT.NSB");
    require(std::string(full.begin(), full.end()) == payload);

    // Verify O(1) seekable readAt starting at an unaligned offset (offset = 7).
    const auto *entry = sg.find("nss/0_boot.nsb");
    require(entry != nullptr);
    std::uint8_t slice[11] = {};
    const auto got = sg.readAt(*entry, 7, slice, sizeof(slice));
    require(got == sizeof(slice));
    require(std::string(reinterpret_cast<const char *>(slice), got) ==
            payload.substr(7, sizeof(slice)));
  }
  std::cout << "N2System SG-NPA archive tests passed\n";

  // Optional real-sample smoke test. Never required and never shipped with
  // the repository: set N2_NPA_SAMPLE to a local NPA or SG-NPA path.
  if (const char *samplePath = std::getenv("N2_NPA_SAMPLE")) {
    try {
      std::ifstream stream(samplePath, std::ios::binary);
      require(stream.good(), "N2_NPA_SAMPLE could not be opened");
      stream.seekg(0, std::ios::end);
      const auto length = stream.tellg();
      require(length > 41, "N2_NPA_SAMPLE is too short");
      stream.seekg(0, std::ios::beg);
      Bytes bytes(static_cast<std::size_t>(length));
      stream.read(reinterpret_cast<char *>(bytes.data()), length);
      N2System::Archive sample(bytes);
      if (sample.format() == N2System::ArchiveFormat::AFS)
        throw std::runtime_error("sample format is AFS, expected NPA or SG-NPA");
      const char *format =
          sample.format() == N2System::ArchiveFormat::SG_NPA ? "SG-NPA" : "NPA";
      std::cerr << "N2System optional archive sample: format=" << format
                << " entries=" << sample.entries().size()
                << " cipher=" << sample.npaCipher() << "\n";
      std::size_t pngCount = 0;
      for (const auto &entry : sample.entries()) {
        const auto data = sample.read(entry);
        if (data.size() != entry.size)
          throw std::runtime_error("sample entry size mismatch: " + entry.name);
        const auto name = N2System::Archive::normalize(entry.name);
        if (name.size() >= 4 &&
            name.compare(name.size() - 4, 4, ".png") == 0) {
          if (data.size() < 8 || data[0] != 0x89 || data[1] != 'P' ||
              data[2] != 'N' || data[3] != 'G')
            throw std::runtime_error("sample PNG header did not decode: " +
                                     entry.name);
          ++pngCount;
        }
      }
      std::cout << "N2System optional archive sample passed: format=" << format
                << ", " << sample.entries().size() << " entries, " << pngCount
                << " PNG headers, cipher=" << sample.npaCipher() << "\n";
    } catch (const std::exception &error) {
      std::cerr << "N2System optional archive sample failed: " << error.what()
                << "\n";
      return 1;
    }
  }
}
