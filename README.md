# tslMotorsport_BT_Dash: serial-to-Bluetooth relay

Firmware for an ESP32 (**the relay**) that links a hardware serial port to a
Bluetooth Classic serial (SPP) connection. Its job is a **real-time
dashboard**: the telemetry car streams live frames out of a spare serial
port, the relay forwards them to a phone, and the phone sends occasional
commands back to the car.

The relay knows nothing about the car's frame format. It moves bytes in
order and never adds, changes or interprets them. Any line or text handling
in the relayed path is a bug.

## Hardware

- **SparkFun Thing Plus ESP32 WROOM, USB-C (WRL-20168).** Original ESP32 with
  Bluetooth Classic, 16 MB flash, CH340 USB-serial chip, 3.3 V logic.
- **Relayed port:** UART2, 115200 8N1, **RX = GPIO16, TX = GPIO17**.
- **Car wiring (phase 5):** Due TX3 (D14) to relay GPIO16, Due RX3 (D15) to
  relay GPIO17, common ground. Both sides are 3.3 V. Power the relay from
  its own USB or battery, not from the Due.
- **Client:** anything with Bluetooth SPP: an Android phone or a Windows PC.
  iOS has no SPP; an iPhone needs a future BLE version.

## Files

| Path | What it is |
|---|---|
| `src/main.cpp` | The relay: Bluetooth and UART pumps, status line |
| `src/usb_update.cpp`, `.h` | Firmware updater on the USB port |
| `include/relay_config.h` | Bluetooth name, baud, pins, buffer sizes |
| `tools/usb_flash.py` | PC side of the updater |
| `platformio.ini` | Pinned toolchain, 16 MB partition table |
| `TOOLCHAIN.md` | Versions, build and flash details |
| `BENCH_NOTES.md` | Measurements with dates and conditions |

## Use

1. Power the relay. It advertises as `tslMotorsport_BT_Dash`. No fixed PIN
   is set in the firmware yet (open question, see `.claude/PLAN.md`).
2. Pair from the phone or PC. On Windows, open the outgoing "Standard Serial
   over Bluetooth link" COM port that pairing creates; on Android, use a
   Bluetooth serial terminal or the dashboard app.
3. Bytes sent from the client go out of GPIO17; bytes arriving on GPIO16 go
   to the client.

## Data paths as built now

**Phone to car.** Bluetooth data is copied, by the `onData` callback, into a
16 KB buffer. `loop()` moves it to the UART only as fast as the UART can take
it (115200 baud is about 11.5 kB/s). If the phone sends faster than that long
enough to fill 16 KB, the newest bytes are dropped and counted
(`dropped bt`). Commands are small, so this needs a sustained flood, but
nothing yet *guarantees* a command is never lost.

**Car to phone.** `loop()` reads the UART (4 KB receive buffer) and hands
blocks of up to 512 bytes to `BluetoothSerial`, which queues up to 32
packets. With no client connected the bytes are read and thrown away
(`uart no-client`), so a new connection starts with live data, not a
backlog. If the link is slower than the car (weak signal), the queue fills;
`write()` then waits up to 1 s and refuses the block (`dropped bt-tx`), and
meanwhile the UART buffer can overflow (`uart overflows`). The queued packets
are the *oldest* data, which is the opposite of what a dashboard wants.

## Intended policy for the dashboard (phase 4)

**Car to phone: the latest data wins.** When the link cannot keep up,
discard the oldest bytes and send the newest, through a small bounded
buffer so delay stays low. A dashboard should show the car now, not the car
two seconds ago. Dropping bytes cuts frames; the phone's decoder must resync
and discard any frame whose CRC-16 fails (the car's frames carry one), so a
damaged frame is never displayed. The relay stays protocol-agnostic.

**Phone to car: never drop a command.** When the relay's buffer is nearly
full it must stop accepting data, so the phone's Bluetooth stack holds the
rest until there is room (Bluetooth flow control), instead of the relay
throwing bytes away.

**Why not yet.** Both need control below `BluetoothSerial`. It runs ESP-IDF
SPP in callback mode, which has no way to pause the incoming stream, and it
hides its 32-packet send queue, so the relay cannot see stale data waiting
there. Phase 4 replaces it with direct `esp_spp` calls: send only when the
link reports it is uncongested (`ESP_SPP_CONG_EVT` / `ESP_SPP_WRITE_EVT`),
which lets the relay keep its own latest-wins buffer, and find a working
flow-control path for incoming data (for example SPP's VFS mode). Until then,
commands are safe as long as the phone sends less than about 11 kB/s
sustained, with bursts up to 16 KB.

## USB status port

USB serial at 115200 carries status only, never relayed data. Once a second:

```
relay: up 34s, connected, bt->uart 89308, uart->bt 89308, dropped bt 0,
dropped bt-tx 0, uart overflows 0, uart no-client 0
```

(printed on one line). Counts are bytes, except `uart overflows` (events).
Connects and disconnects are logged as they happen. The same port accepts
the firmware updater's command.

## Flashing

```
pio run -t upload
```

No buttons: this runs `tools/usb_flash.py`, which streams the image over USB
serial to the updater in the running firmware. The relay writes it to its
spare app slot, checks the MD5 and reboots into it; the script confirms the
relay reports running from the new slot. A failed transfer leaves the old
image running. Changing the bootloader or partition table, or recovering a
build without the updater, needs the BOOT/RESET buttons (see
`TOOLCHAIN.md`; this board's DTR line does not reach its auto-reset circuit).

## Status

| Phase | State |
|---|---|
| 0 Out of the box | Done |
| 1 Toolchain | Done |
| 2 Pairing and echo | Done; PIN behaviour and range reconnect not recorded |
| 3 Loopback | Done |
| 4 Generic and solid | 1-hour soak passed; to do: throughput, latest-wins, flow control |
| 5 The car | Bench test done: live frames 100/100 CRCs valid, `SCHEMA` reply complete |

## Licence

GPL-3.0-or-later; see `LICENSE`.
