// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <unordered_set>
#include <vector>

namespace N2System {

// NSX is NitroSharp's compiled module format, distinct from retail NSB.
// Layout verified against NitroSharp.NsScript's NsxModuleBuilder and
// NsxConstants (rebuild). Parsing a module does not execute its code.
enum class NsxSubroutineKind : uint8_t { Chapter = 0, Scene = 1, Function = 2 };
enum class NsxDialoguePartKind : uint8_t { Markup = 0, BlankLine = 1, CodeBlock = 2 };
struct NsxDialoguePart {
  NsxDialoguePartKind kind = NsxDialoguePartKind::BlankLine;
  uint16_t stringToken = 0;
  std::vector<uint8_t> code;
};
struct NsxDialogueBlock {
  std::string box, name;
  std::vector<NsxDialoguePart> parts;
};
struct NsxSubroutine {
  NsxSubroutineKind kind = NsxSubroutineKind::Chapter;
  std::string name;
  std::vector<std::string> parameters;
  uint32_t bytecodeStart = 0;
  std::vector<uint8_t> code;
  std::vector<NsxDialogueBlock> dialogue;
};
struct NsxSourceMapping {
  uint32_t sourceStart, sourceLength, codeStart, codeLength;
};

namespace nsx_detail {
struct Reader {
  const std::vector<uint8_t> &data;
  std::size_t pos, limit;
  void require(std::size_t n) const {
    if (pos > limit || n > limit - pos)
      throw std::runtime_error("truncated NSX field");
  }
  uint8_t u8() { require(1); return data[pos++]; }
  uint16_t u16() {
    const auto a = u8(); const auto b = u8();
    return static_cast<uint16_t>(a | (uint16_t(b) << 8));
  }
  uint32_t u32() {
    uint32_t n = 0;
    for (unsigned i = 0; i < 4; ++i) n |= uint32_t(u8()) << (i * 8);
    return n;
  }
  uint64_t u64() {
    uint64_t n = 0;
    for (unsigned i = 0; i < 8; ++i) n |= uint64_t(u8()) << (i * 8);
    return n;
  }
  void marker(std::string_view expected) {
    require(expected.size());
    for (unsigned char ch : expected)
      if (u8() != ch) throw std::runtime_error("invalid NSX section marker");
  }
  std::string str() {
    const auto n = u16(); require(n);
    std::string out;
    if (n) out.assign(reinterpret_cast<const char *>(data.data() + pos), n);
    pos += n;
    return out;
  }
  std::vector<uint8_t> bytes(std::size_t n) {
    require(n);
    auto first = data.begin() + static_cast<std::ptrdiff_t>(pos);
    pos += n;
    return {first, first + n};
  }
  void end() const {
    if (pos != limit) throw std::runtime_error("unexpected bytes in NSX record");
  }
};
inline void check(bool valid, const char *message) {
  if (!valid) throw std::runtime_error(message);
}
inline Reader table(const std::vector<uint8_t> &bytes, std::size_t start,
                    std::size_t end, std::string_view marker) {
  Reader r{bytes, start, end};
  r.marker(marker);
  const auto length = r.u32();
  check(length == end - r.pos && length >= 4, "invalid NSX table length");
  Reader trailer{bytes, end - 4, end};
  check(trailer.u32() == 0xffffffffu, "missing NSX table terminator");
  r.limit -= 4;
  return r;
}
inline std::vector<uint32_t> offsets(Reader &r) {
  const auto count = r.u16();
  r.require(std::size_t(count) * 4);
  std::vector<uint32_t> out;
  out.reserve(count);
  for (unsigned i = 0; i < count; ++i) out.push_back(r.u32());
  r.end();
  return out;
}
inline void orderedOffsets(const std::vector<uint32_t> &v, std::size_t length) {
  for (std::size_t i = 0; i < v.size(); ++i)
    check(v[i] < length && (i == 0 ? v[i] == 0 : v[i] > v[i - 1]),
          "invalid NSX record offset");
}
} // namespace nsx_detail

class NsxModule {
public:
  std::string name;
  int64_t sourceModificationTime = 0;
  std::vector<std::string> imports, strings;
  std::vector<NsxSubroutine> subroutines;
  std::vector<NsxSourceMapping> sourceMappings;

