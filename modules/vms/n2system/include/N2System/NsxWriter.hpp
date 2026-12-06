// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include <N2System/NsxModule.hpp>

namespace N2System {
namespace nsx_detail {
struct Writer {
  std::vector<uint8_t> data;
  void u8(uint8_t n) { data.push_back(n); }
  void u16(uint16_t n) { u8(static_cast<uint8_t>(n)); u8(static_cast<uint8_t>(n >> 8)); }
  void u32(uint32_t n) {
    for (unsigned i = 0; i < 4; ++i) u8(static_cast<uint8_t>(n >> (i * 8)));
  }
  void u64(uint64_t n) {
    for (unsigned i = 0; i < 8; ++i) u8(static_cast<uint8_t>(n >> (i * 8)));
  }
  void str(std::string_view s) {
    count16(s.size()); data.insert(data.end(),s.begin(),s.end());
  }
  void count16(std::size_t n) {
    check(n <= 0xffffu, "NSX 16-bit field overflow"); u16(static_cast<uint16_t>(n));
  }
  void count8(std::size_t n) {
    check(n <= 0xffu, "NSX 8-bit field overflow"); u8(static_cast<uint8_t>(n));
  }
  void offset(std::size_t n) {
    check(n <= 0x7fffffffu, "NSX 32-bit offset overflow"); u32(static_cast<uint32_t>(n));
  }
  void append(const std::vector<uint8_t> &bytes) {
    data.insert(data.end(),bytes.begin(),bytes.end());
  }
  void endMarker() { u32(0xffffffffu); }
  void patch16(std::size_t pos, std::size_t n) {
    check(pos <= data.size() && data.size()-pos >= 2 && n <= 0xffffu,
          "NSX 16-bit patch overflow");
    data[pos] = static_cast<uint8_t>(n);
    data[pos+1] = static_cast<uint8_t>(n >> 8);
  }
  void patch32(std::size_t pos, std::size_t n) {
    check(pos <= data.size() && data.size()-pos >= 4 && n <= 0x7fffffffu,
          "NSX 32-bit patch overflow");
    for (unsigned i = 0; i < 4; ++i) data[pos+i] = static_cast<uint8_t>(n >> (i*8));
  }
};
} // namespace nsx_detail

// Encode the compiler's wire format; all size/offset fields are checked
// before narrowing. Main code and dialogue code are distinct records.
inline std::vector<uint8_t> serializeNsx(const NsxModule &module) {
  using namespace nsx_detail;
  Writer sub, rtiOffsets, rti, imp, strings, debug, code, heap;
  sub.count16(module.subroutines.size());
  for (const auto &s : module.subroutines) {
    check(!s.name.empty(), "empty NSX subroutine name");
    sub.offset(code.data.size());
    rtiOffsets.count16(rti.data.size());
    rti.u8(static_cast<uint8_t>(s.kind));
    rti.str(s.name);
    rti.count16(s.dialogue.size());
    for (const auto &block : s.dialogue) {
      rti.str(block.box); rti.str(block.name);
    }
    if (s.kind == NsxSubroutineKind::Function) {
      rti.count8(s.parameters.size());
      for (const auto &p : s.parameters) rti.str(p);
    } else check(s.parameters.empty(),"non-function NSX parameters");

    const auto start = code.data.size();
    code.u16(0);
    code.count16(s.dialogue.size());
    for (std::size_t i = 0; i < s.dialogue.size(); ++i) code.u16(0);
    const auto bytecodeStart = code.data.size();
    code.append(s.code);
    for (std::size_t i = 0; i < s.dialogue.size(); ++i) {
      code.patch16(start+4+i*2, code.data.size()-bytecodeStart);
      code.count8(s.dialogue[i].parts.size());
      for (const auto &p : s.dialogue[i].parts) {
        code.u8(static_cast<uint8_t>(p.kind));
        switch (p.kind) {
        case NsxDialoguePartKind::Markup:
          check(p.stringToken < module.strings.size(),"invalid NSX markup string");
          code.u16(p.stringToken); break;
        case NsxDialoguePartKind::BlankLine: break;
        case NsxDialoguePartKind::CodeBlock:
          code.count16(p.code.size()); code.append(p.code); break;
        default: throw std::runtime_error("unknown NSX dialogue part");
        }
      }
      code.u8(0x38);
    }
    code.patch16(start,code.data.size()-start-2);
  }
  rtiOffsets.append(rti.data);
  imp.count16(module.imports.size());
  for (const auto &name : module.imports) imp.str(name);
  strings.count16(module.strings.size());
  for (const auto &s : module.strings) {
    strings.offset(heap.data.size()); heap.str(s);
  }
  debug.count16(module.sourceMappings.size());
  auto mappings = module.sourceMappings;
  std::stable_sort(mappings.begin(),mappings.end(),[](const auto &a,const auto &b) {
    return a.codeStart < b.codeStart;
  });
  for (const auto &m : mappings) {
    check(m.codeStart <= code.data.size() &&
          m.codeLength <= code.data.size()-m.codeStart, "NSX debug span out of bounds");
    debug.u32(m.sourceStart); debug.u32(m.sourceLength);
    debug.u32(m.codeStart); debug.u32(m.codeLength);
  }
  Writer out;
  out.data = {'N','S','X',0};
  out.u64(static_cast<uint64_t>(module.sourceModificationTime));
  out.data.resize(40);
  auto table = [&](unsigned index, const char *marker, Writer &w) {
    out.patch32(12+index*4,out.data.size());
    out.data.insert(out.data.end(),marker,marker+3);
    out.u8(0);
    w.endMarker();
    out.offset(w.data.size());
    out.append(w.data);
  };
  table(0,"SUB",sub); table(1,"RTI",rtiOffsets); table(2,"IMP",imp);
  table(3,"STR",strings); table(4,"DBG",debug);
  out.patch32(32,out.data.size()); code.endMarker(); out.append(code.data);
  out.patch32(36,out.data.size()); out.append(heap.data);
  check(out.data.size() <= 64u*1024u*1024u,"NSX file size limit");
  return std::move(out.data);
}
} // namespace N2System
