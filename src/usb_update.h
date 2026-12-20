// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 TSL
//
// Firmware update over the USB serial port, so the relay can be reflashed
// without the BOOT/RESET buttons. See tools/usb_flash.py for the PC side.
//
// The USB port is the control and log port; relayed data never passes
// through it, so this never touches the byte-transparent relay path.
//
// Protocol (lines end in '\n'):
//   PC:    RELAY-UPDATE <size> <md5 hex> <baud>
//   relay: UPDATE READY <target partition label>   (or UPDATE ERR <why>)
//   both switch to <baud>
//   PC sends the image in 4096-byte chunks (the last one shorter);
//   relay answers each with OK <bytes so far>
//   relay: UPDATE DONE <md5>   (or UPDATE ERR <why> at <bytes>)
//   relay reboots into the new image on success; on failure it keeps
//   running the old one and the boot slot is unchanged.
#pragma once

// RX buffer to set before Serial.begin(); must hold one chunk.
#define USB_UPDATE_RX_BUFFER 8192

// Call from loop(): reads control lines from the USB serial port.
void usbControlPoll();
