// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 TSL
//
// BluetoothSerial owns the stack's only GAP and SPP callbacks and does not
// pass on mode changes or congestion. The linker's --wrap option (see
// platformio.ini) routes its two register calls through here, so each event
// is noted and then handed to the library unchanged.

#include "bt_diag.h"

#include <esp_gap_bt_api.h>
#include <esp_spp_api.h>
#include <freertos/queue.h>

#include <atomic>

#define RSSI_EVERY_MS 2000
#define MAX_CLIENTS 4

enum Kind : uint8_t { K_OPEN, K_CLOSE, K_MODE, K_CONG };

struct Event {
  uint32_t ms;
  uint32_t a;       // SPP handle, or the power mode
  uint32_t b;       // congested, close reason, or sniff interval in slots
  uint8_t tail[2];  // last two bytes of the client's address
  Kind kind;
};

struct SppClient {
  uint32_t handle;
  esp_bd_addr_t bda;
  bool used;
};

static QueueHandle_t events;
static std::atomic<uint32_t> eventsLost{0};
static SppClient clients[MAX_CLIENTS];
static portMUX_TYPE clientsMux = portMUX_INITIALIZER_UNLOCKED;
static std::atomic<int> worstRssi{127};

static esp_bt_gap_cb_t libGap = nullptr;
static esp_spp_cb_t libSpp = nullptr;

// Runs on the Bluetooth task: never print or block here.
static void note(Kind kind, const uint8_t *bda, uint32_t a, uint32_t b) {
  Event e = {(uint32_t)millis(), a, b, {0, 0}, kind};
  if (bda) {
    e.tail[0] = bda[4];
    e.tail[1] = bda[5];
  }
  if (!events || xQueueSend(events, &e, 0) != pdTRUE) eventsLost++;
}

static void clientAdd(uint32_t handle, const uint8_t *bda) {
  portENTER_CRITICAL(&clientsMux);
  for (SppClient &c : clients) {
    if (c.used) continue;
    c.handle = handle;
    memcpy(c.bda, bda, sizeof(c.bda));
    c.used = true;
    break;
  }
  portEXIT_CRITICAL(&clientsMux);
}

// Copies the address out; false if the handle is unknown.
static bool clientFind(uint32_t handle, esp_bd_addr_t bda, bool remove) {
  bool found = false;
  portENTER_CRITICAL(&clientsMux);
  for (SppClient &c : clients) {
    if (!c.used || c.handle != handle) continue;
    memcpy(bda, c.bda, sizeof(c.bda));
    if (remove) c.used = false;
    found = true;
    break;
  }
  portEXIT_CRITICAL(&clientsMux);
  return found;
}

static void onGap(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param) {
  if (event == ESP_BT_GAP_MODE_CHG_EVT) {
    note(K_MODE, param->mode_chg.bda, param->mode_chg.mode, param->mode_chg.interval);
  } else if (event == ESP_BT_GAP_READ_RSSI_DELTA_EVT &&
             param->read_rssi_delta.stat == ESP_BT_STATUS_SUCCESS) {
    int d = param->read_rssi_delta.rssi_delta;
    if (d > 0) d = 0;
    if (d < worstRssi.load()) worstRssi = d;
  }
  if (libGap) libGap(event, param);
}

static void onSpp(esp_spp_cb_event_t event, esp_spp_cb_param_t *param) {
  esp_bd_addr_t bda = {0};
  switch (event) {
    case ESP_SPP_SRV_OPEN_EVT:
      if (param->srv_open.status != ESP_SPP_SUCCESS) break;
      clientAdd(param->srv_open.handle, param->srv_open.rem_bda);
      note(K_OPEN, param->srv_open.rem_bda, param->srv_open.handle, 0);
      break;
    case ESP_SPP_CLOSE_EVT:
      clientFind(param->close.handle, bda, true);
      note(K_CLOSE, bda, param->close.handle, param->close.status);
      break;
    case ESP_SPP_CONG_EVT:
      clientFind(param->cong.handle, bda, false);
      note(K_CONG, bda, param->cong.handle, param->cong.cong);
      break;
    default:
      break;
  }
  if (libSpp) libSpp(event, param);
}

extern "C" {
esp_err_t __real_esp_bt_gap_register_callback(esp_bt_gap_cb_t callback);
esp_err_t __real_esp_spp_register_callback(esp_spp_cb_t callback);

esp_err_t __wrap_esp_bt_gap_register_callback(esp_bt_gap_cb_t callback) {
  libGap = callback;
  return __real_esp_bt_gap_register_callback(onGap);
}

esp_err_t __wrap_esp_spp_register_callback(esp_spp_cb_t callback) {
  libSpp = callback;
  return __real_esp_spp_register_callback(onSpp);
}
}

void btDiagBegin() { events = xQueueCreate(64, sizeof(Event)); }

int btDiagClients() {
  int n = 0;
  portENTER_CRITICAL(&clientsMux);
  for (const SppClient &c : clients) n += c.used;
  portEXIT_CRITICAL(&clientsMux);
  return n;
}

int btDiagTakeWorstRssi() { return worstRssi.exchange(127); }

void btDiagPoll() {
  Event e;
  while (events && xQueueReceive(events, &e, 0) == pdTRUE) {
    Serial.printf("diag: %lu ms client %02x%02x ", (unsigned long)e.ms, e.tail[0], e.tail[1]);
    switch (e.kind) {
      case K_OPEN: Serial.println("open"); break;
      case K_CLOSE: Serial.printf("close, status %lu\n", (unsigned long)e.b); break;
      case K_CONG: Serial.println(e.b ? "CONGESTED" : "clear"); break;
      case K_MODE:
        if (e.a == ESP_BT_PM_MD_ACTIVE) Serial.println("mode active");
        else if (e.a == ESP_BT_PM_MD_SNIFF)
          Serial.printf("mode SNIFF, %.1f ms\n", e.b * 0.625);
        else Serial.printf("mode %lu, %.1f ms\n", (unsigned long)e.a, e.b * 0.625);
        break;
    }
  }
  static uint32_t lostSaid = 0;
  uint32_t lost = eventsLost.load();
  if (lost != lostSaid) {
    lostSaid = lost;
    Serial.printf("diag: %lu events lost\n", (unsigned long)lost);
  }

  static uint32_t lastAsk = 0;
  if (millis() - lastAsk < RSSI_EVERY_MS) return;
  lastAsk = millis();
  SppClient now[MAX_CLIENTS];
  portENTER_CRITICAL(&clientsMux);
  memcpy(now, clients, sizeof(now));
  portEXIT_CRITICAL(&clientsMux);
  for (SppClient &c : now) {
    if (c.used) esp_bt_gap_read_rssi_delta(c.bda);
  }
}
