# TamaPoke

[![Flash in browser](https://img.shields.io/badge/flash-in%20browser-FF6B00?logo=googlechrome&logoColor=white)](https://shadowenemyx.github.io/TamaPoke/web/)
[![MakerWorld](https://img.shields.io/badge/MakerWorld-3D%20case-00AE42?logo=bambulab&logoColor=white)](https://makerworld.com/es/models/2937822-tamapoke-a-pokemon-pokeball-tamagotchi)
![Board](https://img.shields.io/badge/board-ESP32--S3%20round%20AMOLED-E7352C?logo=espressif&logoColor=white)
![Firmware](https://img.shields.io/badge/firmware-v1.0.1-4F93C4)
![Pokédex](https://img.shields.io/badge/Pok%C3%A9mon-386-E8503A)
![Languages](https://img.shields.io/badge/languages-6-FFCB05)

TamaPoke is a Pokémon-inspired virtual pet for the
**Waveshare ESP32-S3-Touch-AMOLED-1.75**. This repository is
johanvanhelden's personal fork of ShadowEnemyx's expanded fork (itself a fork of
socquique's original project).

## This fork

The `johan` branch is what runs on the author's board. See
[CHANGELOG.md](CHANGELOG.md) for what differs from upstream, including any
firmware changes. This fork adds:

- **Installer from this fork:** <https://johanvanhelden.github.io/TamaPoke/>.
  GitHub Actions publishes it from every push to `johan` (native tests, then the
  public Gen‑3 release build). It serves this fork's firmware `1.0.1` (the fork has
  its own version, based on upstream `1.36.2`). Builds are tagged
  `<version>-johan-<shortsha>` and the commit is shown on the page. Install steps are the same as below.
- **Desktop emulator:** `make emu` / `make emu-fast` runs the real firmware in an
  SDL window with audio, see [tools/emu/README.md](tools/emu/README.md).
- **Docs:** [CHANGELOG.md](CHANGELOG.md) lists what differs from upstream,
  [FORKS.md](FORKS.md) compares the other forks, [AGENTS.md](AGENTS.md) holds the
  project and branch rules. `make help` lists the available targets.

The links below that point to `shadowenemyx.github.io` go to the upstream
installer, which is a separate build.

## Install the current public version

### [Open the ShadowEnemyx web installer](https://shadowenemyx.github.io/TamaPoke/web/) or [this fork's installer](https://johanvanhelden.github.io/TamaPoke/)

The ShadowEnemyx installer serves upstream firmware `1.36.2` and this fork's
installer serves fork firmware `1.0.1` (based on upstream `1.36.2`), both with
all 386 Pokémon from Generations 1–3. Use desktop **Chrome or Edge**:

1. Connect the Waveshare board by USB and install the firmware.
2. When updating, leave **Erase device unchecked** to preserve the save. **Exception: the first
   time you install fork `1.x` (coming from upstream or from fork `0.x`), check Erase device.**
   Fork `1.0.0` does not load older saves (a board that still holds one starts a fresh pet by itself, but
   erasing is the clean way). From `1.0.0` on, minor and patch updates keep the save; a save-breaking
   release needs a major version and the changelog says so under "Compatibility". Erasing only wipes the
   pet and settings on the board, not the sprites on the microSD.
3. Reconnect the board in step 2 and load the sprites onto the microSD.

No ZIP, Arduino project or manual `.bin` download is required.

## Gen 3

Gen 3 is now public. The hosted installers use the tested, debug-free release
build (upstream `1.36.2`, fork `1.0.1`). The local `dev.html` page remains available only for development and
hardware diagnostics.

> [!WARNING]
> **A Gen‑3 installation always has two required steps.** Flashing firmware alone
> is incomplete. The sprite button must then copy both `sprites.pak` (#1–251)
> and `sprites-gen3-update.pak` (#252–386 plus the 386-entry thumbnail index) to
> the microSD. There is intentionally no single `sprites-gen3-full.pak` file.

## Highlights

- 386 Pokémon from Kanto, Johto and Hoenn, including Shiny variants
- region and starter selection on a new Gen‑3 save
- six UI languages: English, German, Spanish, French, Italian and Portuguese
- evolution with branching, day/night, bond and stat conditions
- evolution care gate: strictly three of four needs above 40
- persistent Pokédex/Box with raised and caught markers
- wild battles, catching, training, nine minigames and daily goals
- Adventure: a badge at the top left opens a hub with three destinations (coast, volcano,
  forest) and trips of 15 / 30 / 60 minutes; the pet is visibly away (the destination's
  scenery, exploring, emotes), comes back with a chest, and the finds fill a small
  persistent item bag; Hoenn seals and optional walking goals (250 / 500 / 1,000 steps)
  that earn one extra item
- profile, personality, medals, collector ranks and cosmetic frames
- RTC-based day/night and offline progression
- synthetic species chirps (shaped by type, body size and evolution stage), mood
  sounds and sound effects; no game audio or ROM samples
- animated day/night scenery per biome and a pet that idles, hops and shows mood
  emotes depending on how it feels
- persistent step counter, daily step goals and trail rank (in the Adventure journal)
- complete browser save backup/restore with an automatic safety backup
- Pokédex filters for region, raised, caught and Shiny Pokémon

### Walking rewards

Walking counts with the display on or off and also while USB is connected once
the cadence filter confirms real rhythmic steps. Single bumps are rejected.

- Daily rewards: **500 / 2,000 / 5,000** steps
- Lifetime trail ranks: **10,000 / 50,000 / 100,000 / 250,000** steps
- Walking slowly raises JOY and BOND within daily/hourly caps
- Daily and lifetime steps improve wild Shiny odds and catching slightly

## Basic controls

- Tap the Pokémon: pet it and play its synthetic chirp.
- Swipe sideways: Pokédex/gallery. Every paged screen (Pokédex, cards, Adventure, settings, guide, minigames) has the same
  bottom row: previous, X (close) and next buttons with page dots; a button is hidden at the first or last page.
  Swiping sideways changes page too (a swipe right from the first Pokédex page still leaves), and a swipe up or down (or X) leaves.
- Swipe up: Profile, Personality, Daily, Box, Battle, Medals and Progress cards.
- Tap the ADVENTURE badge (top left): the Adventure hub. Swipe sideways or use the arrows
  for the pages: one per destination (pick a trip length, then GO), TRIP (path, time left,
  walk bonus, CLAIM the chest), BAG (use the supplies) and JOURNAL (steps, daily step
  goals, trail rank, seals). The X button or a swipe up closes it.
- Swipe down: settings with a page each for time, volume (master slider plus a second page with sliders per sound group), brightness (including
  the PWR SAVE ON/OFF power saving button, explained on the page: longer battery with slower screen updates, not a brightness setting), language and about. Swipe sideways or use the
  arrows to change page. Like every pager the middle button is X and only closes; on the time page
  the separate green APPLY button sets the clock, while X or a swipe up closes without applying it.
- In-game guide: the Help button on the About settings page opens 19 short pages (main screen and
  gestures, pet, care, growth, wild battles, catching, Pokédex, daily goals, minigames, steps, supplies with icons, adventure,
  settings, buttons) in all six languages.
  The chevrons at the screen edges point toward the side where more pages are.
- Hold the Pokémon for three seconds: release dialog.
- Short PWR press: display on/off. Long PWR press: full power-off.

Four needs decay over time: **FOOD, JOY, ENE and HYG**. Evolution requires the
species' level and at least three of those four values strictly above 40.
Evolution, farewell, release and runaway are always shown as decisions and do
not complete unseen in the background.

## Hardware

- Waveshare ESP32-S3-Touch-AMOLED-1.75 Standard or `-G`
- round 466×466 CO5300 AMOLED and CST9217 touch
- 16 MB flash with OPI PSRAM
- microSD, PCF85063 RTC, AXP2101 power management
- QMI8658 IMU and ES8311 audio codec

The `-B` model's supplied protective case does not fit the linked Pokéball case;
the separate `1.75C` is a different board.

## Developer builds

Public release (upstream `1.36.2`, fork `1.0.1`) includes the Hoenn expedition
sites and the optional 250/500/1,000-step tour goals. The local debug build is
`1.0.1-local` in this fork (`1.36.2-hoenn-walk-local` upstream); see [local test notes](HOENN_WALK_LOCAL.md).

Board profile:

```bash
FQBN="esp32:esp32:esp32s3:CDCOnBoot=cdc,FlashSize=16M,PSRAM=opi,PartitionScheme=app3M_fat9M_16MB"
```

Validated toolchain: ESP32 Arduino core `3.3.10`, GFX Library for Arduino
`1.6.7`, SensorLib `0.4.1` and XPowersLib `0.3.3`.

Build and validate without replacing installer artifacts:

```bash
bash tools/build_pages.sh --check       # GitHub Pages site of this fork (public release build)
bash tools/build_web_local.sh --check   # Gen 3 debug build for dev.html
bash tools/build_web_gen2_legacy.sh --check # pinned historical Gen 2 check
```

`tools/build_web.sh` and `tools/build_web_gen3.sh` are frozen: they describe the
tracked upstream `1.36.2` artifacts and refuse to run (see `web/README.md`).

Try the firmware on the desktop without flashing (SDL emulator, optional 60× time):

```bash
make emu-fast
```

See [tools/emu/README.md](tools/emu/README.md).

Build the local artifacts, serve the folder and open the required page:

```bash
make build && make server   # build the GitHub Pages site into _site, then serve it on 127.0.0.1:8000 (PORT=)
```

### Flash the board locally (nothing is uploaded)

One-time setup (needs `arduino-cli`, installed from your package manager or the
[official instructions](https://arduino.github.io/arduino-cli/latest/installation/);
the ESP32 core is a download of several hundred MB). The pinned versions are in the `env:` block of
`.github/workflows/pages.yml`, the same ones CI uses:

```bash
arduino-cli config init
arduino-cli config add board_manager.additional_urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
arduino-cli core update-index
arduino-cli core install esp32:esp32@<ESP32_CORE>
arduino-cli lib install "GFX Library for Arduino@<version>" "SensorLib@<version>" "XPowersLib@<version>"
```

Every time after that:

1. `make build && make server`: builds the same installer page and release firmware as GitHub Pages
   into `_site`, then serves it on `127.0.0.1` (`make server` alone is enough when the site is already
   built; it warns when the sources are newer). A build with uncommitted changes is tagged `-dirty`.
2. Open `http://127.0.0.1:8000/` in desktop **Chrome or Edge** with the board connected by USB.
3. Install the firmware with **Erase device off**, or the pet's save is lost. The first install of
   fork `1.x` from upstream or fork `0.x` is the exception: turn it **on**. A first install also needs
   both sprite packs on the microSD (see Gen 3 above).

The sprite packs in `_site` are copied from `web/*.pak` and never repacked; the microSD keeps its
sprites across firmware flashes, so send the packs from the page only on a first install or when
they change.

The debug build (`TAMAPOKE_LOCAL_TEST`, `TESTMON` etc.) is separate: `make build-dev && make server-dev`
serves `web/` and you open `http://127.0.0.1:8000/dev.html`. `build-dev` skips sprite packing
unless `SPRITES=1` (first SD card or changed sprite data). More detail in
[.github/skills/firmware-development/SKILL.md](.github/skills/firmware-development/SKILL.md).

- `http://127.0.0.1:8000/` — current public Gen‑3 installer
- `http://127.0.0.1:8000/dev.html` — Gen‑3 hardware/debug installer
- `http://127.0.0.1:8000/release-gen3.html` — local release reference page

Never enable **Erase device** for an update whose save should be retained, except when the changelog
says that version breaks saves (the first install of fork `1.x` from an older save does: erase then).

### Sprite pipeline

Sprites come from
[PMD SpriteCollab](https://github.com/PMDCollab/SpriteCollab) and are generated
and transferred with the repository tools:

```bash
python3 tools/pack_pmd.py
python3 tools/make_thumbs.py
python3 tools/pack_bundle.py
python3 tools/pack_bundle.py --gen3
python3 tools/send_sd.py
```

The safe complete Gen‑3 web flow sends the two sub-100-MB bundles sequentially.
The smaller Gen‑3-only button remains available only on the debug page for a
known-complete Gen‑2 card.

## Tests

```bash
make test   # native logic tests and Web Serial tests (cd tests && make test)
make ai-docs-check
make web-check   # build_pages.sh --check + build_web_local.sh --check
bash tools/build_web_gen2_legacy.sh --check
git diff --check
```

Hardware remains the final authority for display clipping, touch edges, IMU,
speaker volume, microSD transfer and save retention. Core Gen‑3 flashing,
sprites and step counting have already passed the owner's hardware smoke test;
the extended release checklist is tracked in `AI_HANDOFF.md`.

## Credits and license

This is a personal, non-commercial fan project and is not affiliated with or
endorsed by Nintendo, Game Freak or The Pokémon Company.

- Original project: [socquique/TamaPoke](https://github.com/socquique/TamaPoke)
- Expanded fork and installer: [ShadowEnemyx/TamaPoke](https://github.com/ShadowEnemyx/TamaPoke)
- Animated pixel art: [PMD SpriteCollab](https://github.com/PMDCollab/SpriteCollab), CC BY-NC 4.0
- 3D Pokéball case/remix: [MakerWorld](https://makerworld.com/es/models/2937822-tamapoke-a-pokemon-pokeball-tamagotchi), CC BY-NC-SA
- Source code: [MIT](LICENSE)

See [CREDITS.md](CREDITS.md) for complete attribution.
