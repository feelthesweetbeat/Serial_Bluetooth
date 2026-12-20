# Serial-to-Bluetooth relay

Generic ESP32 firmware that relays a hardware serial port to a Bluetooth
Classic (SPP) serial link and back, byte for byte. See `.claude/PLAN.md`.

The board is called **the relay**. Bluetooth name: `tslMotorsport_BT_Dash`
(set in `include/relay_config.h`).

## Flashing

`pio run -t upload` flashes over the USB serial port with no buttons; see
`TOOLCHAIN.md`.

## Licence

GPL-3.0-or-later; see `LICENSE`.

## Bench notes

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

### Phase 2: pairing and Bluetooth echo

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
