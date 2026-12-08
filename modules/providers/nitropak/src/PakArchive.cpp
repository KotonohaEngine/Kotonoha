// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <NitroPak/PakArchive.hpp>
#include <Kotonoha/Filesystem/Sources/SDLFileSource.hpp>

#include <zlib.h>

#include <algorithm>
#include <limits>
#include <stdexcept>
#include <utility>

namespace NitroPak {
namespace {

constexpr std::size_t kMaxTocBytes = 64u * 1024u * 1024u;
constexpr std::size_t kMaxEntryBytes = 1u * 1024u * 1024u * 1024u;
constexpr std::size_t kMaxNameBytes = 4096;
constexpr std::size_t kIoChunk = 1u << 20;

std::uint32_t readLe32(const std::uint8_t *p) {
  return static_cast<std::uint32_t>(p[0]) |
         (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}

// Inflate one raw zlib stream. When `expected` is non-zero the output size is
// fixed and must match exactly; otherwise the buffer grows up to `maxOut`.
bool inflateStream(const std::uint8_t *src, std::size_t srcSize,
                   std::size_t maxOut, std::size_t expected,
                   std::vector<std::uint8_t> &out, std::size_t &consumed) {
  out.clear();
  if (expected > maxOut || maxOut < 64u * 1024u)
    return false;
  out.resize(expected ? expected : 64u * 1024u);

  z_stream zs{};
  if (inflateInit(&zs) != Z_OK)
    return false;
  zs.next_in = reinterpret_cast<Bytef *>(const_cast<std::uint8_t *>(src));
  zs.avail_in = 0;
  zs.next_out = reinterpret_cast<Bytef *>(out.data());
  zs.avail_out = static_cast<uInt>(out.size());

  std::size_t inPos = 0;
  bool finished = false;
  for (;;) {
    if (zs.avail_in == 0 && inPos < srcSize) {
      const auto chunk = std::min<std::size_t>(srcSize - inPos, kIoChunk);
      zs.next_in =
          reinterpret_cast<Bytef *>(const_cast<std::uint8_t *>(src + inPos));
      zs.avail_in = static_cast<uInt>(chunk);
      inPos += chunk;
    }
    const int rc = inflate(&zs, Z_NO_FLUSH);
    if (rc == Z_STREAM_END) {
      finished = true;
      break;
    }
    if (rc != Z_OK && rc != Z_BUF_ERROR)
      break;
    if (zs.avail_out == 0) {
      if (out.size() >= maxOut)
        break;
      const auto old = out.size();
      const auto grow = std::min<std::size_t>(
          maxOut - old, std::max<std::size_t>(old, 64u * 1024u));
      if (grow == 0)
        break;
      out.resize(old + grow);
      zs.next_out = reinterpret_cast<Bytef *>(out.data() + old);
      zs.avail_out = static_cast<uInt>(grow);
    } else if (rc == Z_BUF_ERROR && inPos >= srcSize) {
      break; // Truncated stream with no more input.
    }
  }

  consumed = inPos - zs.avail_in;
  const auto produced = static_cast<std::size_t>(zs.total_out);
  inflateEnd(&zs);
  if (!finished || (expected != 0 && produced != expected))
    return false;
  out.resize(produced);
  return true;
}

} // namespace

PakArchive::PakArchive(std::vector<std::uint8_t> bytes)
    : bytes_(std::move(bytes)), archiveSize_(bytes_.size()) {
  parse();
}

PakArchive::PakArchive(std::vector<std::uint8_t> headerAndToc,
                       std::uint64_t archiveSize, RangeReader readRange)
    : bytes_(std::move(headerAndToc)), archiveSize_(archiveSize),
      readRange_(std::move(readRange)) {
  if (!readRange_)
    throw std::invalid_argument("NitroPak: missing range reader");
  parse();
}

PakArchive::PakArchive(const std::uint8_t *data, std::size_t size)
    : bytes_(data ? data : nullptr, data ? data + size : nullptr),
      archiveSize_(size) {
  if (!data && size != 0)
    throw std::invalid_argument("NitroPak: null archive data");
  parse();
}

PakArchive PakArchive::openFile(const std::filesystem::path &path) {
  Kotonoha::Filesystem::SDLFileSource input(path);
  const auto end = input.size();
  std::vector<std::uint8_t> bytes;
  if (end < 0 || static_cast<std::uint64_t>(end) > bytes.max_size())
    throw std::runtime_error("NitroPak: invalid archive size " + path.string());
  bytes.resize(static_cast<std::size_t>(end));
  std::size_t offset = 0;
  while (offset < bytes.size()) {
    const auto count = std::min(kIoChunk, bytes.size() - offset);
    const auto got = input.read(bytes.data() + offset, count);
    if (got <= 0 || static_cast<std::uint64_t>(got) > count)
      throw std::runtime_error("NitroPak: short read from " + path.string());
    offset += static_cast<std::size_t>(got);
  }
  return PakArchive(std::move(bytes));
}

std::string PakArchive::normalize(std::string_view name) {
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

void PakArchive::parse() {
  if (bytes_.size() < kHeaderSize)
    throw std::runtime_error("NitroPak: truncated version-3 header");
  version_ = readLe32(bytes_.data());
  if (version_ != kVersion3)
    throw std::runtime_error(
        "NitroPak: only version-3 PAK archives are supported");

  const auto titleBegin = bytes_.begin() + 4;
  const auto titleEnd = std::find(titleBegin, bytes_.begin() + 260, 0);
  title_.assign(titleBegin, titleEnd);

  // At 0x100: version marker, then hashes, then the zlib-compressed TOC.
  std::size_t tocConsumed = 0;
  std::vector<std::uint8_t> toc;
  if (!inflateStream(bytes_.data() + kHeaderSize, bytes_.size() - kHeaderSize,
                     kMaxTocBytes, 0, toc, tocConsumed))
    throw std::runtime_error("NitroPak: failed to inflate TOC stream");
  dataOffset_ = kHeaderSize + tocConsumed;
  if (archiveSize_ < dataOffset_)
    throw std::runtime_error("NitroPak: TOC exceeds archive size");
  dataSize_ = static_cast<std::size_t>(archiveSize_ - dataOffset_);

  std::size_t pos = 0;
  std::uint64_t previousEnd = 0;
  while (pos < toc.size()) {
    if (pos + 4 > toc.size())
      throw std::runtime_error("NitroPak: truncated TOC name length");
    const auto nameLen = readLe32(toc.data() + pos);
    pos += 4;
    if (nameLen == 0 || nameLen > kMaxNameBytes ||
        pos + nameLen + 20 > toc.size())
      throw std::runtime_error("NitroPak: invalid TOC record length");

    std::string name(reinterpret_cast<const char *>(toc.data() + pos), nameLen);
    pos += nameLen;
    const auto *hash = toc.data() + pos;
    pos += 20; // Five obfuscated uint32 fields follow the name.

    // Each field is XORed with the same per-entry key. Field 2 holds this
    // record's byte position in the TOC, which is known while parsing.
    const auto key = readLe32(hash + 8) ^ static_cast<std::uint32_t>(pos);
    const auto offset = static_cast<std::uint64_t>(readLe32(hash) ^ key);
    const auto size = static_cast<std::uint64_t>(readLe32(hash + 4) ^ key);
    const auto flag = readLe32(hash + 12) ^ key;
    const auto packed = static_cast<std::uint64_t>(readLe32(hash + 16) ^ key);
    if (flag > 1)
      throw std::runtime_error("NitroPak: unknown entry storage flag");
    const auto stored = flag ? packed : size;
    if (size > kMaxEntryBytes || stored > kMaxEntryBytes ||
        offset > dataSize_ || stored > dataSize_ - offset ||
        offset < previousEnd)
      throw std::runtime_error("NitroPak: entry exceeds archive bounds");

    PakEntry entry;
    entry.offset = offset;
    entry.size = size;
    entry.packedSize = flag ? packed : 0;
    entry.compressed = flag != 0;
    for (std::size_t i = 0; i < 4; ++i)
      entry.key[i] = static_cast<std::uint8_t>(key >> (8 * i));
    entry.name = normalize(name);
    if (!index_.emplace(entry.name, entries_.size()).second)
      throw std::runtime_error("NitroPak: duplicate entry " + entry.name);
    previousEnd = offset + stored;
    entries_.push_back(std::move(entry));
  }
}

const PakEntry *PakArchive::find(std::string_view name) const {
  const auto it = index_.find(normalize(name));
  return it == index_.end() ? nullptr : &entries_[it->second];
}

bool PakArchive::contains(std::string_view name) const {
  return find(name) != nullptr;
}

std::vector<std::string> PakArchive::names() const {
  std::vector<std::string> result;
  result.reserve(entries_.size());
  for (const auto &entry : entries_)
    result.push_back(entry.name);
  return result;
}

std::vector<std::uint8_t> PakArchive::readEntry(const PakEntry &entry) const {
  const auto stored = entry.compressed ? entry.packedSize : entry.size;
  if (entry.offset > dataSize_ || stored > dataSize_ - entry.offset)
    throw std::runtime_error("NitroPak: entry exceeds archive bounds");
  std::vector<std::uint8_t> fetched;
  const std::uint8_t *src = nullptr;
  if (readRange_) {
    const auto absoluteOffset = dataOffset_ + entry.offset;
    const auto bytes = static_cast<std::size_t>(stored);
    fetched = readRange_(absoluteOffset, bytes);
    if (fetched.size() != bytes)
      throw std::runtime_error("NitroPak: short range read for " + entry.name);
    src = fetched.data();
  } else {
    if (dataOffset_ + entry.offset > bytes_.size() ||
        stored > bytes_.size() - (dataOffset_ + entry.offset))
      throw std::runtime_error("NitroPak: entry data is not resident");
    src = bytes_.data() + dataOffset_ + entry.offset;
  }
  std::vector<std::uint8_t> out;
  if (entry.compressed) {
    std::size_t consumed = 0;
    if (!inflateStream(src, static_cast<std::size_t>(stored), kMaxEntryBytes,
                       static_cast<std::size_t>(entry.size), out, consumed))
      throw std::runtime_error("NitroPak: failed to inflate entry " +
                               entry.name);
    if (consumed != stored)
      throw std::runtime_error("NitroPak: trailing data in entry " +
                               entry.name);
    return out;
  }

  out.assign(src, src + static_cast<std::size_t>(entry.size));
  // Nitro v3 PAK masks only the first 16 bytes of an uncompressed entry.
  // XORing the whole payload corrupts every JPEG/PNG after the header.
  const std::size_t masked = std::min<std::size_t>(out.size(), 16);
  for (std::size_t i = 0; i < masked; ++i)
    out[i] = static_cast<std::uint8_t>(out[i] ^ entry.key[i & 3u]);
  return out;
}

std::vector<std::uint8_t> PakArchive::read(std::string_view name) const {
  const auto *entry = find(name);
  if (!entry)
    throw std::out_of_range("NitroPak: missing entry " + std::string(name));
  return readEntry(*entry);
}

std::optional<std::pair<std::uint64_t, std::uint64_t>>
PakArchive::storedRange(std::string_view name) const {
  const auto *entry = find(name);
  if (!entry)
    return std::nullopt;
  const auto length =
      entry->compressed ? entry->packedSize : entry->size;
  return std::make_pair(dataOffset_ + entry->offset, length);
}

std::vector<std::uint8_t> PakArchive::read(const PakEntry &entry) const {
  return readEntry(entry);
}

} // namespace NitroPak
