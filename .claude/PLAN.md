# Plan: generic serial-to-Bluetooth relay on an ESP32

Written 2026-12-20, from the discussion in the `tsl_daq_claude` project. Nothing
here is built yet; every step says how to know it worked.

## Goal

A small, generic firmware for an ESP32 that relays a hardware serial port to a
Bluetooth serial link and back, so a phone (or any Bluetooth serial client) can
talk to a serial device. It knows nothing about any particular device or
protocol: it moves bytes.

The first user is the telemetry car in `tsl_daq_claude`, which already copies its
live frames to a spare serial port (Due `Serial3`, D14 TX / D15 RX, 115200). That
project stays untouched. This repo is developed on its own, and the car comes in
only at the end (phase 5).

## Hardware in hand

- **SparkFun Thing Plus ESP32 WROOM, USB-C** (`WRL-20168`). Original ESP32, so it
  has **Bluetooth Classic (SPP)** as well as BLE and WiFi. 3.3 V logic. USB-C,
  LiPo charger, Qwiic connector.
- The `tsl_daq_claude` notes name **GPIO16 (RX) and GPIO17 (TX)** as the serial
  pins to use. **Check against the board's silkscreen and SparkFun's pinout
  before wiring**; those notes were written from the Due side and were never
  checked against the board.
- A jumper wire, for the loopback test (TX to RX on the same board).
- An Android phone. Bluetooth Classic SPP works on Android only. iOS has no SPP;
  an iPhone or iPad needs a BLE version, which is a separate piece of work
  (see "Later").

## Decisions so far

- **Generic and isolated.** No Due code, no frame format, no knowledge of the
  car in this repo. The relay is configured by baud, pins and Bluetooth name.
- **Plain C++, not `.ino`.** `src/main.cpp` with `setup()` and `loop()`, using the
  Arduino-ESP32 core (for `BluetoothSerial`).
- **Toolchain: PlatformIO command line**, pinned in `platformio.ini`
  (platform, framework and library versions all fixed, as in the car project).
  Its core and tool directory is set to a **local drive**, not the NAS. The
  source lives on the NAS (this repo); compilers and build output do not,
  because builds on a network share are slow.
- **Byte-transparent.** No line buffering, no text assumptions, no `readline`.
  The car's telemetry is binary frames mixed with text, and anything that waits
  for a newline would corrupt it. Bytes in are bytes out, in order.
- **Own GitHub repo**, separate from the car project.

## Phases

### 0. See what the board does out of the box

Plug in the USB cable. Do not assume it has any relay firmware: a stock board
normally has a demo program or nothing, and what yours ships with is unverified.

1. A new COM port should appear in Device Manager. If none does, try another
   cable (charge-only cables are common).
2. Open that port at **115200** and listen for boot text. (Never open any port
   at 1200 baud: on some boards that is the signal to enter the bootloader.)
3. Scan for Bluetooth devices on the phone. Expect nothing new.

**Done when:** the COM port number, the USB chip name, and the boot output (if
any) are written down in `README.md` under a "bench notes" heading.

### 1. Toolchain

1. Create `platformio.ini` for the Thing Plus (board definition
   `sparkfun_esp32_thing_plus` if the pinned platform has it; otherwise
   `esp32dev`; pick whichever builds and note why).
2. Pin the platform and framework versions. Set the PlatformIO core directory to
   a local folder via `PLATFORMIO_CORE_DIR`, and record the folder and the
   versions in a `TOOLCHAIN.md`.
3. Build an empty program and flash it over USB.

**Done when:** a program that prints a line on the USB serial port every second
builds, flashes and prints. Check the flash by the printed text, not by the
flasher's own "success" message.

### 2. Pairing test (the "does Bluetooth work out of the box" question)

A tiny program, about ten lines: start `BluetoothSerial` under a visible name
(for example `SerialRelay`), echo every byte received from Bluetooth back to
Bluetooth, and print connect/disconnect events on the USB port.

**Done when:** the phone sees the device, pairs, a Bluetooth serial terminal app
connects, and what is typed comes back. Record the pairing behaviour: PIN or
no PIN, how long a connect takes, and whether it reconnects after the phone
leaves range.

### 3. Loopback relay (jumper between TX and RX)

Add the hardware serial port at 115200 on GPIO16/17. Relay both ways:

