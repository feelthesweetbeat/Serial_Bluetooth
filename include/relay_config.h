// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 TSL
//
// Compile-time settings for the relay. One place for name, baud and pins.
#pragma once

// Name the relay advertises over Bluetooth Classic.
#define RELAY_BT_NAME "tslMotorsport_BT_Dash"

// USB serial port: status and log text only, never relayed data.
#define RELAY_USB_BAUD 115200
