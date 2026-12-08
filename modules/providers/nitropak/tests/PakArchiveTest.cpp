// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <NitroPak/PakArchive.hpp>

#include <zlib.h>

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;

void require(bool condition, const char *message) {
  if (!condition)
    throw std::runtime_error(message);
}

template <typename F> void rejects(F fn, const char *message) {
  bool failed = false;
  try {
    fn();
  } catch (const std::exception &) {
    failed = true;
  }
  require(failed, message);
}

void put32(Bytes &out, std::uint32_t value) {
  for (int i = 0; i < 4; ++i)
    out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

void append(Bytes &out, std::string_view text) {
  out.insert(out.end(), text.begin(), text.end());
}

Bytes compress(const Bytes &input) {
  uLongf capacity = compressBound(static_cast<uLong>(input.size()));
  Bytes out(capacity);
  if (compress2(out.data(), &capacity, input.data(),
                static_cast<uLong>(input.size()),
                Z_DEFAULT_COMPRESSION) != Z_OK)
    throw std::runtime_error("test: zlib compression failed");
  out.resize(capacity);
  return out;
}

std::string printable(std::string_view text) {
  std::string out;
  for (unsigned char c : text) {
    if (c >= 0x20 && c < 0x7f) {
      out.push_back(static_cast<char>(c));
    } else {
      char buffer[8];
      std::snprintf(buffer, sizeof(buffer), "\\x%02X", c);
      out += buffer;
    }
  }
  return out;
}

struct Spec {
  std::string name;
  Bytes payload;
  bool compressed = true;
  int forceFlag = -1;
};

Bytes buildPak(const std::vector<Spec> &specs, std::string_view title) {
  Bytes data;
  struct Meta {
    std::uint32_t offset, size, packed, flag;
    std::uint8_t key[4];
  };
  std::vector<Meta> metas;
  for (std::size_t i = 0; i < specs.size(); ++i) {
    Meta meta{};
    meta.offset = static_cast<std::uint32_t>(data.size());
    meta.size = static_cast<std::uint32_t>(specs[i].payload.size());
    meta.flag = specs[i].compressed ? 1u : 0u;
    if (specs[i].forceFlag >= 0)
      meta.flag = static_cast<std::uint32_t>(specs[i].forceFlag);
    for (std::size_t j = 0; j < 4; ++j)
      meta.key[j] = static_cast<std::uint8_t>(0x41u + i * 4u + j);

    if (specs[i].compressed) {
      const auto packed = compress(specs[i].payload);
      meta.packed = static_cast<std::uint32_t>(packed.size());
      data.insert(data.end(), packed.begin(), packed.end());
    } else {
      for (std::size_t j = 0; j < specs[i].payload.size(); ++j)
        data.push_back(
            static_cast<std::uint8_t>(specs[i].payload[j] ^ meta.key[j & 3u]));
    }
    metas.push_back(meta);
  }

  Bytes toc;
  std::size_t position = 0;
  for (std::size_t i = 0; i < specs.size(); ++i) {
    const auto &spec = specs[i];
    const auto &meta = metas[i];
    position += 4 + spec.name.size() + 20;
    const auto key = static_cast<std::uint32_t>(meta.key[0]) |
                     (static_cast<std::uint32_t>(meta.key[1]) << 8) |
                     (static_cast<std::uint32_t>(meta.key[2]) << 16) |
                     (static_cast<std::uint32_t>(meta.key[3]) << 24);
    put32(toc, static_cast<std::uint32_t>(spec.name.size()));
    append(toc, spec.name);
    put32(toc, meta.offset ^ key);
    put32(toc, meta.size ^ key);
    put32(toc, static_cast<std::uint32_t>(position) ^ key);
    put32(toc, meta.flag ^ key);
    put32(toc, meta.packed ^ key);
  }

  const auto tocZlib = compress(toc);
  Bytes out;
  put32(out, NitroPak::PakArchive::kVersion3);
  out.resize(260, 0); // version + 256-byte NUL-padded title
  for (std::size_t i = 0; i < title.size(); ++i)
    out[4 + i] = static_cast<std::uint8_t>(title[i]);
  put32(out, 100);
  put32(out, 0x12345678);
  put32(out, 0x9abcdef0);
  put32(out, static_cast<std::uint32_t>(tocZlib.size()));
  out.insert(out.end(), tocZlib.begin(), tocZlib.end());
  out.insert(out.end(), data.begin(), data.end());
  return out;
}

Bytes repeated(std::string_view pattern, std::size_t count) {
  Bytes out;
  for (std::size_t i = 0; i < count; ++i)
    append(out, pattern);
  return out;
}

std::vector<Spec> fixtures() {
  std::vector<Spec> specs;
  specs.push_back(
      {"script\\main.nps",
       repeated("<A HREF=\"next.nps\" OPERATOR=\"flag=1\">\r\n", 512), true,
       -1});
  specs.push_back({"data\\palette.bin",
                   {0x00, 0x01, 0x7f, 0x80, 0xff, 0xfe, 0x55, 0xaa},
                   false,
                   -1});
  specs.push_back({"SYSTEM\\CFG.INI",
                   Bytes({'[', 's', 'e', 't', 't', 'i', 'n', 'g', 's', ']'}),
                   true, -1});
  specs.push_back({"script\\empty.nps", {}, true, -1});
  specs.push_back({"data\\empty.bin", {}, false, -1});
  return specs;
}

void testSynthetic() {
  const auto specs = fixtures();
  const NitroPak::PakArchive archive(buildPak(specs, "synthetic"));
  require(archive.version() == 3, "wrong version");
  require(archive.title() == "synthetic", "wrong title");
  require(archive.entries().size() == specs.size(), "wrong entry count");
  require(archive.dataOffset() > NitroPak::PakArchive::kHeaderSize,
          "TOC stream was not consumed");
  require(archive.contains("script/main.nps"), "normalized lookup failed");
  require(archive.contains("SCRIPT\\MAIN.NPS"), "case lookup failed");
  require(!archive.contains("missing.nps"), "unknown entry reported present");

  for (std::size_t i = 0; i < specs.size(); ++i) {
    const auto expected = specs[i].payload;
    require(archive.read(specs[i].name) == expected, "payload mismatch");
    const auto normalized = NitroPak::PakArchive::normalize(specs[i].name);
    require(archive.read(normalized) == expected, "lookup payload mismatch");
    require(archive.read(archive.entries()[i]) == expected,
            "entry payload mismatch");
    require(archive.entries()[i].compressed == specs[i].compressed,
            "compression flag mismatch");
  }
  const auto *found = archive.find("data/palette.bin");
  require(found != nullptr && found->size == 8, "find() failed");
  require(archive.names().size() == specs.size(), "names() failed");
  require(archive.names()[2] == "system/cfg.ini", "name normalization failed");
}

void testLazyRanges() {
  const auto specs = fixtures();
  const auto full = buildPak(specs, "lazy");
  const auto tocSize = static_cast<std::size_t>(full[272]) |
                       (static_cast<std::size_t>(full[273]) << 8) |
                       (static_cast<std::size_t>(full[274]) << 16) |
                       (static_cast<std::size_t>(full[275]) << 24);
  const auto prefixSize = NitroPak::PakArchive::kHeaderSize + tocSize;
  require(prefixSize < full.size(), "fixture must contain a data region");
  Bytes prefix(full.begin(), full.begin() + prefixSize);
  std::size_t rangeBytes = 0;
  NitroPak::PakArchive archive(
      std::move(prefix), full.size(),
      [&full, &rangeBytes](std::uint64_t offset, std::size_t count) {
        require(offset <= full.size() && count <= full.size() - offset,
                "lazy range must remain inside archive");
        rangeBytes += count;
        return Bytes(full.begin() + static_cast<std::size_t>(offset),
                     full.begin() + static_cast<std::size_t>(offset) + count);
      });
  require(archive.entries().size() == specs.size(),
          "lazy TOC entry count mismatch");
  require(rangeBytes == 0, "mount must not read entry payloads");
  require(archive.read("script/main.nps") == specs[0].payload,
          "lazy compressed entry payload mismatch");
  require(rangeBytes == archive.entries()[0].packedSize,
          "lazy read must fetch only the requested packed entry");
  const auto predicted = archive.storedRange("data/palette.bin");
  require(predicted &&
              predicted->first ==
                  archive.dataOffset() + archive.entries()[1].offset &&
              predicted->second == specs[1].payload.size(),
          "predictive range must identify exactly the stored entry bytes");
  const auto beforeRaw = rangeBytes;
  require(archive.read("data/palette.bin") == specs[1].payload,
          "lazy raw entry payload mismatch");
  require(rangeBytes - beforeRaw == specs[1].payload.size(),
          "lazy raw read must fetch only the requested entry");
}

void testRejects() {
  const auto specs = fixtures();
  const auto valid = buildPak(specs, "synthetic");

  auto truncatedHeader = valid;
  truncatedHeader.resize(100);
  rejects([&] { (void)NitroPak::PakArchive(truncatedHeader); },
          "truncated header accepted");

  auto badVersion = valid;
  badVersion[0] = 2;
  rejects([&] { (void)NitroPak::PakArchive(badVersion); },
          "non-version-3 archive accepted");

  auto badToc = valid;
  badToc[280] ^= 0xff;
  rejects([&] { (void)NitroPak::PakArchive(badToc); },
          "corrupted TOC accepted");

  const NitroPak::PakArchive archive(valid);
  const auto end = archive.dataOffset();
  auto shortData = valid;
  shortData.resize(end + 4);
  rejects([&] { (void)NitroPak::PakArchive(shortData); },
          "truncated data region accepted");

  rejects([&] { (void)archive.read("nope.nps"); }, "missing entry accepted");
  auto badEntry = archive.entries()[0];
  badEntry.offset = archive.dataSize();
  rejects([&] { (void)archive.read(badEntry); }, "out-of-range entry accepted");

  rejects([&] { (void)NitroPak::PakArchive(nullptr, 16); },
          "null archive data accepted");

  auto duplicates = specs;
  duplicates.push_back(duplicates.front());
  rejects([&] { (void)NitroPak::PakArchive(buildPak(duplicates, "dup")); },
          "duplicate entry name accepted");

  auto badFlag = specs;
  badFlag[0].forceFlag = 2;
  rejects([&] { (void)NitroPak::PakArchive(buildPak(badFlag, "flag")); },
          "unknown storage flag accepted");
}

void testOpenFile() {
  const auto specs = fixtures();
  const auto bytes = buildPak(specs, "on-disk");
  const auto stamp =
      std::chrono::steady_clock::now().time_since_epoch().count();
  const auto path = std::filesystem::temp_directory_path() /
                    ("kotonoha-nitropak-" + std::to_string(stamp) + ".pak");
  {
    std::ofstream out(path, std::ios::binary);
    require(out.good(), "cannot create temporary PAK");
    out.write(reinterpret_cast<const char *>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
  }
  try {
    const auto archive = NitroPak::PakArchive::openFile(path);
    require(archive.title() == "on-disk", "openFile() read wrong title");
    require(archive.read("script/main.nps") == specs[0].payload,
            "openFile() read wrong payload");
  } catch (...) {
    std::filesystem::remove(path);
    throw;
  }
  std::filesystem::remove(path);
}

void testSample() {
  const char *env = std::getenv("NITRO_PAK_SAMPLE");
  if (!env || !*env) {
    std::cout << "  sample: skipped (set NITRO_PAK_SAMPLE to enable)\n";
    return;
  }
  const auto archive = NitroPak::PakArchive::openFile(env);
  std::cout << "  sample: "
            << printable(std::filesystem::path(env).filename().string())
            << " entries=" << archive.entries().size() << "\n";
  require(!archive.entries().empty(), "sample archive has no entries");
  const auto count = std::min<std::size_t>(5, archive.entries().size());
  for (std::size_t i = 0; i < count; ++i) {
    const auto &name = archive.entries()[i].name;
    const auto bytes = archive.read(archive.entries()[i]);
    std::cout << "    [" << i << "] " << printable(name) << " (" << bytes.size()
              << " bytes)\n";
    require(!bytes.empty(), "sample entry decoded to empty data");
  }
}

} // namespace

int main() {
  try {
    testSynthetic();
    testLazyRanges();
    testRejects();
    testOpenFile();
    testSample();
    std::cout << "Kotonoha.NitroPak: all checks passed\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << "Kotonoha.NitroPak: FAILED: " << error.what() << "\n";
    return 1;
  }
}
