// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
// Original C++17 reader based on publicly documented AFS/NPA/SG-NPA structures.
#include <N2System/Archive.hpp>
#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <utility>
#include <zlib.h>

namespace N2System {
namespace {

// Repeating 8-byte XOR key for Steins;Gate SG-NPA: ~("BUCKTICK").
constexpr std::array<std::uint8_t, 8> kSgNpaKey = {0xBD, 0xAA, 0xBC, 0xB4,
                                                   0xAB, 0xB6, 0xBC, 0xB4};

// Nitroplus (NPA) file-data substitution table for the Hanachirasu title.
// The scheme is the one implemented by GARbro's MIT-licensed NPA reader: the
// encryption table is generated per title from a 256-byte base table and a
// title-specific order array. The order is not published in source form, so
// this table was solved from local samples: all 527 PNG entries in cg.npa
// yielded one consistent value for every one of the 256 ciphertext bytes,
// and all 50 compressed scripts in nss.npa then inflated to their recorded
// unpacked sizes. plain[i] = table[encrypted[i]] - fileKey - i.
constexpr std::array<std::uint8_t, 256> kNpaKeyTable = {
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

// Demonbane uses the same encrypted NPA layout with a different substitution
// table. Solved from local samples without any proprietary resource: the zlib
// header of every compressed script voted for exactly one value per ciphertext
// byte (255 distinct bytes, no ambiguity) and the remaining permutation entry
// follows because the table is bijective. All 807 scripts in nss.npa and
// system.ini then decode to their recorded unpacked sizes.
constexpr std::array<std::uint8_t, 256> kNpaDemonbaneTable = {
    0x5C, 0x1C, 0x09, 0xA5, 0xA1, 0x6C, 0x1D, 0x14, 0x39, 0xD1, 0x55, 0x20,
    0x8A, 0xED, 0x9D, 0xD9, 0x17, 0x3A, 0xC2, 0xB0, 0xD3, 0xB8, 0x98, 0x64,
    0x9A, 0xE5, 0xC3, 0x75, 0xFA, 0x70, 0xBA, 0xB5, 0x46, 0x50, 0x40, 0xCA,
    0xA4, 0xA2, 0x87, 0x97, 0xF2, 0x32, 0xE9, 0x8E, 0xC5, 0x59, 0xB2, 0x65,
    0xD4, 0x7D, 0xD8, 0xB9, 0x1B, 0x05, 0xDD, 0x49, 0x18, 0xB3, 0x7A, 0x6A,
    0x2F, 0xEB, 0xF5, 0xDF, 0x11, 0x9C, 0x0F, 0x10, 0x2A, 0x0A, 0x7F, 0x35,
    0xB7, 0x92, 0x63, 0x78, 0xD6, 0x0E, 0x86, 0x0B, 0xCB, 0x3D, 0x88, 0x43,
    0x1F, 0xE1, 0xCC, 0xE8, 0x62, 0x8D, 0x3C, 0x90, 0x16, 0x4A, 0x71, 0x8F,
    0xE4, 0xC7, 0x47, 0xDB, 0x34, 0xFE, 0xF3, 0xC4, 0xA0, 0x3F, 0x66, 0x4E,
    0xF6, 0x27, 0x5D, 0x69, 0x22, 0x72, 0x15, 0x3E, 0x07, 0x41, 0x03, 0x38,
    0x42, 0x08, 0xDA, 0x81, 0x82, 0xF8, 0x26, 0x91, 0x68, 0x8C, 0x84, 0xD0,
    0xFF, 0x00, 0xEF, 0x45, 0xDC, 0xA9, 0x5A, 0xCE, 0x79, 0x85, 0x6F, 0x95,
    0x2E, 0x28, 0x74, 0x7E, 0x30, 0xC6, 0x5B, 0x04, 0xD7, 0x5F, 0x4D, 0xFB,
    0x4F, 0x56, 0x31, 0xA7, 0xA6, 0x6D, 0x54, 0x9E, 0x0C, 0x01, 0x7B, 0x9B,
    0x23, 0x0D, 0x93, 0x48, 0x4C, 0x4B, 0xBF, 0xF4, 0x36, 0x6B, 0x94, 0x21,
    0xDE, 0x76, 0x2D, 0xE7, 0x99, 0xC9, 0xD2, 0x57, 0x12, 0xAB, 0xA3, 0x67,
    0xFD, 0xFC, 0xAF, 0x2C, 0x2B, 0xF1, 0xEA, 0x6E, 0x44, 0x96, 0xBD, 0xE6,
    0xCD, 0xB1, 0x51, 0x89, 0x58, 0x29, 0x02, 0xAD, 0x60, 0xE3, 0x73, 0xE2,
    0x9F, 0x33, 0xC1, 0xB6, 0xC8, 0xBB, 0xBE, 0x24, 0xF0, 0xF7, 0x25, 0x13,
    0xBC, 0xC0, 0x77, 0x1E, 0x80, 0x7C, 0xF9, 0x3B, 0xAC, 0xEE, 0x37, 0xCF,
    0x5E, 0xAA, 0xEC, 0xA8, 0x19, 0xB4, 0x52, 0x06, 0x83, 0x8B, 0x1A, 0x61,
    0xAE, 0xD5, 0x53, 0xE0,
};

struct NpaCipher {
  std::string_view name;
  const std::array<std::uint8_t, 256> &table;
};

// Catalogue order is stable: index 0 stays the historical default so older
// archives without any detectable sample keep their previous behaviour.
constexpr NpaCipher kNpaCiphers[] = {
    {"hanachirasu", kNpaKeyTable},
    {"demonbane", kNpaDemonbaneTable},
};

constexpr std::uint32_t kNpaNameKey = 0x87654321u;

std::uint8_t npaFileKey(std::uint32_t first, std::uint32_t second,
                        std::string_view rawName, std::uint32_t unpacked) {
  std::uint32_t key = kNpaNameKey;
  for (unsigned char c : rawName)
    key -= c;
  key *= static_cast<std::uint32_t>(rawName.size());
  key += first * second;
  key *= unpacked;
  return static_cast<std::uint8_t>(key);
}

std::uint64_t physicalSize(const ArchiveEntry &entry) {
  return entry.packedSize ? entry.packedSize : entry.size;
}

class MemoryArchiveSource final : public ArchiveSource {
public:
  explicit MemoryArchiveSource(std::vector<std::uint8_t> bytes)
      : bytes_(std::move(bytes)) {}

  std::uint64_t size() const override { return bytes_.size(); }

  std::size_t readAt(std::uint64_t offset, std::uint8_t *buffer,
                     std::size_t count) const override {
    if (offset >= bytes_.size() || count == 0)
      return 0;
    const auto avail = static_cast<std::size_t>(
        std::min<std::uint64_t>(bytes_.size() - offset, count));
    if (avail && buffer)
      std::memcpy(buffer, bytes_.data() + offset, avail);
    return avail;
  }

private:
  std::vector<std::uint8_t> bytes_;
};

std::uint32_t readLe32(const std::uint8_t *p) {
  return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) |
         (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}

std::uint64_t readLe64(const std::uint8_t *p) {
  return std::uint64_t(readLe32(p)) | (std::uint64_t(readLe32(p + 4)) << 32);
}

void appendUtf8(std::string &out, std::uint32_t cp) {
  if (cp <= 0x7Fu) {
    out.push_back(static_cast<char>(cp));
  } else if (cp <= 0x7FFu) {
    out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  } else if (cp <= 0xFFFFu) {
    out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  } else if (cp <= 0x10FFFFu) {
    out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
    out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
  }
}

std::string decodeUtf16LeToUtf8(const std::uint8_t *data, std::size_t byteLen) {
  std::string out;
  out.reserve(byteLen);
  std::size_t i = 0;
  while (i + 1 < byteLen) {
    const std::uint16_t u1 =
        static_cast<std::uint16_t>(data[i] | (std::uint16_t(data[i + 1]) << 8));
    i += 2;
    if (u1 == 0)
      break;
    if (u1 >= 0xD800u && u1 <= 0xDBFFu && i + 1 < byteLen) {
      const std::uint16_t u2 = static_cast<std::uint16_t>(
          data[i] | (std::uint16_t(data[i + 1]) << 8));
      if (u2 >= 0xDC00u && u2 <= 0xDFFFu) {
        i += 2;
        const std::uint32_t cp =
            0x10000u + ((std::uint32_t(u1 - 0xD800u) << 10) | (u2 - 0xDC00u));
        appendUtf8(out, cp);
        continue;
      }
    }
    appendUtf8(out, u1);
  }
  return out;
}

// Reject traversal and ambiguous aliases before adding them to the index.
// Normalize only ASCII lettercase and separators; legacy multibyte name
// bytes remain untouched.
bool safeArchiveName(std::string_view value) {
  if (value.empty() || value.front() == '/' || value.back() == '/')
    return false;
  std::size_t begin = 0;
  while (begin < value.size()) {
    const auto end = value.find('/', begin);
    const auto part =
        value.substr(begin, end == std::string_view::npos ? value.size() - begin
                                                          : end - begin);
    if (part.empty() || part == "." || part == "..")
      return false;
    for (unsigned char c : part)
      if (c < 0x20 || c == 0x7f || c == ':')
        return false;
    if (end == std::string_view::npos)
      break;
    begin = end + 1;
  }
  return true;
}

std::uint8_t nameKey(std::uint32_t character, std::uint32_t entry,
                     std::uint32_t first, std::uint32_t second) {
  const std::uint32_t keys = first * second;
  std::uint32_t value = 0xfcu * character;
  for (int shift : {24, 16, 8, 0})
    value -= shift ? keys >> shift : keys & 255u;
  for (int shift : {24, 16, 8, 0})
    value -= shift ? entry >> shift : entry;
  return static_cast<std::uint8_t>(value);
}

} // namespace

const std::uint8_t *npaCipherTable(std::string_view name) {
  for (const auto &cipher : kNpaCiphers)
    if (cipher.name == name)
      return cipher.table.data();
  return nullptr;
}

Archive::Archive(std::vector<std::uint8_t> bytes)
    : source_(std::make_shared<MemoryArchiveSource>(std::move(bytes))) {
  init();
}

Archive::Archive(std::shared_ptr<ArchiveSource> source)
    : source_(std::move(source)) {
  if (!source_)
    throw std::invalid_argument("N2System: null archive source");
  init();
}

void Archive::init() {
  totalSize_ = source_->size();
  std::uint8_t magic[8] = {};
  const auto got = source_->readAt(0, magic, sizeof(magic));
  if (got >= 4 && magic[0] == 'A' && magic[1] == 'F' && magic[2] == 'S' &&
      magic[3] == 0) {
    format_ = ArchiveFormat::AFS;
    parseAfs();
  } else if (got >= 7 && magic[0] == 'N' && magic[1] == 'P' &&
             magic[2] == 'A' && magic[3] == 1 && magic[4] == 0 &&
             magic[5] == 0 && magic[6] == 0) {
    format_ = ArchiveFormat::NPA;
    parseNpa();
  } else if (got >= 8) {
    const std::uint32_t hdrSize = readLe32(magic);
    if (hdrSize >= 4 && hdrSize <= 64u * 1024u * 1024u &&
        std::uint64_t(4) + hdrSize <= totalSize_) {
      format_ = ArchiveFormat::SG_NPA;
      parseSgNpa();
      return;
    }
    throw std::runtime_error("N2System: unsupported archive magic");
  } else {
    throw std::runtime_error("N2System: unsupported archive magic");
  }
}

void Archive::check(std::uint64_t offset, std::uint64_t size) const {
  if (offset > totalSize_ || size > totalSize_ - offset)
    throw std::runtime_error("N2System: archive data exceeds bounds");
}

std::vector<std::uint8_t> Archive::readSource(std::uint64_t offset,
                                              std::size_t size) const {
  check(offset, size);
  std::vector<std::uint8_t> out(size);
  if (size > 0) {
    const auto got = source_->readAt(offset, out.data(), size);
    if (got != size)
      throw std::runtime_error("N2System: short read from archive source");
  }
  return out;
}

std::string Archive::normalize(std::string_view name) {
  std::string result;
  result.reserve(name.size());
  for (unsigned char c : name) {
    if (c == '\\')
      c = '/';
    if (c >= 'A' && c <= 'Z')
      c = static_cast<unsigned char>(c + ('a' - 'A'));
    result.push_back(static_cast<char>(c));
  }
  return result;
}

void Archive::add(ArchiveEntry entry) {
  check(entry.offset, physicalSize(entry));
  entry.name = normalize(entry.name);
  if (!safeArchiveName(entry.name))
    throw std::runtime_error("N2System: unsafe path in archive");
  if (!index_.emplace(entry.name, entries_.size()).second)
    throw std::runtime_error("N2System: duplicate entry " + entry.name);
  entries_.push_back(std::move(entry));
}

void Archive::parseAfs() {
  const auto hdr = readSource(0, 8);
  const auto count = readLe32(hdr.data() + 4);
  if (count > 1000000)
    throw std::runtime_error("N2System: excessive AFS entry count");
  const std::uint64_t tableBytes = std::uint64_t(count) * 8 + 4;
  check(8, tableBytes);
  const auto table = readSource(8, static_cast<std::size_t>(tableBytes));
  const auto namesOffset = readLe32(table.data() + std::size_t(count) * 8);
  std::vector<std::uint8_t> nameTable;
  if (namesOffset) {
    const std::uint64_t nameBytes = std::uint64_t(count) * 48;
    check(namesOffset, nameBytes);
    nameTable = readSource(namesOffset, static_cast<std::size_t>(nameBytes));
  }
  for (std::uint32_t i = 0; i < count; ++i) {
    const auto at = static_cast<std::size_t>(i) * 8;
    const auto offset = readLe32(table.data() + at);
    const auto size = readLe32(table.data() + at + 4);
    std::string name = "entry/" + std::to_string(i);
    if (!nameTable.empty()) {
      const auto begin = static_cast<std::size_t>(i) * 48;
      const auto end = std::find(nameTable.begin() + begin,
                                 nameTable.begin() + begin + 32, 0);
      if (end != nameTable.begin() + begin)
        name.assign(nameTable.begin() + begin, end);
    }
    add({std::move(name), offset, size});
  }
}

void Archive::parseNpa() {
  const auto hdr = readSource(0, 41);
  const auto first = readLe32(hdr.data() + 7);
  const auto second = readLe32(hdr.data() + 11);
  // Compression is decided per entry (packed < unpacked); hdr[15] only marks
  // archives whose entries may be zlib-compressed.
  const bool encryptedNpa = hdr[16] != 0;
  const auto count = readLe32(hdr.data() + 17);
  const auto directories = readLe32(hdr.data() + 21);
  const auto files = readLe32(hdr.data() + 25);
  if (count > 1000000 || std::uint64_t(directories) + files != count)
    throw std::runtime_error("N2System: inconsistent NPA counts");
  if (readLe64(hdr.data() + 29) != 0)
    throw std::runtime_error("N2System: bad NPA reserved field");
  const std::uint32_t tableSize = readLe32(hdr.data() + 37);
  const std::uint64_t start = 41ull + tableSize;
  check(start, 0);
  const auto table = readSource(41, tableSize);
  std::size_t pos = 0;
  std::uint32_t actualFiles = 0;
  for (std::uint32_t i = 0; i < count; ++i) {
    if (pos + 4 > table.size())
      throw std::runtime_error("N2System: truncated NPA table");
    const auto nameLen = readLe32(table.data() + pos);
    pos += 4;
    if (nameLen == 0 || nameLen > 1024 * 1024 ||
        pos + nameLen + 17 > table.size())
      throw std::runtime_error("N2System: invalid NPA name length");
    std::string name;
    name.reserve(nameLen);
    std::string rawName;
    rawName.reserve(nameLen);
    for (std::uint32_t j = 0; j < nameLen; ++j) {
      const auto decoded = static_cast<std::uint8_t>(
          table[pos + j] + nameKey(j, i, first, second));
      rawName.push_back(static_cast<char>(decoded));
      name.push_back(static_cast<char>(decoded));
    }
    pos += nameLen;
    const auto type = table[pos++];
    (void)readLe32(table.data() + pos);
    pos += 4;
    const auto offset = readLe32(table.data() + pos);
    pos += 4;
    const auto packed = readLe32(table.data() + pos);
    pos += 4;
    const auto unpacked = readLe32(table.data() + pos);
    pos += 4;
    if (type == 2) {
      ++actualFiles;
      ArchiveEntry entry;
      entry.name = std::move(name);
      entry.offset = start + offset;
      entry.size = unpacked;
      entry.packedSize = packed;
      if (encryptedNpa) {
        entry.encryptedPrefix = 0x1000u + nameLen;
        entry.fileKey = npaFileKey(first, second, rawName, unpacked);
      }
      add(std::move(entry));
    }
  }
  if (pos > tableSize || actualFiles != files)
    throw std::runtime_error("N2System: inconsistent NPA table");
  if (encryptedNpa) {
    npaTable_ = detectNpaTable();
    npaCipher_ = kNpaCiphers[npaTable_].name;
  }
}

// Select the title-specific substitution table without game-specific paths or
// embedded sample data. Compressed entries must start with a zlib header;
// uncompressed entries must start with printable text, CR/LF or a PNG magic.
// A wrong permutation would have to satisfy those constraints for every
// sampled entry by chance, so the highest score identifies the archive.
int Archive::detectNpaTable() const {
  int best = 0;
  int bestScore = std::numeric_limits<int>::min();
  for (std::size_t t = 0; t < std::size(kNpaCiphers); ++t) {
    const auto &table = kNpaCiphers[t].table;
    int score = 0;
    std::size_t tested = 0;
    for (const auto &entry : entries_) {
      if (tested >= 16)
        break;
      if (!entry.encryptedPrefix || entry.offset > totalSize_ ||
          totalSize_ - entry.offset < 2)
        continue;
      const auto head =
          readSource(entry.offset, static_cast<std::size_t>(
                                       std::min<std::uint64_t>(8, totalSize_ -
                                                                      entry.offset)));
      if (head.size() < 2)
        continue;
      std::array<std::uint8_t, 8> decoded{};
      for (std::size_t i = 0; i < head.size(); ++i)
        decoded[i] = static_cast<std::uint8_t>(
            table[head[i]] - entry.fileKey - static_cast<std::uint8_t>(i));
      if (entry.packedSize && entry.packedSize != entry.size) {
        const bool zlibHeader = decoded[0] == 0x78 &&
                                (decoded[1] == 0x01 || decoded[1] == 0x5e ||
                                 decoded[1] == 0x9c || decoded[1] == 0xda);
        score += zlibHeader ? 3 : -3;
      } else {
        const auto endsWith = [&](std::string_view suffix) {
          return entry.name.size() >= suffix.size() &&
                 entry.name.compare(entry.name.size() - suffix.size(),
                                    suffix.size(), suffix) == 0;
        };
        const bool png = endsWith(".png");
        const bool jpeg = endsWith(".jpg") || endsWith(".jpeg");
        const bool gif = endsWith(".gif");
        const bool bmp = endsWith(".bmp");
        const bool image = png || jpeg || gif || bmp;
        const bool imageHeader =
            (png && decoded[0] == 0x89 && decoded[1] == 'P' &&
             decoded[2] == 'N' && decoded[3] == 'G' && decoded[4] == 0x0d &&
             decoded[5] == 0x0a && decoded[6] == 0x1a && decoded[7] == 0x0a) ||
            (jpeg && decoded[0] == 0xff && decoded[1] == 0xd8 &&
             decoded[2] == 0xff) ||
            (gif && decoded[0] == 'G' && decoded[1] == 'I' &&
             decoded[2] == 'F' &&
             ((decoded[3] == '8' && decoded[4] == '7' && decoded[5] == 'a') ||
              (decoded[3] == '8' && decoded[4] == '9' && decoded[5] == 'a'))) ||
            (bmp && decoded[0] == 'B' && decoded[1] == 'M');
        if (image) {
          score += imageHeader ? 12 : -12;
        } else {
          const bool textLike = (decoded[0] >= 0x20 && decoded[0] <= 0x7e) ||
                                decoded[0] == '\r' || decoded[0] == '\n' ||
                                decoded[0] == 0x89;
          score += textLike ? 1 : -1;
        }
      }
      ++tested;
    }
    if (!tested)
      break; // No encrypted entries: keep the historical default table.
    if (score > bestScore) {
      bestScore = score;
      best = static_cast<int>(t);
    }
  }
  return best;
}

void Archive::parseSgNpa() {
  const auto szBuf = readSource(0, 4);
  const std::uint32_t hdrSize = readLe32(szBuf.data());
  if (hdrSize < 4)
    throw std::runtime_error("N2System: truncated SG-NPA header");
  auto hdr = readSource(4, hdrSize);
  for (std::size_t i = 0; i < hdr.size(); ++i)
    hdr[i] ^= kSgNpaKey[i & 7u];

  const std::uint32_t count = readLe32(hdr.data());
  if (count > 1000000)
    throw std::runtime_error("N2System: excessive SG-NPA entry count");

  std::size_t pos = 4;
  entries_.reserve(count);
  for (std::uint32_t i = 0; i < count; ++i) {
    if (pos + 4 > hdr.size())
      throw std::runtime_error("N2System: truncated SG-NPA entry");
    const std::uint32_t nameLen = readLe32(hdr.data() + pos);
    pos += 4;
    if (nameLen == 0 || nameLen > 1024 * 1024 ||
        pos + nameLen + 12 > hdr.size())
      throw std::runtime_error("N2System: invalid SG-NPA entry name length");

    const std::uint8_t *nameBytes = hdr.data() + pos;
    pos += nameLen;

    const std::uint32_t entrySize = readLe32(hdr.data() + pos);
    pos += 4;
    const std::uint64_t entryOffset = readLe64(hdr.data() + pos);
    pos += 8;

    bool isUtf16 = false;
    if (nameLen >= 2 && (nameLen % 2 == 0)) {
      for (std::size_t j = 0; j < nameLen; ++j) {
        if (nameBytes[j] == 0) {
          isUtf16 = true;
          break;
        }
      }
    }
    std::string name =
        isUtf16
            ? decodeUtf16LeToUtf8(nameBytes, nameLen)
            : std::string(reinterpret_cast<const char *>(nameBytes), nameLen);
    add({std::move(name), entryOffset, entrySize});
  }
}

void Archive::addAfsNames(std::string_view ini) {
  if (format_ != ArchiveFormat::AFS)
    throw std::invalid_argument(
        "N2System: AFS filename table on non-AFS archive");
  std::size_t position = 0;
  auto nextLine = [&]() -> std::string_view {
    if (position >= ini.size())
      throw std::runtime_error("N2System: truncated AFS filename table");
    const auto end = ini.find('\n', position);
    const auto finish = end == std::string_view::npos ? ini.size() : end;
    auto line = ini.substr(position, finish - position);
    position = end == std::string_view::npos ? ini.size() : end + 1;
    if (!line.empty() && line.back() == '\r')
      line.remove_suffix(1);
    return line;
  };
  auto decimal = [](std::string_view value) -> std::size_t {
    if (value.empty())
      throw std::runtime_error("N2System: missing AFS name index");
    std::size_t result = 0;
    for (char ch : value) {
      if (ch < '0' || ch > '9' ||
          result > (std::numeric_limits<std::size_t>::max() -
                    static_cast<unsigned>(ch - '0')) /
                       10)
        throw std::runtime_error("N2System: malformed AFS name index");
      result = result * 10 + static_cast<unsigned>(ch - '0');
    }
    return result;
  };
  const auto count = decimal(nextLine());
  if (count > entries_.size())
    throw std::runtime_error("N2System: AFS alias count exceeds entry count");
  auto newIndex = index_; // no mutation if the table is malformed
  for (std::size_t n = 0; n < count; ++n) {
    const auto line = nextLine();
    const auto comma = line.find(',');
    if (comma == std::string_view::npos)
      throw std::runtime_error("N2System: malformed AFS name record");
    const auto name = normalize(line.substr(0, comma));
    const auto ordinal = decimal(line.substr(comma + 1));
    if (ordinal >= entries_.size() || !safeArchiveName(name))
      throw std::runtime_error("N2System: unsafe AFS alias or invalid index");
    const auto [it, inserted] = newIndex.emplace(name, ordinal);
    if (!inserted && it->second != ordinal)
      throw std::runtime_error("N2System: conflicting AFS filename alias");
  }
  index_.swap(newIndex);
}

std::vector<std::string> Archive::names() const {
  std::vector<std::string> names;
  names.reserve(index_.size());
  for (const auto &entry : index_)
    names.push_back(entry.first);
  return names;
}

const ArchiveEntry *Archive::find(std::string_view path) const {
  const auto found = index_.find(normalize(path));
  return found == index_.end() ? nullptr : &entries_[found->second];
}

bool Archive::contains(std::string_view path) const {
  return find(path) != nullptr;
}

std::vector<std::uint8_t> Archive::inflateNpa(const ArchiveEntry &entry) const {
  auto packed =
      readSource(entry.offset, static_cast<std::size_t>(physicalSize(entry)));
  if (entry.encryptedPrefix) {
    const auto prefix =
        std::min<std::uint64_t>(packed.size(), entry.encryptedPrefix);
    for (std::size_t i = 0; i < prefix; ++i) {
      packed[i] = static_cast<std::uint8_t>(
          kNpaCiphers[npaTable_].table[packed[i]] - entry.fileKey -
          static_cast<std::uint8_t>(i));
    }
  }
  if (entry.size == 0)
    return {};
  std::vector<std::uint8_t> out(static_cast<std::size_t>(entry.size));
  uLongf outLen = static_cast<uLongf>(out.size());
  const int status = ::uncompress(out.data(), &outLen, packed.data(),
                                  static_cast<uLong>(packed.size()));
  if (status != Z_OK || outLen != out.size())
    throw std::runtime_error("N2System: NPA zlib inflate failed");
  return out;
}

std::vector<std::uint8_t> Archive::read(const ArchiveEntry &entry) const {
  check(entry.offset, physicalSize(entry));
  std::vector<std::uint8_t> out(static_cast<std::size_t>(entry.size));
  if (entry.size > 0) {
    const auto got = readAt(entry, 0, out.data(), out.size());
    if (got != out.size())
      throw std::runtime_error("N2System: short read from archive entry");
  }
  return out;
}

std::size_t Archive::readAt(const ArchiveEntry &entry, std::uint64_t offset,
                            std::uint8_t *buffer, std::size_t capacity) const {
  check(entry.offset, physicalSize(entry));
  if (offset >= entry.size || capacity == 0)
    return 0;
  const auto length = static_cast<std::size_t>(
      std::min<std::uint64_t>(entry.size - offset, capacity));
  if (length && !buffer)
    throw std::invalid_argument("N2System: null archive stream buffer");
  // A compressed entry cannot be seeked into without decoding the whole
  // stream; uncompressed (possibly encrypted) entries stay O(1) seekable.
  if (format_ == ArchiveFormat::NPA && entry.packedSize != 0 &&
      entry.packedSize != entry.size) {
    const auto decoded = inflateNpa(entry);
    std::memcpy(buffer, decoded.data() + offset, length);
    return length;
  }
  const auto got = source_->readAt(entry.offset + offset, buffer, length);
  if (format_ == ArchiveFormat::SG_NPA) {
    for (std::size_t i = 0; i < got; ++i)
      buffer[i] ^= kSgNpaKey[(offset + i) & 7u];
  } else if (format_ == ArchiveFormat::NPA && entry.encryptedPrefix) {
    for (std::size_t i = 0;
         i < got && offset + i < entry.encryptedPrefix; ++i) {
      buffer[i] = static_cast<std::uint8_t>(
          kNpaCiphers[npaTable_].table[buffer[i]] - entry.fileKey -
          static_cast<std::uint8_t>(offset + i));
    }
  }
  return got;
}

std::vector<std::uint8_t> Archive::read(std::string_view path) const {
  const auto *entry = find(path);
  if (!entry)
    throw std::out_of_range("N2System: missing asset " + std::string(path));
  return read(*entry);
}

} // namespace N2System
