# Serial-to-Bluetooth relay

Generic ESP32 firmware that relays a hardware serial port to a Bluetooth
Classic (SPP) serial link and back, byte for byte. See `.claude/PLAN.md`.

The board is called **the relay**. Bluetooth name: `tslMotorsport_BT_Dash`
(set in `include/relay_config.h`).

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
- **Auto-reset into the bootloader did not work** from esptool on this PC
  (it reports "Wrong boot mode detected (0x13)"). Manual entry works: hold
  BOOT, tap RESET, release BOOT, then flash with `--before no-reset`. A reset
  by RTS alone (normal boot) does work.
- **Bluetooth address:** E0:8C:FE:A4:AB:62.
