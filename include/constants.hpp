#pragma once

#include <cstddef>
#include <cstdint>

static constexpr std::uint32_t G920_VENDOR_ID = 0x046D;
static constexpr std::uint32_t G920_PRODUCT_ID = 0xC262;
static constexpr std::uint32_t G920_DEVICE_ID = 0xC262046D;

static constexpr std::uint32_t G920_HIDPP_USAGE_PAGE = 0xFF43;
static constexpr std::uint32_t G920_HIDPP_LONG_USAGE = 0x0602;
static constexpr std::uint16_t G920_FFB_FEATURE_ID = 0x8123;

static constexpr std::uint8_t HIDPP_REPORT_LONG = 0x11;
static constexpr std::uint8_t HIDPP_REPORT_VERY_LONG = 0x12;
static constexpr std::size_t HIDPP_LONG_SIZE = 20;
static constexpr std::size_t HIDPP_VERY_LONG_SIZE = 64;

static constexpr int DEFAULT_GAME_GAIN_PERCENT = 50;
static constexpr int SAFE_TEST_MAGNITUDE = 500;
static constexpr int SAFE_TEST_DURATION_MS = 2000;
static constexpr std::uint16_t FORCE_WATCHDOG_DURATION_MS = 400;

#ifndef CROSS920_VERSION
#define CROSS920_VERSION "0.1.0"
#endif
static constexpr const char* VERSION = CROSS920_VERSION;
