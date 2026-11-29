// Synthetic School Days HQ save-codec round trip; no retail data required.
#include <Kotonoha/routing/SchoolDaysPersistenceCodec.hpp>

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

} // namespace

int main() {
  try {
    Kotonoha::SchoolDaysFlgH flags;
    Kotonoha::SchoolDaysFlgHEntry entry;
    entry.key = u"TEST_FLAG";
    entry.identifier = 7;
    entry.type = 3;
    entry.integer = 42;
    entry.floatBits = 0x3f800000u;
    entry.stringValue = u"valor";
    flags.entries.push_back(entry);

    std::vector<std::uint8_t> bytes;
    std::string error;
    require(Kotonoha::SchoolDaysPersistenceCodec::SerializeFlgH(flags, &bytes,
                                                                &error),
            "FlgH serialization must succeed: " + error);
    require(bytes.size() >= 4 && std::string(bytes.begin(), bytes.begin() + 4) ==
                                     "FlgH",
            "FlgH payload must start with its retail magic");

    Kotonoha::SchoolDaysFlgH decoded;
    require(Kotonoha::SchoolDaysPersistenceCodec::ParseFlgH(bytes, &decoded,
                                                            &error),
            "FlgH parse must succeed: " + error);
    require(decoded.entries.size() == 1 &&
                decoded.entries[0].key == u"TEST_FLAG" &&
                decoded.entries[0].integer == 42,
            "FlgH entry must round-trip exactly");

    Kotonoha::SchoolDaysSLog save;
    Kotonoha::SchoolDaysSLogRecord record;
    record.tag = 3;
    record.name = u"00-00-A00";
    record.secondary = u"SEC";
    record.integer = 9;
    record.flags = flags;
    save.records.push_back(record);

    std::vector<std::uint8_t> sLogBytes;
    require(Kotonoha::SchoolDaysPersistenceCodec::SerializeSLog(save, &sLogBytes,
                                                                &error),
            "SLog serialization must succeed: " + error);
    Kotonoha::SchoolDaysSLog sLogDecoded;
    require(Kotonoha::SchoolDaysPersistenceCodec::ParseSLog(
                sLogBytes, &sLogDecoded, &error),
            "SLog parse must succeed: " + error);
    require(sLogDecoded.records.size() == 1 &&
                sLogDecoded.records[0].name == u"00-00-A00" &&
                sLogDecoded.records[0].flags.entries.size() == 1,
            "SLog record must round-trip with its FlgH snapshot");

    std::cout << "School Days shared save codec regressions passed\n";
    return 0;
  } catch (const std::exception &failure) {
    std::cerr << "School Days shared save codec regression: " << failure.what()
              << '\n';
    return 1;
  }
}