  const NsxSubroutine *findSubroutine(std::string_view name) const {
    for (const auto &sub : subroutines)
      if (sub.name == name) return &sub;
    return nullptr;
  }
  const std::string *getString(std::size_t token) const {
    return token < strings.size() ? &strings[token] : nullptr;
  }
  const NsxSourceMapping *sourceAt(uint32_t codeOffset) const {
    const NsxSourceMapping *best = nullptr;
    for (const auto &mapping : sourceMappings) {
      if (mapping.codeStart > codeOffset) break;
      if (codeOffset - mapping.codeStart < mapping.codeLength &&
          (!best || mapping.codeLength < best->codeLength))
        best = &mapping;
    }
    return best;
  }

  // The returned object owns decoded data. A malformed file never exposes a
  // partially parsed module. Table and record bounds are checked separately.
  static std::optional<NsxModule> parse(const std::vector<uint8_t> &bytes,
                                        std::string name, std::string &error) {
    using namespace nsx_detail;
    error.clear();
    try {
      check(bytes.size() >= 40 && bytes.size() <= 64u * 1024u * 1024u,
            "NSX file size out of bounds");
      Reader h{bytes, 0, 40};
      h.marker(std::string_view("NSX\0", 4));
      NsxModule module;
      module.name = std::move(name);
      const auto timestamp = h.u64();
      module.sourceModificationTime =
          timestamp <= uint64_t(std::numeric_limits<int64_t>::max())
              ? static_cast<int64_t>(timestamp)
              : -1 - static_cast<int64_t>(~timestamp);
      std::array<std::size_t, 7> section{};
      for (auto &offset : section) offset = h.u32();
      check(section[0] == 40, "invalid NSX first section offset");
      for (std::size_t i = 0; i < section.size(); ++i)
        check(section[i] <= bytes.size() && (!i || section[i] > section[i-1]),
              "invalid NSX section order");

      auto subTable = table(bytes, section[0], section[1], std::string_view("SUB\0", 4));
      auto subOffsets = offsets(subTable);
      auto rti = table(bytes, section[1], section[2], std::string_view("RTI\0", 4));
      std::vector<uint32_t> rtiOffsets;
      for (std::size_t i = 0; i < subOffsets.size(); ++i) rtiOffsets.push_back(rti.u16());
      const auto rtiStart = rti.pos;
      orderedOffsets(rtiOffsets, rti.limit - rtiStart);
      if (rtiOffsets.empty()) rti.end();

      auto imp = table(bytes, section[2], section[3], std::string_view("IMP\0", 4));
      const auto importCount = imp.u16();
      for (unsigned i = 0; i < importCount; ++i) module.imports.push_back(imp.str());
      imp.end();

      auto strTable = table(bytes, section[3], section[4], std::string_view("STR\0", 4));
      auto strOffsets = offsets(strTable);
      const auto heap = section[6];
      orderedOffsets(strOffsets, bytes.size() - heap);
      if (strOffsets.empty()) check(heap == bytes.size(), "unexpected NSX heap bytes");
      for (std::size_t i = 0; i < strOffsets.size(); ++i) {
        const auto next = i + 1 < strOffsets.size() ? heap + strOffsets[i+1] : bytes.size();
        Reader s{bytes, heap + strOffsets[i], next};
        module.strings.push_back(s.str());
        s.end();
      }

      const auto code = section[5];
      check(heap - code >= 4, "missing NSX code terminator");
      const auto codeEnd = heap - 4;
      Reader codeTrailer{bytes, codeEnd, heap};
      check(codeTrailer.u32() == 0xffffffffu, "invalid NSX code terminator");
      orderedOffsets(subOffsets, codeEnd - code);
      if (subOffsets.empty()) check(code == codeEnd, "unexpected NSX code bytes");

      auto dbg = table(bytes, section[4], section[5], std::string_view("DBG\0", 4));
      const auto mappingCount = dbg.u16();
      dbg.require(std::size_t(mappingCount) * 16);
      for (unsigned i = 0; i < mappingCount; ++i) {
        NsxSourceMapping m{dbg.u32(), dbg.u32(), dbg.u32(), dbg.u32()};
        check(m.sourceStart <= 0x7fffffffu &&
              m.sourceLength <= 0x7fffffffu - m.sourceStart &&
              m.codeStart <= codeEnd - code &&
              m.codeLength <= codeEnd - code - m.codeStart,
              "NSX source map out of bounds");
        module.sourceMappings.push_back(m);
      }
      dbg.end();
      std::stable_sort(module.sourceMappings.begin(), module.sourceMappings.end(),
                       [](const auto &a, const auto &b) { return a.codeStart < b.codeStart; });

      std::unordered_set<std::string> names;
      for (std::size_t i = 0; i < subOffsets.size(); ++i) {
        NsxSubroutine sub;
        const auto infoEnd = i + 1 < rtiOffsets.size() ?
            rtiStart + rtiOffsets[i+1] : rti.limit;
        Reader info{bytes, rtiStart + rtiOffsets[i], infoEnd};
        const auto kind = info.u8();
        check(kind <= 2, "unknown NSX subroutine kind");
        sub.kind = static_cast<NsxSubroutineKind>(kind);
        sub.name = info.str();
        check(!sub.name.empty() && names.insert(sub.name).second,
              "empty or duplicate NSX subroutine");
        const auto dialogueCount = info.u16();
        for (unsigned j = 0; j < dialogueCount; ++j) {
          NsxDialogueBlock block;
          block.box = info.str(); block.name = info.str();
          sub.dialogue.push_back(std::move(block));
        }
        if (sub.kind == NsxSubroutineKind::Function) {
          const auto count = info.u8();
          for (unsigned j = 0; j < count; ++j) sub.parameters.push_back(info.str());
        }
        info.end();

        const auto start = code + subOffsets[i];
        const auto next = i + 1 < subOffsets.size() ? code + subOffsets[i+1] : codeEnd;
        Reader body{bytes, start, next};
        // Compiler stores bytes AFTER the size word, including the dialogue
        // count/offset table, the executable body and the dialogue records.
        const auto length = body.u16();
        check(length == next - body.pos, "NSX subroutine length mismatch");
        check(body.u16() == dialogueCount, "NSX dialogue count mismatch");
        std::vector<uint32_t> blockOffsets;
        for (unsigned j = 0; j < dialogueCount; ++j) blockOffsets.push_back(body.u16());
        const auto bytecodeStart = body.pos;
        sub.bytecodeStart = static_cast<uint32_t>(bytecodeStart - code);
        for (std::size_t j = 0; j < blockOffsets.size(); ++j)
          check(blockOffsets[j] < next - bytecodeStart &&
                (j == 0 || blockOffsets[j] > blockOffsets[j-1]),
                "invalid NSX dialogue offset");
        const auto mainLength = blockOffsets.empty() ? next - bytecodeStart : blockOffsets[0];
        sub.code = body.bytes(mainLength);
        for (std::size_t j = 0; j < blockOffsets.size(); ++j) {
          const auto blockEnd = j + 1 < blockOffsets.size() ?
              bytecodeStart + blockOffsets[j+1] : next;
          Reader block{bytes, bytecodeStart + blockOffsets[j], blockEnd};
          const auto partCount = block.u8();
          for (unsigned p = 0; p < partCount; ++p) {
            NsxDialoguePart part;
            const auto type = block.u8();
            check(type <= 2, "unknown NSX dialogue part");
            part.kind = static_cast<NsxDialoguePartKind>(type);
            if (part.kind == NsxDialoguePartKind::Markup) {
              part.stringToken = block.u16();
              check(module.getString(part.stringToken) != nullptr, "invalid NSX markup token");
            } else if (part.kind == NsxDialoguePartKind::CodeBlock) {
              const auto n = block.u16();
              part.code = block.bytes(n);
            }
            sub.dialogue[j].parts.push_back(std::move(part));
          }
          check(block.u8() == 0x38, "missing NSX dialogue return");
          block.end();
        }
        module.subroutines.push_back(std::move(sub));
      }
      return module;
    } catch (const std::exception &e) {
      error = e.what();
      return std::nullopt;
    }
  }
};
} // namespace N2System
