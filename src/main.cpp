// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 TSL
//
// Serial-to-Bluetooth relay: bytes from Bluetooth Classic SPP go out of the
// hardware serial port, bytes from the serial port go out over Bluetooth.
// Byte-transparent: no line handling, no text assumptions, order preserved.
// Status and counters go to the USB serial port once a second, never mixed
// with relayed data.

#include <Arduino.h>
#include <BluetoothSerial.h>
#include <esp_bt.h>
#include <esp_ota_ops.h>
#include <freertos/stream_buffer.h>

#include <atomic>

#include "bt_diag.h"
#include "relay_config.h"
#include "usb_update.h"

static BluetoothSerial bt;
static HardwareSerial &uart = Serial2;

// Set from the Bluetooth task, read in loop(); loop() does the printing.
static volatile bool sawConnect = false;
static volatile bool sawDisconnect = false;

// Worst case since the last status line, for telling where a delay arose.
static uint32_t uartGapMax = 0;   // ms with nothing from the serial port
static uint32_t btWriteMax = 0;   // ms stuck handing a block to Bluetooth

// Bytes from Bluetooth, waiting for the serial port. Filled by the Bluetooth
// task (onData), drained by loop(). BluetoothSerial's own RX queue is only
// 512 bytes and drops silently when full; this one is larger and counts
// what it cannot take.
static StreamBufferHandle_t btRx;

// Counters (bytes, except uartRxErrors). The atomic ones are written on
// other tasks (Bluetooth, UART event).
static std::atomic<uint32_t> btRxDropped{0};  // Bluetooth in, buffer full
static std::atomic<uint32_t> uartRxErrors{0}; // serial in, UART overflow events
static uint32_t btToUart = 0;              // written to the serial port
static uint32_t uartToBt = 0;              // sent over Bluetooth
static uint32_t uartNoClient = 0;          // serial in, discarded: no client
static uint32_t btTxDropped = 0;           // serial in, Bluetooth queue full

void setup() {
  Serial.setRxBufferSize(USB_UPDATE_RX_BUFFER);
  Serial.begin(RELAY_USB_BAUD);
  delay(200);
  Serial.println();
  Serial.println("relay: serial <-> Bluetooth relay");
  // tools/usb_flash.py waits for this line to confirm the new image booted.
  Serial.printf("relay: running from %s\n", esp_ota_get_running_partition()->label);

  uart.setRxBufferSize(RELAY_UART_RX_BUFFER);
  uart.setTxBufferSize(RELAY_UART_TX_BUFFER);
  uart.begin(RELAY_UART_BAUD, SERIAL_8N1, RELAY_UART_RX_PIN, RELAY_UART_TX_PIN);
  uart.onReceiveError([](hardwareSerial_error_t e) {
    if (e == UART_BUFFER_FULL_ERROR || e == UART_FIFO_OVF_ERROR) uartRxErrors++;
  });
  Serial.printf("relay: serial %d baud, RX GPIO%d, TX GPIO%d\n", RELAY_UART_BAUD,
                RELAY_UART_RX_PIN, RELAY_UART_TX_PIN);

  btRx = xStreamBufferCreate(RELAY_BT_RX_BUFFER, 1);
  bt.onConnect([](const BTAddress &) { sawConnect = true; });
  bt.onDisconnect([](const BTAddress &) { sawDisconnect = true; });
  // Runs on the Bluetooth task: never block or write to Bluetooth here.
  bt.onData([](const uint8_t *data, size_t len) {
    size_t put = xStreamBufferSend(btRx, data, len, 0);
    if (put < len) btRxDropped += len - put;
  });

  btDiagBegin();
  BTStatus st = bt.begin(RELAY_BT_NAME);
  if (!st) {
    Serial.printf("relay: Bluetooth start FAILED: %s\n", st.toString());
  } else {
    Serial.printf("relay: Bluetooth up as \"%s\", address %s\n", RELAY_BT_NAME,
                  bt.getAddress().toString(true).c_str());
    // The radio otherwise sleeps between transfers. The relay is never on a
    // battery, and late data blanks the driver's display.
    esp_err_t err = esp_bt_sleep_disable();
    Serial.printf("relay: Bluetooth modem sleep off: %s\n", esp_err_to_name(err));
  }
}

// Bluetooth -> serial: move only what the UART can take without blocking;
// the rest waits in btRx.
static void pumpBtToUart() {
  uint8_t buf[512];
  int room = uart.availableForWrite();
  if (room <= 0) return;
  if (room > (int)sizeof(buf)) room = sizeof(buf);
  size_t n = xStreamBufferReceive(btRx, buf, room, 0);
  if (n > 0) btToUart += uart.write(buf, n);
}

// Serial -> Bluetooth. With no client the bytes are read and discarded, so
// the serial side keeps running and never backs up.
static void pumpUartToBt() {
  uint8_t buf[512];
  int n = uart.available();
  static uint32_t lastByte = 0;
  if (lastByte && millis() - lastByte > uartGapMax) uartGapMax = millis() - lastByte;
  if (n <= 0) return;
  lastByte = millis();
  if (n > (int)sizeof(buf)) n = sizeof(buf);
  n = uart.read(buf, n);
  if (bt.hasClient()) {
    // BluetoothSerial queues up to 32 packets; when full it waits up to 1 s,
    // then refuses the block (returns 0).
    uint32_t t0 = millis();
    size_t sent = bt.write(buf, n);
    if (millis() - t0 > btWriteMax) btWriteMax = millis() - t0;
    uartToBt += sent;
    if (sent < (size_t)n) btTxDropped += n - sent;
  } else {
    uartNoClient += n;
  }
}

void loop() {
  usbControlPoll();
  pumpBtToUart();
  pumpUartToBt();
  btDiagPoll();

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
    Serial.printf(
        "relay: up %lus, %s, bt->uart %lu, uart->bt %lu, dropped bt %lu, "
        "dropped bt-tx %lu, uart overflows %lu, uart no-client %lu, "
        "clients %d, rssi %d, uart gap %lu ms, bt write %lu ms\n",
        (unsigned long)(millis() / 1000), bt.hasClient() ? "connected" : "idle",
        (unsigned long)btToUart, (unsigned long)uartToBt,
        (unsigned long)btRxDropped.load(), (unsigned long)btTxDropped,
        (unsigned long)uartRxErrors.load(), (unsigned long)uartNoClient,
        btDiagClients(), btDiagTakeWorstRssi(), (unsigned long)uartGapMax,
        (unsigned long)btWriteMax);
    uartGapMax = 0;
    btWriteMax = 0;
  }
}
