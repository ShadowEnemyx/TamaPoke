---
name: firmware-development
description: 'Build, test and flash the TamaPoke ESP32-S3 firmware: native logic tests, Arduino CLI compile with the project FQBN, version strings, local test vs public release profiles, serial debug commands and save (NVS) safety. Use when changing firmware code, bumping a version, compiling for the board, or deciding how to test a change.'
---

# Firmware development

## Hardware and toolchain

Board: Waveshare ESP32-S3-Touch-AMOLED-1.75 (16 MB flash, OPI PSRAM, 466×466 CO5300 AMOLED over QSPI, CST9217 touch, AXP2101 PMU, PCF85063 RTC, QMI8658 IMU, ES8311 audio, microSD over SDMMC 1-bit).

```bash
FQBN="esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB"
```

CI (`.github/workflows/pages.yml`) installs the same pinned core and libraries; keep both in sync when you change a version. Validated libraries: ESP32 Arduino core 3.3.10, GFX Library for Arduino 1.6.7, SensorLib 0.4.1, XPowersLib 0.3.3. `arduino-cli` is needed for real builds (`make web-check`, `tools/build_web*.sh`); it is not needed for native tests or the emulator. If it is missing, point the developer to the one-time setup below; never install it without their say-so.

## One-time setup (arduino-cli)

A developer does this once per machine (Linux/WSL, no root needed):

1. Install `arduino-cli` for the platform from the official install docs (<https://arduino.github.io/arduino-cli/latest/installation/>) and make sure it is on `PATH`.
2. `arduino-cli config init`
3. `arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json`
4. `arduino-cli core update-index`
5. `arduino-cli core install "esp32:esp32@<ESP32_CORE>"` (several hundred MB)
6. `arduino-cli lib install "<LIB_GFX>" "<LIB_SENSOR>" "<LIB_XPOWERS>"`

`make build` compiles the public release profile into `_site` like CI (then `make server` serves it); a tree with uncommitted changes gets a `-dirty` tag. It never repacks sprites (the microSD keeps them across firmware flashes). `make build-dev` / `make server-dev` are the `TAMAPOKE_LOCAL_TEST` debug flow and skip sprite packing unless `SPRITES=1` (first install of a new SD card or changed sprite data).

The `<...>` values are the pins in the `env:` block at the top of `.github/workflows/pages.yml` (single source of truth, the same CI installs). Check with `arduino-cli core list` and `arduino-cli lib list`.

## Test ladder (cheapest first)

1. `make test`: native tests of `Pet`, battle code, thumbnails and the Web Serial script.
2. `make emu` / `make emu-shot`: the real firmware on the desktop (`emulator` skill), including 60× aging. A passing emulator build does not prove the ESP32 compile: the emulator generates function prototypes itself, while `arduino-cli` only generates them for some functions (a function that has a manual prototype lower in the file, or is used before its definition, fails there). After adding functions to `TamaPoke.ino`, run `bash tools/build_web_local.sh --check --no-sprites` when `arduino-cli` is installed.
3. `make web-check` (Pages build check plus local installer check) / `make pages-check`: full Arduino compile plus installer validation without replacing artifacts.
4. Flash the board with the local installer (`web-installer` skill). Hardware is the final judge for display clipping, touch, IMU, volume, SD transfer and save preservation.

## Build profiles

- `TAMAPOKE_LOCAL_TEST` (`FW_VERSION` `<fork version>-local`, e.g. `0.1.0-local`): debug serial commands (`TESTMON`, `TESTEVO`, ...) and the `web/dev.html` flow.
- `TAMAPOKE_GEN3_RELEASE` (`FW_VERSION` `<fork version>`, e.g. `0.1.0`): the public build without debug commands.
- Gen-3 source (`DEX_COUNT > 251`) without one of these defines fails on purpose (`#error`). The two defines are mutually exclusive.
- Bumping a version: follow "Versioning" in `AGENTS.md`. Change `FW_VERSION` (both profiles) in `TamaPoke.ino` plus the changelog; `FW_BASE_UPSTREAM` only changes on an upstream merge. `make test` checks the format and `make pages-check` builds the Pages site from the source version. `tools/build_web_local.sh` reads the local version from the source, but `web/manifest-local.json` and `web/dev.html` name it and must be re-pointed to the new `-local` version on every bump. `tools/build_web.sh`, `tools/build_web_gen3.sh`, `web/manifest.json`, `web/manifest-gen3.json`, `web/index.html` and `web/release-gen3.html` are the frozen upstream `1.36.2` flow and never change per bump.
- On the device screen only `v<FW_VERSION>` is shown; keep it short enough for the settings line.

## Save safety

The pet lives in ESP32 NVS (the emulator keeps it in a `.nvs` file). Never ask the developer to erase the device for a firmware update, except for a MAJOR version that breaks saves on purpose (`1.0.0` did): then the changelog (Compatibility) and the README say so and the owner flashes with Erase device on. Within a major version saves stay compatible: NVS changes are additive (new keys with safe defaults). `Pet::SAVE_FORMAT` (NVS key `savever`) is bumped only together with a MAJOR bump; a save whose `savever` is missing or different is cleared (the whole `tamapoke` namespace, settings included) and a fresh pet starts, with the serial line `save format mismatch: starting fresh`. Never break a save by accident. Test save-affecting changes by running an old save through the new build in the emulator (`--save` pointing at a copy) and adding a native test (`tests/pet_tests.cpp` covers the version gate and the strict backup restore).

## Serial console

115200 baud over USB CDC. Commands like `STATS`, `HEALTH`, `SAVEINFO`, `STEPS`, `IMU`, `TIME` print state; `WIPE` and `ABANDON` destroy the pet, so never send them to a real board without asking.
