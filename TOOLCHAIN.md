# Toolchain

- PlatformIO Core 6.2.0 (installed with pip).
- Platform `platformio/espressif32` 9.0.0, pinned in `platformio.ini`. It brings
  Arduino-ESP32 core 4.x (framework package 4.40000.0) and esptool 5.4.0.
- Board definition: `esp32dev`; it builds and runs on the Thing Plus.
- `BluetoothSerial` is still included in core 4.x, but its API changed from 2.x:
  `begin()` returns a `BTStatus`, events are `onConnect` / `onDisconnect`
  callbacks (std::function), the address comes from `getAddress()`.
- Set `PLATFORMIO_CORE_DIR` to a folder on a local drive (not a network share)
  so compilers, packages and caches stay local.

## Build and flash

```
pio run
```

Auto-reset into the bootloader does not work on the bench PC (see README), so
put the board in download mode by hand (hold BOOT, tap RESET, release BOOT)
and flash with esptool directly:

```
esptool --chip esp32 --port COMx --baud 921600 --before no-reset --after hard-reset write-flash -z \
  0x1000 .pio/build/relay/bootloader.bin 0x8000 .pio/build/relay/partitions.bin \
  0xe000 <framework>/tools/partitions/boot_app0.bin 0x10000 .pio/build/relay/firmware.bin
```
