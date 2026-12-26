<!-- workline
sources: [library.json, library.properties, tools/check_image_size.py]
-->

# Installing from a checkout

### Specific Components Only

```ini
lib_deps = 
    symlink://path/to/DomoticsCore/DomoticsCore-Core
    symlink://path/to/DomoticsCore/DomoticsCore-LED
    symlink://path/to/DomoticsCore/DomoticsCore-Wifi
```

### A Local Checkout

```ini
lib_deps =
    symlink://../DomoticsCore
```

`symlink://` (PlatformIO 6.1.19 or later) compiles the library where it
lives, so an edit in the checkout is seen by the next build. `file://` copies
the whole repository into `.pio/libdeps` and never refreshes the copy. When a
project switches between a registry version and a checkout, delete its `.pio`
once: PlatformIO keeps the package it already holds.

## Firmware size

An ESP32 image must fit its app slot. The default partition table
(`default.csv`) gives two OTA slots of 1,310,720 bytes; an image with the
WebUI comes close to it, and the System `FullStack` example is over it.
PlatformIO's `used N bytes from M bytes` counts the linked sections, not the
larger `firmware.bin` written to the slot, so a build succeeds even when the
image does not fit. Set a table with two large slots:

```ini
[env:esp32dev]
; Two OTA slots of 1,966,080 bytes and a 128 KB filesystem on 4 MB of flash.
; A device already flashed with the default table: read below first.
board_build.partitions = min_spiffs.csv
```

A device already installed with the default table gets the new table only
through a flash over USB:

- Its next over-the-air update leaves the table as it is: the device keeps its
  slots of 1,310,720 bytes and refuses a larger image, even when the check
  below says it fits the new table.
- Its next flash over USB writes the new table: the filesystem moves and
  shrinks to 128 KB, and the files on it are lost. The settings, kept in NVS,
  stay.

In a checkout, `tools/check_image_size.py` reads the built image and the
partition table beside it, and fails when the image is larger than its
smallest app slot, printing both sizes in bytes; when it fits, it prints the
share of the slot used:

```sh
pio run -e esp32dev
python3 tools/check_image_size.py .pio/build/esp32dev
python3 tools/check_image_size.py --min-free 200000 .pio/build/esp32dev
```

`--min-free BYTES` also fails when fewer bytes stay free; `--partitions FILE`
(a `.csv` or `partitions.bin`) or `--slot BYTES` names the slot when the build
holds no `partitions.bin`, as on ESP8266.

### Short of space: `-fno-exceptions`

The Arduino ESP32 core compiles C++ with exceptions on. Turning them off in
your own environment drops their unwinding tables and handlers:

```ini
build_flags = -fno-exceptions
build_unflags = -fexceptions
```

On the System `Standard` example for `esp32dev` (espressif32 7.1.3) the image
falls from 1,163,008 to 1,058,048 bytes: 104,960 bytes saved. DomoticsCore
holds no `try` or `catch` and builds either way, but any `try`/`catch` in your
sketch or in a library you use then stops compiling (`exception handling
disabled, use '-fexceptions' to enable`). The library never sets this flag:
it is yours to choose.
