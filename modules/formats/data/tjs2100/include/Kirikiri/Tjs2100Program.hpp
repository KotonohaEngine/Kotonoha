#pragma once

#include <array>
#include <cstdint>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace Kirikiri {

// Neutral compiled-script records. No engine or execution dependencies.
// Header-only so native Xcode/MSBuild and CMake share the same reader.
struct TjsConstantRef {
  std::int16_t type = 0;
  std::int16_t index = 0;
};
struct TjsCodeObject {
  std::array<std::int32_t, 12> header{};
  std::vector<std::int16_t> code;
  std::vector<TjsConstantRef> constants;
  std::vector<std::pair<std::int32_t, std::int32_t>> properties;
};
struct TjsProgram {
  std::array<std::vector<std::int64_t>, 4> integers;
  std::vector<double> reals;
  std::vector<std::string> strings;
  std::vector<std::vector<std::uint8_t>> octets;
  std::int32_t top = -1;
  std::vector<TjsCodeObject> objects;
};

namespace tjs2100_detail {
class Reader {
  const std::uint8_t *data_;
  std::size_t size_;
  std::size_t pos_ = 0;

public:
  Reader(const std::uint8_t *data, std::size_t size)
      : data_(data), size_(size) {}
  std::size_t remaining() const { return size_ - pos_; }
  void require(std::size_t size) const {
    if (size > remaining())
      throw std::runtime_error("TJS2100: truncated program record");
  }
  std::uint64_t read(unsigned width) {
    require(width);
    std::uint64_t value = 0;
    for (unsigned i = 0; i < width; ++i)
      value |= std::uint64_t(data_[pos_++]) << (8 * i);
    return value;
  }
  std::int64_t signedRead(unsigned width) {
    const auto value = read(width);
    const unsigned bits = width * 8;
    if (!(value & (std::uint64_t(1) << (bits - 1))))
      return static_cast<std::int64_t>(value);
    const auto mask = width == 8 ? ~std::uint64_t(0)
                                 : (std::uint64_t(1) << bits) - 1;
    return -1 - static_cast<std::int64_t>((~value) & mask);
  }
  std::uint32_t u32() { return static_cast<std::uint32_t>(read(4)); }
  std::int32_t i32() { return static_cast<std::int32_t>(signedRead(4)); }
  std::int16_t i16() { return static_cast<std::int16_t>(signedRead(2)); }
  std::size_t count(std::size_t stride, std::size_t limit = 1048576) {
    const auto n = u32();
    if (n > limit || n > remaining() / stride)
      throw std::runtime_error("TJS2100: invalid program count");
    return n;
  }
  void skip(std::size_t n) { require(n); pos_ += n; }
  void padding(std::size_t n) { skip((4 - n % 4) % 4); }
  Reader sub(std::size_t size) {
    require(size);
    Reader result(data_ + pos_, size);
    pos_ += size;
    return result;
  }
  void tag(const char *expected, unsigned size) {
    require(size);
    if (std::memcmp(data_ + pos_, expected, size) != 0)
      throw std::runtime_error("TJS2100: invalid program tag");
    pos_ += size;
  }
  void done() const {
    if (remaining())
      throw std::runtime_error("TJS2100: trailing program data");
  }
};
inline void utf8(std::string &s, std::uint32_t c) {
  if (c < 0x80) {
    s += static_cast<char>(c);
    return;
  }
  unsigned bytes = c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
  const unsigned lead = bytes == 2 ? 0xc0 : bytes == 3 ? 0xe0 : 0xf0;
  s += static_cast<char>(lead | (c >> (6 * (bytes - 1))));
  while (--bytes)
    s += static_cast<char>(0x80 | ((c >> (6 * (bytes - 1))) & 63));
}
inline bool index(std::int32_t i, std::size_t size, bool optional = false) {
  return (optional && i == -1) ||
         (i >= 0 && static_cast<std::size_t>(i) < size);
}
} // namespace tjs2100_detail

