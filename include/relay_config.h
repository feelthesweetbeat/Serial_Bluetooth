// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 TSL
//
// Compile-time settings for the relay. One place for name, baud and pins.
#pragma once

// Name the relay advertises over Bluetooth Classic.
#define RELAY_BT_NAME "tslMotorsport_BT_Dash"

// USB serial port: status and log text only, never relayed data.
#define RELAY_USB_BAUD 115200

// Buffer for bytes received over Bluetooth, waiting for the serial port.
#define RELAY_BT_RX_BUFFER 16384

// The relayed hardware serial port (UART2). Pins checked against the board.
#define RELAY_UART_BAUD 115200
#define RELAY_UART_RX_PIN 16
#define RELAY_UART_TX_PIN 17
#define RELAY_UART_RX_BUFFER 4096
#define RELAY_UART_TX_BUFFER 1024
