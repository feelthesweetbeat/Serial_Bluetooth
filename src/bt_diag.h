// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 TSL
//
// Timestamped Bluetooth link events on the USB port: low-power mode changes,
// congestion, signal strength. For finding why data reaches the phone late.
#pragma once

#include <Arduino.h>

// Call in setup(), before BluetoothSerial::begin().
void btDiagBegin();
// Call from loop(): prints waiting events and asks for the signal strength.
void btDiagPoll();
// Clients connected now.
int btDiagClients();
// Worst signal since the last call: dB below the ideal range, 0 if in or
// above it, 127 if nothing has been read.
int btDiagTakeWorstRssi();
