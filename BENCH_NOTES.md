# Bench notes

Measured numbers only, with date and conditions.

## Board, out of the box

2026-12-20, SparkFun Thing Plus ESP32 WROOM USB-C (WRL-20168), Windows 10:

- **USB chip:** WCH CH340 (USB VID 1A86, PID 7523). Windows 10 had no driver;
  WCH's CH341SER driver was installed by hand. It then enumerated as a
  "USB-SERIAL CH340" COM port.
- **Cable:** the first USB-C cable was charge-only (no device appeared at all).
- **Stock boot output (115200):** ROM boot lines only, `rst:0x1 (POWERON_RESET),
  boot:0x13 (SPI_FAST_FLASH_BOOT)`, then nothing; the stock program prints
  nothing. No Bluetooth device was looked for before reflashing.
- **Flash:** 16 MB (read back in full before the first flash).
- **Auto-reset into the bootloader does not work** (esptool: "Wrong boot mode
  detected (0x13)"). Tested line by line: RTS drives EN (RTS high holds the
  chip in reset), but DTR has no effect at all, so IO0 can never be pulled
  low from the PC. Timing changes and setting both lines at once made no
  difference. Manual entry works (hold BOOT, tap RESET, release BOOT).
  Workaround: the firmware updates itself over USB serial; see TOOLCHAIN.md.
- **Bluetooth address:** E0:8C:FE:A4:AB:62.

## Phase 2: pairing and Bluetooth echo

2026-12-20, Windows 10 PC with a MediaTek Bluetooth adapter, relay on the
desk about 1 m away. Paired from Windows settings; Windows then made an
outgoing "Standard Serial over Bluetooth link" COM port for the relay.

- Connect (opening the COM port): 0.9 to 1.5 s, three runs.
- Disconnect seen by the relay about 0.1 s after the port closes.
- Echo, Bluetooth to relay and back: text, 4,096 bytes and 32,768 bytes of
  all 256 byte values, all identical, 0 dropped. 32,768 bytes made the round
  trip in 0.86 s.
- First attempt lost bytes: `BluetoothSerial`'s built-in RX queue is only
  512 bytes and drops silently when full. The firmware now takes incoming
  data through `onData` into its own 16 KB buffer and counts drops.
- Not yet recorded: whether pairing asked for a PIN; reconnect after leaving
  range.

## Phase 3: loopback through a jumper (GPIO17 to GPIO16)

2026-12-20, same PC and placement, UART2 at 115200 8N1.

| Test | Result |
|---|---|
| Text | identical |
| 4,096 bytes, all 256 values, sent at once | identical, 10.1 kB/s |
| 65,536 bytes paced at 10 kB/s | identical, 9.8 kB/s, 0 dropped, 0 UART overflows |
| 32,768 bytes unpaced | 19,650 returned; `dropped bt 13118`, exactly the missing bytes |

The unpaced burst arrives over Bluetooth about three times faster than the
UART sends (115200 baud is about 11.5 kB/s), so the 16 KB buffer filled and
the newest bytes were dropped and counted. Order was kept: the first
difference was at byte 18,378, where the buffer filled.

Jumper removed, same conditions: 4,121 bytes (text plus all 256 values x16)
sent over Bluetooth, 0 bytes came back in 4 s. Counters: `bt->uart 4121`,
`uart->bt 0`, nothing dropped. The echo really goes through the wire, and the
unconnected RX pin picked up no noise.

## Phase 5: the telemetry car, receive only

2026-12-20. Car's spare serial port wired to GPIO16/17, 115200. Windows PC as
the client, relay and car on the bench. Listened only; nothing was sent to
the car.

