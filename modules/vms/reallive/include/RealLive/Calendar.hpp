// Copyright 2026 Kotonoha contributors. SPDX-License-Identifier: MIT
#pragma once
#include <array>
#include <chrono>
#include <ctime>
#include <stdexcept>

namespace RealLive {
using CalendarFields = std::array<int, 8>;

// RealLive date/time outputs: Sunday=0; the month is one-based.
inline CalendarFields calendarFields(const std::tm &local, int milliseconds) {
  return {local.tm_year + 1900, local.tm_mon + 1, local.tm_mday,
          local.tm_wday, local.tm_hour, local.tm_min, local.tm_sec,
          milliseconds};
}

// All fields are taken from one clock sample, including across midnight.
// Unlike the reference's second-resolution clock, expose actual milliseconds.
inline CalendarFields localCalendarFields(
    std::chrono::system_clock::time_point now = std::chrono::system_clock::now()) {
  const auto second = std::chrono::floor<std::chrono::seconds>(now);
  const auto ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(now - second).count();
  const auto stamp = std::chrono::system_clock::to_time_t(second);
  std::tm local{};
#if defined(_WIN32)
  if (localtime_s(&local, &stamp) != 0)
    throw std::runtime_error("REALLIVE local calendar conversion failed");
#else
  if (!localtime_r(&stamp, &local))
    throw std::runtime_error("REALLIVE local calendar conversion failed");
#endif
  return calendarFields(local, static_cast<int>(ms));
}
} // namespace RealLive
