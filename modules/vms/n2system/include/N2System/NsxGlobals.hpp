// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include <N2System/NsxWriter.hpp>

namespace N2System {
// The compiler writes a separate globals lookup file. Its slots are shared
// by every NSX module in a compilation, rather than assigned per module.
struct NsxGlobals {
  std::vector<std::string> variables, flags;
  std::vector<uint16_t> systemVariables, systemFlags;

  std::optional<uint16_t> find(std::string_view name, bool flag = false) const {
    const auto &list = flag ? flags : variables;
    for (std::size_t i = 0; i < list.size(); ++i)
      if (list[i] == name) return static_cast<uint16_t>(i);
    return std::nullopt;
  }
  uint16_t ensure(std::string name, bool flag = false) {
    if (auto token = find(name,flag)) return *token;
    auto &list = flag ? flags : variables;
    auto &sys = flag ? systemFlags : systemVariables;
    nsx_detail::check(!name.empty() && list.size() < 0xffffu, "NSX global slot limit");
    const auto token = static_cast<uint16_t>(list.size());
    if (name.compare(0,6,"SYSTEM") == 0) sys.push_back(token);
    list.push_back(std::move(name)); return token;
  }
  std::vector<uint8_t> encode() const {
    using namespace nsx_detail;
    Writer out, heap;
    auto table = [&](const std::vector<std::string> &names,
                     const std::vector<uint16_t> &sys) {
      out.count16(names.size());
      std::unordered_set<std::string> unique;
      for (const auto &name : names) {
        check(!name.empty() && unique.insert(name).second,"invalid NSX global name");
        out.offset(heap.data.size()); heap.str(name);
      }
      out.count16(sys.size());
      std::unordered_set<uint16_t> indices;
      for (auto token : sys) {
        check(token < names.size() && indices.insert(token).second,"invalid NSX system slot");
        out.u16(token);
      }
    };
    table(variables,systemVariables); table(flags,systemFlags);
    out.append(heap.data);
    check(out.data.size() <= 64u*1024u*1024u,"NSX globals file limit");
    return std::move(out.data);
  }
  static std::optional<NsxGlobals> parse(const std::vector<uint8_t> &bytes,
                                         std::string &error) {
    using namespace nsx_detail;
    error.clear();
    try {
      check(bytes.size() >= 8 && bytes.size() <= 64u*1024u*1024u,
            "NSX globals file size out of bounds");
      Reader r{bytes,0,bytes.size()};
      NsxGlobals out;
      auto table = [&](std::vector<uint16_t> &sys) {
        const auto count = r.u16();
        std::vector<uint32_t> offsets;
        r.require(std::size_t(count)*4);
        for (unsigned i=0;i<count;++i) offsets.push_back(r.u32());
        const auto n = r.u16();
        std::unordered_set<uint16_t> indices;
        for (unsigned i=0;i<n;++i) {
          const auto token = r.u16();
          check(token < count && indices.insert(token).second,"invalid NSX system slot");
          sys.push_back(token);
        }
        return offsets;
      };
      auto var = table(out.systemVariables);
      auto flag = table(out.systemFlags);
      const auto heap = r.pos;
      const auto variableCount = var.size();
      var.insert(var.end(),flag.begin(),flag.end());
      orderedOffsets(var,bytes.size()-heap);
      if (var.empty()) r.end();
      std::unordered_set<std::string> variableNames, flagNames;
      for (std::size_t i=0;i<var.size();++i) {
        Reader name{bytes,heap+var[i],i+1<var.size()?heap+var[i+1]:bytes.size()};
        auto s=name.str(); name.end();
        auto &unique = i<variableCount?variableNames:flagNames;
        check(!s.empty() && unique.insert(s).second,"invalid NSX global name");
        (i<variableCount?out.variables:out.flags).push_back(std::move(s));
      }
      return out;
    } catch(const std::exception &e) {
      error=e.what(); return std::nullopt;
    }
  }
};
} // namespace N2System
