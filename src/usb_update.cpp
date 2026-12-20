// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 TSL

#include "usb_update.h"

#include <Arduino.h>
#include <Update.h>
#include <esp_ota_ops.h>

#include "relay_config.h"

static const size_t kChunk = 4096;
static const uint32_t kChunkTimeoutMs = 3000;

static bool baudAllowed(uint32_t baud) {
  return baud == 115200 || baud == 230400 || baud == 460800 || baud == 921600;
}

// Read exactly n bytes from USB serial, or give up after timeoutMs of silence.
static bool readExact(uint8_t *dst, size_t n, uint32_t timeoutMs) {
  size_t got = 0;
  uint32_t last = millis();
  while (got < n) {
    int avail = Serial.available();
    if (avail > 0) {
      size_t want = n - got;
      if ((size_t)avail < want) want = avail;
      got += Serial.readBytes(dst + got, want);
      last = millis();
    } else if (millis() - last > timeoutMs) {
      return false;
    } else {
      delay(1);
    }
  }
  return true;
}

static void runUpdate(size_t size, const char *md5, uint32_t baud) {
  const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
  if (!target) {
    Serial.println("UPDATE ERR no update partition");
    return;
  }
  if (size == 0 || size > target->size) {
    Serial.printf("UPDATE ERR size %u does not fit %u\n", (unsigned)size,
                  (unsigned)target->size);
    return;
  }
  if (!baudAllowed(baud)) {
    Serial.printf("UPDATE ERR baud %lu not allowed\n", (unsigned long)baud);
    return;
  }
  if (!Update.begin(size) || !Update.setMD5(md5)) {
    Serial.printf("UPDATE ERR begin: %s\n", Update.errorString());
    Update.abort();
    return;
  }

  Serial.printf("UPDATE READY %s\n", target->label);
  Serial.flush();
  if (baud != RELAY_USB_BAUD) Serial.updateBaudRate(baud);
  delay(50);
  while (Serial.available()) Serial.read();  // drop noise from the switch

  static uint8_t buf[kChunk];
  size_t done = 0;
  const char *err = nullptr;
  while (done < size) {
    size_t n = size - done;
    if (n > kChunk) n = kChunk;
    if (!readExact(buf, n, kChunkTimeoutMs)) {
      err = "timeout";
      break;
    }
    if (Update.write(buf, n) != n) {
      err = Update.errorString();
      break;
    }
    done += n;
    Serial.printf("OK %u\n", (unsigned)done);
  }
  if (!err && !Update.end()) err = Update.errorString();  // checks the MD5
  if (err) {
    Update.abort();
    Serial.printf("UPDATE ERR %s at %u\n", err, (unsigned)done);
  } else {
    Serial.printf("UPDATE DONE %s\n", Update.md5String().c_str());
  }
  Serial.flush();
  if (baud != RELAY_USB_BAUD) {
    delay(20);
    Serial.updateBaudRate(RELAY_USB_BAUD);
  }
  if (!err) {
    delay(100);
    ESP.restart();
  }
}

static void handleLine(const char *line) {
  unsigned size = 0;
  unsigned long baud = 0;
  char md5[33] = {0};
  if (sscanf(line, "RELAY-UPDATE %u %32s %lu", &size, md5, &baud) == 3 &&
      strlen(md5) == 32) {
    runUpdate(size, md5, baud);
  }
}

void usbControlPoll() {
  static char line[96];
  static size_t len = 0;
  static bool overflow = false;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      line[len] = '\0';
      if (!overflow) handleLine(line);
      len = 0;
      overflow = false;
    } else if (len < sizeof(line) - 1) {
      line[len++] = c;
    } else {
      overflow = true;
    }
  }
}