inline TjsProgram decodeTjs2100Program(const std::vector<std::uint8_t> &bytes) {
  using namespace tjs2100_detail;
  if (bytes.size() > 64u * 1024u * 1024u)
    throw std::runtime_error("TJS2100: program size limit");
  Reader file(bytes.data(), bytes.size());
  file.tag("TJS2100", 8);
  if (file.u32() != bytes.size())
    throw std::runtime_error("TJS2100: file size mismatch");
  file.tag("DATA", 4);
  const auto dataSize = file.u32();
  if (dataSize < 8)
    throw std::runtime_error("TJS2100: invalid DATA size");
  auto data = file.sub(dataSize - 8);
  TjsProgram result;
  for (unsigned i = 0; i < 4; ++i) {
    const unsigned width = 1u << i;
    const auto n = data.count(width);
    auto &pool = result.integers[i];
    pool.reserve(n);
    for (std::size_t j = 0; j < n; ++j)
      pool.push_back(data.signedRead(width));
    data.padding(n * width);
  }
  const auto reals = data.count(8);
  result.reals.reserve(reals);
  static_assert(sizeof(double) == 8, "TJS2100 requires binary64");
  for (std::size_t i = 0; i < reals; ++i) {
    const auto bits = data.read(8);
    double value;
    std::memcpy(&value, &bits, sizeof(value));
    result.reals.push_back(value);
  }
  const auto strings = data.count(4, 65536);
  result.strings.reserve(strings);
  for (std::size_t i = 0; i < strings; ++i) {
    const auto n = data.count(2);
    std::string value;
    for (std::size_t j = 0; j < n; ++j) {
      auto c = static_cast<std::uint32_t>(data.read(2));
      if (c >= 0xd800 && c <= 0xdbff) {
        if (++j == n)
          throw std::runtime_error("TJS2100: truncated UTF-16 pair");
        const auto low = static_cast<std::uint32_t>(data.read(2));
        if (low < 0xdc00 || low > 0xdfff)
          throw std::runtime_error("TJS2100: invalid UTF-16 pair");
        c = 0x10000 + ((c - 0xd800) << 10) + low - 0xdc00;
      } else if (c >= 0xdc00 && c <= 0xdfff) {
        throw std::runtime_error("TJS2100: invalid UTF-16 pair");
      }
      utf8(value, c);
    }
    result.strings.push_back(std::move(value));
    data.padding(n * 2);
  }
  const auto octets = data.count(4, 65536);
  result.octets.reserve(octets);
  for (std::size_t i = 0; i < octets; ++i) {
    const auto n = data.count(1);
    std::vector<std::uint8_t> value;
    value.reserve(n);
    for (std::size_t j = 0; j < n; ++j)
      value.push_back(static_cast<std::uint8_t>(data.read(1)));
    result.octets.push_back(std::move(value));
    data.padding(n);
  }
  data.done();

  file.tag("OBJS", 4);
  const auto objectSize = file.u32();
  if (objectSize < 16)
    throw std::runtime_error("TJS2100: invalid OBJS size");
  auto objects = file.sub(objectSize - 8);
  file.done();
  result.top = objects.i32();
  const auto count = objects.count(8, 16384);
  if (!index(result.top, count, true))
    throw std::runtime_error("TJS2100: invalid top-level object");
  result.objects.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    objects.tag("TJS2", 4);
    auto record = objects.sub(objects.u32());
    TjsCodeObject object;
    for (auto &field : object.header)
      field = record.i32();
    const auto &h = object.header;
    if (!index(h[0], count, true) || !index(h[1], result.strings.size(), true) ||
        h[2] < 0 || h[2] > 7 ||
        !index(h[9], count, true) || !index(h[10], count, true) ||
        !index(h[11], count, true))
      throw std::runtime_error("TJS2100: invalid object metadata");
    record.skip(record.count(8) * 8); // debug source position pairs
    const auto words = record.count(2);
    object.code.reserve(words);
    for (std::size_t j = 0; j < words; ++j)
      object.code.push_back(record.i16());
    record.padding(words * 2);
    const auto constants = record.count(4, 32768);
    object.constants.reserve(constants);
    for (std::size_t j = 0; j < constants; ++j) {
      TjsConstantRef c{record.i16(), record.i16()};
      bool valid = false;
      switch (c.type) {
      case 0: valid = c.index == 0; break;
      case 1: valid = c.index == 0; break;
      case 2: case 10: valid = index(c.index, count); break;
      case 3: valid = index(c.index, result.strings.size()); break;
      case 4: valid = index(c.index, result.octets.size()); break;
      case 5: valid = index(c.index, result.reals.size()); break;
      case 6: case 7: case 8: case 9:
        valid = index(c.index, result.integers[c.type - 6].size()); break;
      default: break;
      }
      if (!valid)
        throw std::runtime_error("TJS2100: invalid constant reference");
      object.constants.push_back(c);
    }
    record.skip(record.count(4) * 4); // superclass getter entry points
    const auto properties = record.count(8);
    object.properties.reserve(properties);
    for (std::size_t j = 0; j < properties; ++j) {
      const auto name = record.i32(), target = record.i32();
      if (!index(name, result.strings.size()) || !index(target, count, true))
        throw std::runtime_error("TJS2100: invalid property reference");
      object.properties.emplace_back(name, target);
    }
    record.done();
    result.objects.push_back(std::move(object));
  }
  objects.done();
  return result;
}
} // namespace Kirikiri
