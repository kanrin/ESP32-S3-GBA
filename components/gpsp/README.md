# gpSP for ESP32-S3

`core/` contains the interpreter build of [libretro/gpsp](https://github.com/libretro/gpsp/tree/5819380c2ffb0900219d700a382ee68c464ebb99), pinned to `5819380c2ffb0900219d700a382ee68c464ebb99`. The core is distributed under the terms documented in [COPYING](./core/COPYING). The open replacement BIOS is included with its source in [core/bios](./core/bios).

This port uses a 4 MiB ROM cache with 32 KiB pages, moves the larger writable buffers to PSRAM, and reports failed SD page reads to the frontend. It honors the frontend's libretro video flag on each frame, allowing the SPI display to drain while emulation continues. The interpreter build does not require architecture-specific JIT code. The adapter in `src/gba_game.c` handles input, video and battery saves.
