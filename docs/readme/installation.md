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

### Sizes on espressif32 8.0.0

Arduino core 3 builds larger images than core 2.0.17. `firmware.bin` of the
System `FullStack` example, in bytes, against a slot of 1,966,080:

| Platform | `esp32dev` | `esp32c3` |
|----------|-----------:|----------:|
| espressif32 7.1.3 | 1,443,040 | 1,515,120 |
| espressif32 8.0.0, logs kept | 1,579,792 | 1,718,672 |
| espressif32 8.0.0, without `build_unflags = -DCORE_DEBUG_LEVEL=0` | 1,489,920 | 1,617,328 |

An 8.0.0 image that small means the logs are compiled out: set a level in
the environment's `build_flags` (`-DCORE_DEBUG_LEVEL=3` keeps errors, warnings
and information, as the examples do) and add `-DCORE_DEBUG_LEVEL=0` to its
`build_unflags`. For fewer lines, lower the level: `2` keeps warnings and
errors, `1` errors only; the image shrinks with it.

A framework package for 8.0.0 installed before 2026-11-14 builds larger
images: the registry rebuilt it that day with `-Os`, and PlatformIO keeps the
copy it already holds. Delete `packages/framework-arduinoespressif32` from the
PlatformIO folder (`~/.platformio`) and build again: it installs the current
one.
With another ESP32 platform installed too, `packages` holds one framework
folder per platform: 8.0.0's is `framework-arduinoespressif32@4.30312.x` (the
`version` in its `package.json` starts with `4.30312`). Delete that one, and
leave the other platform's.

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
