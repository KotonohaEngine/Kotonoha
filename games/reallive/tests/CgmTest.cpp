// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#include <RealLive/Cgm.hpp>
#include <iostream>
#include <sstream>
#include <stdexcept>
using namespace RealLive;
static void check(bool ok, const char *msg) {
  if (!ok) throw std::runtime_error(msg);
}
static std::vector<std::uint8_t> fixture(bool v2) {
  const std::size_t stride = v2 ? 60 : 36;
  std::vector<std::uint8_t> data(stride * 2, 0);
  data[0] = 'A'; data[1] = '1'; data[32] = 12;
  data[stride] = 'B'; data[stride + 1] = '2'; data[stride + 32] = 44;
  std::vector<std::uint8_t> bytes(0x28, 0);
  const std::string header = "CGTABLE";
  std::copy(header.begin(), header.end(), bytes.begin());
  bytes[7] = v2 ? '2' : '1';
  bytes[0x10] = 2;
  auto add = [&](unsigned byte) {
    bytes.push_back(std::uint8_t(byte ^ kXorMask[(bytes.size() - 0x20) % 256]));
  };
  for (std::size_t i = 0; i < data.size();) {
    const auto count = std::min<std::size_t>(8, data.size() - i);
    add((1u << count) - 1u);
    for (std::size_t k = 0; k < count; ++k) add(data[i++]);
  }
  return bytes;
}
int main() {
  for (bool v2 : {false, true}) {
    auto bytes = fixture(v2);
    auto table = CgmTable::decode(bytes);
    check(table.total() == 2 && table.viewed() == 0 && table.percent() == 0,
          "initial count");
    check(table.flag("g00/a1.G00") == 12 && table.status("A1") == 0 &&
          table.status("UNKNOWN") == -1, "filename/flag mapping");
    check(table.mark(12) && !table.mark(12) && !table.mark(99),
          "idempotent viewing and unknown flag");
    check(table.viewed() == 1 && table.percent() == 50 &&
          table.status("a1") == 1, "view progress");
    std::stringstream journal;
    writeCgmProgress(journal, table.viewedFlags());
    auto restored = CgmTable::decode(bytes);
    restored.merge(readCgmProgress(journal));
    restored.merge({44, 99});
    check(restored.percent() == 100 && restored.viewed() == 2, "merge");
    bytes.pop_back();
    bool rejected = false;
    try { (void)CgmTable::decode(bytes); }
    catch (const std::runtime_error &) { rejected = true; }
    check(rejected, "truncated payload");
  }
  for (const char *bad : {"x 0", "REALLIVE-CGM-PROGRESS-1 2 3 3",
                          "REALLIVE-CGM-PROGRESS-1 1 -2",
                          "REALLIVE-CGM-PROGRESS-1 0 trailing"}) {
    std::istringstream in(bad);
    bool rejected = false;
    try { (void)readCgmProgress(in); }
    catch (const std::runtime_error &) { rejected = true; }
    check(rejected, "invalid progress");
  }
  std::cout << "RealLive CGM regression passed\n";
}
