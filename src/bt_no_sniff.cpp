// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 TSL
//
// Keeps the Bluetooth link out of sniff mode. In sniff the two ends only talk
// every 0.5 s, and the link stayed there for up to 3 s while telemetry queued
// (BENCH_NOTES.md). The stack has no public call for this, so the linker's
// --wrap option (platformio.ini) routes its two "write link policy" commands
// through here and the sniff bit is cleared. Without that bit the controller
// may neither ask for sniff nor accept it from the phone.

#include <stdint.h>

// Bluetooth Core Spec, HCI Write Link Policy Settings: bit 2 allows sniff.
static const uint16_t POLICY_SNIFF = 0x0004;

extern "C" {
uint8_t __real_btsnd_hcic_write_policy_set(uint16_t handle, uint16_t settings);
uint8_t __real_btsnd_hcic_write_def_policy_set(uint16_t settings);

uint8_t __wrap_btsnd_hcic_write_policy_set(uint16_t handle, uint16_t settings) {
  return __real_btsnd_hcic_write_policy_set(handle, settings & ~POLICY_SNIFF);
}

uint8_t __wrap_btsnd_hcic_write_def_policy_set(uint16_t settings) {
  return __real_btsnd_hcic_write_def_policy_set(settings & ~POLICY_SNIFF);
}
}
