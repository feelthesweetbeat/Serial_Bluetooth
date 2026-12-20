# Toolchain

- PlatformIO Core 6.2.0 (installed with pip).
- Platform `platformio/espressif32` 9.0.0, pinned in `platformio.ini`. It brings
  Arduino-ESP32 core 4.x (framework package 4.40000.0) and esptool 5.4.0.
- Board definition: `esp32dev`, with 16 MB flash and the core's
  `default_16MB.csv` partition table (two 6.25 MB app slots, `app0` and `app1`).
- `BluetoothSerial` is still included in core 4.x, but its API changed from 2.x:
  `begin()` returns a `BTStatus`, events are `onConnect` / `onDisconnect`
  callbacks (std::function), the address comes from `getAddress()`.
- Set `PLATFORMIO_CORE_DIR` to a folder on a local drive (not a network share)
  so compilers, packages and caches stay local.

## Build and flash (normal case: no buttons)

```
pio run -t upload
```

This runs `tools/usb_flash.py`, which sends the app image over the USB serial
port to the updater built into the running firmware (`src/usb_update.cpp`).
The relay writes it to the other app slot, checks its MD5, reboots into it, and
the script waits until the relay reports running from that slot. The script
finds the relay by the CH340's USB ID (1A86:7523); pass `--port COMx` to name
it. An interrupted or failed update leaves the old image running.

Measured 2026-12-20: 1.15 MB image in about 20 s at 921600 baud, both
app0 to app1 and app1 to app0.

## Full flash in download mode (buttons)

Needed when the running firmware has no updater, or when the bootloader or
partition table changes. esptool cannot enter download mode by itself on this
board: DTR has no effect on the auto-reset circuit (only RTS, which drives EN,
works; see README). Hold BOOT, tap RESET, release BOOT, then:

```
pio run
esptool --chip esp32 --port COMx --baud 921600 --before no-reset --after hard-reset write-flash -z \
  0x1000 .pio/build/relay/bootloader.bin 0x8000 .pio/build/relay/partitions.bin \
  0xe000 <framework>/tools/partitions/boot_app0.bin 0x10000 .pio/build/relay/firmware.bin
```

Writing `boot_app0.bin` resets the boot choice to `app0`.

Every image must keep the updater (`usbControlPoll()` in `loop()`), or the
next flash needs the buttons again.
