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

Still to do: the same test with the jumper removed (nothing may come back).
