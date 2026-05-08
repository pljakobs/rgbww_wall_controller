#pragma once

#include <cstdint>

// Trigger a gdbstub breakpoint from anywhere (ENABLE_GDB=1 builds only).
// The device halts and waits for GDB to attach over UART.
#ifdef ENABLE_GDB
#define GDB_BREAKPOINT() __asm__ volatile("break 1, 15")
#else
#define GDB_BREAKPOINT() do {} while(0)
#endif

namespace lightinator::policy {

constexpr int kDefaultBrightnessPercent = 80;
constexpr int kDefaultBacklightTimeoutSeconds = 30;
constexpr uint16_t kDefaultTouchStablePressMs = 50;

constexpr int kMinBrightnessPercent = 0;
constexpr int kMaxBrightnessPercent = 100;

constexpr int kNeverBacklightTimeoutSeconds = -1;
constexpr int kMinBacklightTimeoutSeconds = 5;
constexpr int kMaxBacklightTimeoutSeconds = 600;

constexpr uint32_t kNetworkNeighboursDebounceMs = 300;

} // namespace lightinator::policy
