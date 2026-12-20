// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 TSL
//
// Phase 2 pairing test: advertise over Bluetooth Classic SPP, echo every byte
// received from Bluetooth back to Bluetooth, and log connection events and a
// once-a-second heartbeat on the USB serial port.

#include <Arduino.h>
#include <BluetoothSerial.h>

#include "relay_config.h"

static BluetoothSerial bt;
// Set from the Bluetooth task, read in loop(); loop() does the printing.
static volatile bool sawConnect = false;
static volatile bool sawDisconnect = false;
static uint32_t echoed = 0;

void setup() {
  Serial.begin(RELAY_USB_BAUD);
  delay(200);
  Serial.println();
  Serial.println("relay: phase 2 pairing test");

  bt.onConnect([](const BTAddress &) { sawConnect = true; });
  bt.onDisconnect([](const BTAddress &) { sawDisconnect = true; });

  BTStatus st = bt.begin(RELAY_BT_NAME);
  if (!st) {
    Serial.printf("relay: Bluetooth start FAILED: %s\n", st.toString());
  } else {
    Serial.printf("relay: Bluetooth up as \"%s\", address %s\n", RELAY_BT_NAME,
                  bt.getAddress().toString(true).c_str());
  }
}

void loop() {
  uint8_t buf[256];
  int n = bt.available();
  if (n > 0) {
    if (n > (int)sizeof(buf)) n = sizeof(buf);
    n = bt.readBytes(buf, n);
    bt.write(buf, n);
    echoed += n;
  }

  if (sawConnect) {
    sawConnect = false;
    Serial.printf("relay: %lu ms client CONNECTED\n", (unsigned long)millis());
  }
  if (sawDisconnect) {
    sawDisconnect = false;
    Serial.printf("relay: %lu ms client DISCONNECTED\n", (unsigned long)millis());
  }

  static uint32_t lastBeat = 0;
  if (millis() - lastBeat >= 1000) {
    lastBeat = millis();
    Serial.printf("relay: up %lus, %s, echoed %lu bytes\n",
                  (unsigned long)(millis() / 1000),
                  bt.hasClient() ? "connected" : "idle", (unsigned long)echoed);
  }
}