```
phone -> Bluetooth -> ESP32 -> serial TX -> [jumper] -> serial RX -> ESP32 -> Bluetooth -> phone
```

Log relayed byte counts on the USB port, so the bridge can be seen working
without a phone.

**Done when:**
- Text typed on the phone comes back, through the jumper.
- A **binary** test passes: send all 256 byte values (including `0x00`,
  `0x0A`, `0x0D`, `0xA5`, `0x5A`), repeated to a few thousand bytes, and get
  the identical bytes back, in order, with none lost or altered.
- With the jumper removed, nothing echoes (proves the path really goes through
  the serial port and not around it).

### 4. Make it generic and solid

1. Baud rate, pins and Bluetooth device name as compile-time settings in one
   header; later perhaps changeable at run time over the USB port.
2. **Throughput:** measure the sustained rate in each direction at 115200 and
   find where it first drops bytes. The car's stream is about 500 B/s at 10 Hz
   (up to about 2.6 kB/s at 40 Hz with every channel), so this should have wide
   margin; the point is to know the number, not to guess it.
3. **Backpressure and loss** (decided 2026-12-20, for the real-time dashboard):
   - Car to phone: latest wins. Small bounded buffer, drop the oldest, never
     block the serial side; the phone discards frames failing CRC-16.
   - Phone to car: never drop. Bluetooth flow control holds the phone back
     when the relay's buffer is nearly full.
   - Both need direct `esp_spp` calls instead of `BluetoothSerial` (callback
     mode cannot pause incoming data; its 32-packet send queue is hidden).
     See README "Intended policy".
   Count and report dropped bytes.
4. **Connection handling:** survive the phone disconnecting and reconnecting
   without a reboot; keep the serial side running while nobody is connected.
5. A line-based status on the USB port (connected, bytes each way, drops), kept
   separate from the relayed data, which must never be mixed with log text.

**Done when:** a soak test (an hour or more, repeated connects and disconnects,
continuous traffic) loses and reorders no bytes and needs no reset.

### 5. Connect it to a real device (the telemetry car)

Only now touch the car, and only wiring, not its firmware.

1. Wire the ESP32 to the Due's spare serial port: **Due TX3 (D14) to ESP32 RX,
   Due RX3 (D15) to ESP32 TX, and a common ground.** Both sides are 3.3 V.
   Power the ESP32 from its own USB or battery, not from the Due, until the
   current draw is known.
2. Baud rate 115200, matching the car's `TLM_MIRROR3_BAUD`.
3. From the phone, send `SCHEMA` (a line ending in a newline); the car replies
   with its channel list. Then watch live frames arrive.

The car's frame format is documented in `telemetry-framing.md` in
`tsl_daq_claude`. A phone app that decodes it is a separate project and out of
scope here.

**Done when:** the phone receives the schema and a stream of frames whose
checksums validate (the car's frames end in a CRC-16 that a receiver can check).

## Later, not planned yet

- **iPhone / iPad:** a BLE version (a notify characteristic for car-to-phone and a
  write characteristic for phone-to-car). Bluetooth Classic is not available on
  iOS. Expect different throughput limits and a small packet size (MTU) to
  work around.
- **Optional WiFi path** (the same relay over a TCP socket), if Bluetooth range
  or reliability disappoints.
- **Power:** battery operation and idle current, if it will ride in the car.

## Open questions

- ~~Licence for this repo.~~ Decided 2026-12-20: GPL-3.0-or-later, same as the
  car project.
- Does the pinned Arduino-ESP32 version still include `BluetoothSerial`, and
  does it still build for this board? Check when pinning in phase 1; some
  versions have changed Bluetooth configuration.
- Pairing: is a fixed PIN wanted, or is open pairing acceptable? A race car in a
  paddock with many phones around argues for a PIN.
- Is GPIO16/17 free and unconflicted on this board? (Phase 0 and 3 settle it.)

## Rules for this repo

- Never put a private path, account name or the NAS name in anything committed.
- New source files get a licence header once the licence is chosen.
- Keep the relay byte-transparent: any change that adds line or text handling
  to the relayed path is a bug.
- Record measured numbers (throughput, range, reconnect time) in the README
  when measured, with the date and conditions; no estimates presented as
  measurements.