- 10 s capture: 3,618 bytes (362 B/s), 100 frames, 0 bytes outside frames.
- **CRC: 100/100 frames valid.** Frame layout and CRC were inferred from the
  bytes (check against the car's `telemetry-framing.md`): `a5 5a`, a length
  byte n, n bytes, then a CRC-16/CCITT-FALSE (poly 0x1021, init 0xFFFF) over
  the length byte and the n bytes, stored little-endian.
- Frame types (byte 3): `0x30` x90 (n = 23 to 27), `0x32` x10 (n = 79).
- A little-endian u32 at byte 8 steps by exactly 100 ms on all 99 intervals:
  10 Hz, no frame lost.
- Relay counters: no drops, no UART overflows. While no client was connected
  the relay discarded the stream as designed (`uart no-client`).

**Command path, same day:** sent `SCHEMA\n` over Bluetooth. The relay's
`bt->uart` counter rose by exactly 7. Within 5 s the car replied with a
complete schema, `!SCHEMA,47`, 47 `!CH` lines, `!RADIOMASK`, `!ENDSCHEMA`
(1,532 bytes of text), mixed in with the binary frames. 61 frames in the 6 s
capture, all CRCs valid, so the text and frames passed through together
without corrupting each other. No drops, no overflows.

## Phase 4: one-hour soak with the car

2026-12-20, 15:03 to 16:03. Car streaming at 10 Hz into the relay, Windows PC
as client about 1 m away. 21 sessions: connect, hold 30 to 300 s, send
`SCHEMA` once, disconnect for 5 to 30 s.

**Relay: passed.**

- No reset: uptime ran 5,349 s to 8,954 s without a break, no startup banner.
- 21 connects, 0 failures; connect time 0.43 / 1.18 / 3.24 s (min / avg / max).
- `dropped bt`, `dropped bt-tx`, `uart overflows`: 0 throughout.
- No reordering: frame timestamps never went backwards.
- Bytes: relay sent 1,211,488 over Bluetooth while connected; PC received
  1,211,376. The 112-byte difference is about 5 bytes per disconnect, in
  flight when the port closed.
- `SCHEMA` reached the car in all 21 sessions; all 47 channel lines came back
  each time.

**Car: frames missing at the source.** 32,609 frames received against about
32,762 expected (10 Hz x 3,276 s connected): 149 missing (0.45%). Not lost
by the relay: what the relay read from its UART reached the PC, the UART
never overflowed, and the gaps are whole frames, not CRC failures.

- 21 gaps, one per session, within 2.5 s of `SCHEMA`: the car skips a frame
  while sending its 1.5 KB reply.
- Most of the other 128 come once a minute (15:05:13, 15:06:13, 15:07:13
  ...), also about 60 s apart in the car's own timestamps, and the frame
  phase shifts after each. Likely a once-a-minute task in the car blocking
  its 10 Hz loop for 100 to 900 ms. Worth a look in the car project.

**Unexplained:**

- One CRC failure and 73 bytes outside frames, about 2 s into the first
  session only.
- 2 of 21 `SCHEMA` replies failed the test's completeness check although all
  47 channel lines arrived; the check was probably too strict (the lines
  were not logged).

## Late data on the phone: sniff mode

2026-12-24, one Android phone running the dash app (0.7), car on the bench,
10 Hz stream.

**Symptom:** the app went blank for 1 to 2 s about every 90 s. The link stayed
up and the next frame was the very next one the car had sent, so the data was
late, not lost.

**Cause:** the link kept entering Bluetooth sniff mode with a 498.8 ms
interval, about every 5 s. It usually left within 0.3 s, but 10 times in 10
minutes it stayed 2.5 to 3 s while data queued. The app's blank times match
the relay's stuck sends. Which end asked for sniff was not established.

**Fix:** `src/bt_no_sniff.cpp` clears the sniff bit in the link policy, so the
relay neither asks for sniff nor accepts it. Turning off the ESP32's modem
sleep alone did not help; it is left off.

| | Modem sleep off only | Also no sniff |
|---|---|---|
| Time connected | 11 min | 28 min |
| Sniff entries | 123 (first 10 min) | 0 |
| Longest congestion | 675 ms | 97 ms |
| Status lines with `bt write` of 100 ms or more | 13 | 0 |
| Dropped bytes | 0 | 0 |
| App blank for over 1 s | 4 | 0 |

Not tested: two phones at once, or a moving car.

`src/bt_diag.cpp` prints `diag:` lines (mode changes, congestion, open and
close), and the status line gained `clients`, `rssi` (dB below the ideal range,
127 = no reading), `uart gap` and `bt write` (worst in that second).
