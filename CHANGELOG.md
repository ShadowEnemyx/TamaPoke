# Changelog

All notable changes of this fork (`johanvanhelden/TamaPoke`, branch `johan`) relative
to upstream. The format follows [Keep a Changelog](https://keepachangelog.com/).

Upstream's own changes are not repeated here: see
[ShadowEnemyx/TamaPoke](https://github.com/ShadowEnemyx/TamaPoke) (this fork's
base, mirrored by the `main` branch) and
[socquique/TamaPoke](https://github.com/socquique/TamaPoke) (the original project).

## Why use this fork

- The installer at <https://johanvanhelden.github.io/TamaPoke/> is built by CI
  from every push to `johan`, so it always serves the latest build of this branch.
- You can try the firmware, the UI and the synthetic audio on a desktop with
  `make emu` (or `make emu-fast` for 60x time) before flashing the board.
- Every installer build is traceable: the page shows the commit and the
  firmware files are named after it.
- Differences from upstream, including any firmware changes, are listed per
  entry below. Whenever a change affects compatibility with upstream saves, the
  entry says so.

The fork has its own SemVer (`FW_VERSION`, starting at `0.1.0`); the upstream
firmware it is based on is recorded as `FW_BASE_UPSTREAM`. The bump policy is in
`AGENTS.md` (Versioning). Pages builds are tagged `<version>-johan-<shortsha>` in
the firmware file names and the manifest; the firmware binary embeds only the
plain version.

## [Unreleased]

## [1.0.1] - 2026-11-28

### Changed

- Adventure and the guide use the shared pager hit test; navigation behavior and saves are unchanged.
- Every paged screen now shares one pager: the Pokédex grid and the swipe-up cards (Profile to Progress) get the same previous / X / next buttons and page dots as Adventure and settings (long Pokédex lists show a window of dots; the previous button is hidden on the first page and next on the last, sideways swipes stop at the last page, and a swipe right from the first Pokédex page still leaves). To make room the Pokédex grid cells are a little smaller and large thumbnails are drawn at 1x so none touches its neighbours, the card frame buttons moved beside the portrait on the Profile card, and the Box list pager and the Battle card buttons moved up a little; settings and the guide also show X in the middle (it used to be a green OK); the time page has its own APPLY button, X and the swipe still cancel. Saves are unchanged.

- The brightness page explains the power save button in three short lines (the button, now labeled PWR SAVE ON/OFF, is power saving, not brightness: longer battery with slower screen updates, versus normal speed); behavior and saves are unchanged, and the guide's settings line says the same.

### Fixed

- The pet name and level have a contrasting outline so they stay readable over the scenery. Saves are unchanged.
- Petting makes the pet hop at its idle size and ground line instead of shrinking sharply because of the hop sprite's tall, mostly empty canvas. Large hops can still shrink one or more steps (never below 2x) so they stay on the round display and below the name and mood lines; in the shipped Gen 1-3 sprites that applies to roughly 19% of species (not Charmander). Only the hop changes; other actions and idle sizes are unchanged. The guide's pet page now says a tap may make the pet hop. Saves are unchanged.
- Short sounds (taps, menu, attacks, hits) were inaudible on the board: every sound now starts after a short run of silence so the amplifier has settled, the shortest sounds are a bit longer (the tap is a two-note blip), the Heart sound now plays all three of its notes, and the Interface and Game volume test sounds are longer, clearer phrases.
- The Adventure badge has a thicker rim and accent aligned with its top edge, and a spaced label following its lower edge; saves are unchanged.

## [1.0.0] - 2026-11-27

### Added

- Livelier synthetic species chirps: every species gets its own phrase, shaped by
  type (trills, glides, rasps), body size and evolution stage. Still no game audio.
- Mood sounds (happy, hungry, yawn, sad, purr) rate-limited and never during menus, battles or sleep.
- Animated scenery: drifting clouds, twinkling stars, a turning sun, and per-biome
  motion (grass, butterflies, gulls, swaying trees, embers and smoke, waterfall
  and fog, snow wind). A seventh, graveyard biome for Ghost and Dark Pokemon
  (they used the meadow before). A wild Pokemon from the sprite packs walks or
  hovers in the background, chosen per biome and day or night (set
  `SCENE_RESIDENTS` to 0 in `scene_residents.h` to compile it out).
- The pet idles more varied (pose, hop, nod, breathe, sit) depending on its mood,
  reacts to touch and shows small mood emotes.
- In-game guide: the Help page (Settings > About) is now a table-driven guide (main screen and gestures, your pet, care and food, growth, life cycle, wild battles, training, catching and catch luck, Pokedex, daily goals and medals, minigames, steps, Adventure, supplies, settings, buttons) in all six languages, built from one table in `help_guide.h`. The old battle and extras pages are replaced.
- Minigame picker: a full-screen, paginated page per minigame with an icon, a short
  explanation, what it rewards and the best score, replacing the popup.
- Four new minigames: Lanes (swipe between three lanes, shield and parry incoming
  obstacles), Fishing (cast, wait for the float to dip, tap in time), Tilt balance
  (roll the ball to the goal by tilting the board; it calibrates to the resting angle at the start and on a tap; drag fallback without IMU) and
  Rhythm tap (tap falling notes on the beat).
- Separate settings pages for time, volume, brightness, language and about.
  Brightness (1-100 %) and volume (0-100 %) are sliders and are remembered; a
  second volume page has a slider per sound group (pet voice, interface, game and
  battle, events). The first volume page has the master slider and a
  test button; the old few / some / all sound mode selector is gone (everything is on;
  volume 0 mutes).
- Adventure hub: a translucent ADVENTURE tab nested into the left edge of the main screen (clipped by the bezel, with a sloped inner edge) (it replaces the step counter and the tiny expedition icon; it shows the time left while the pet is away and a chest when it is back) opens a full-screen pager with the three destinations (coast, volcano, forest, drawn with their scenery, trip lengths and GO), the running trip, the bag of supplies and a journal (steps, trail rank, step goals, seals). The trip rules, rewards and supplies are unchanged.
- The main screen shows the destination's scenery while the pet is away (and until you collect the find), with a background resident to match; the pet walks around more, sniffs, hops and strikes poses, shows small `?`, `!` and sparkle emotes, and the icon of the found item floats up shortly before it returns. The pet's idle behaviour also starts right after boot instead of waiting for the first touch.
- Claiming an Adventure opens a chest: a short animation (the lid opens and the find pops up with a sparkle, the walk bonus is a second opening, a tap skips it) before the item goes into the bag, and a full bag now says "Bag full: use one first" instead of silently refusing. The in-game guide's expedition page is now the Adventure page.
- In-game guide: icon list pages with the real icons (the four care buttons, the four supplies with what each does, the Adventure badge states) and a second Adventure page for how a trip works; the Settings page lists the current pages. The guide now has 19 pages.

### Removed

- The Expedition and Steps/Trail cards of the swipe-up cards: the Adventure hub (TRIP, BAG and JOURNAL pages) shows everything they did.
- Save compatibility code for older firmware (details under Compatibility below): the Pokedex reward key kept for downgrades, the flash-index species migration, old browser backup versions (a backup is only accepted in the current format), the legacy muted-save handling and the unused sound-mode levels (the master and per-group volume sliders are the only sound controls; loudness and which sounds play are unchanged).
- The moving `@SE` attribution watermark on the screen. The copyright notice in
  `LICENSE` and the credits in `README.md` / `CREDITS.md` stay.

### Changed

- The save now carries a format version (`savever`). A save with a missing or different version is cleared and a fresh pet starts (serial line `save format mismatch: starting fresh`).
- Dev tooling: `make build && make server` builds the GitHub Pages site locally and serves it
  for flashing (local builds with uncommitted changes are tagged `-dirty`);
  `make build-dev && make server-dev` keep the debug `dev.html` flow.
- The pet-tap reaction is the new happy sound instead of the heart sound.
- Wild battle result screen: the WIN / LOSS title moved up under the health bars and the other lines sit above the ground line, so the reward and catch lines are readable.
- Wild battle result screen: the training reward line and the catch result (caught or escaped) no longer overlap.
- Box, Medals and Profile cards: the Box header rows no longer collide, long medal labels shrink to fit their chip, and the profile info and collection text keep clear of the portrait frame; the Steps chips and the Pokedex counter line also keep inside the round screen.
- Personality card: the age line sits above the bond and joy bars and no longer overlaps the records block (the Expedition card title also clears the site chips).
- Tilt balance: the ball now rolls the way you tilt the board (the axes were mirrored on the hardware) and the game is gentler: slower ball that stops soon after you level the board, one hole at the start, bigger goal ring.
- Swipe hint chevrons now point toward the side where the other page is (up for settings, down for cards, outwards for the Pokedex and the pager pages) instead of along the swipe.
- Pokedex: a visible back button at the bottom of the grid, an up or down swipe closes the grid or the detail view, a detail opened from the Box card returns to the Box, and the page indicator is a window of at most nine dots (the 25 page dots no longer run off the round edge).
- Subtle swipe hints: thin low-contrast chevrons show where a swipe works (main screen: settings, cards and Pokedex; cards; Pokedex pages; leaving settings and help). They are static and hidden while a prompt is open.
- Navigation dead ends closed: the evolution-target list works as drawn (tapping "keep" no longer evolves the first option), the name keyboard has a cancel button and no longer types when you tap above the keys, the global swipes no longer open the Pokedex or the cards under the feed menu or an evolve dialog, the 3 s hold-to-release is ignored in games, battles and the picker, the starter list has a back button, the Time page shows its "swipe up: cancel" hint, and the keyboard and help buttons now sit inside the round edge (help uses the same pager as the settings).
- Battle buttons (attack, dodge, rest, and the result screen's catch, leave and OK) sit fully inside the round screen; they are a little smaller and a few pixels higher.
- Minigames and the sack show a small close chip at the top centre (the top strip still closes them), and a result screen can be dismissed with a tap after one second instead of waiting four.
- Instructions: all new code and comments are US English.

### Compatibility

- Saves: **1.0.0 breaks saves. Flash it with Erase device on the first time** (coming from
  fork `0.1.0`, `0.2.0` or from upstream). The save now carries a format version (NVS key
  `savever`); a save with a missing or different version is cleared and a fresh pet starts,
  so a board that is flashed without erasing also starts clean. From 1.0.0 on, minor and patch
  versions keep saves compatible; a save-breaking release needs a new major version.
- Removed legacy compatibility code: the Pokedex reward key kept for downgrades, the
  flash-index species migration, restore of browser backups from older versions (only the
  current format is accepted), the old-save gene and Pokedex seeding, tolerant Pokedex bitmap
  sizes, the legacy muted-save handling and the sound-mode levels (loudness and the sounds that
  play are unchanged; volume 0 mutes).
- NVS keys added since 0.1.0 in the `tamapoke` namespace: `savever` (save format),
  `bright` (brightness percent), `vol` (master volume percent), `vol_pet`, `vol_ui`, `vol_game`,
  `vol_evt` (per-group volume percent), `lnhi`, `fshi`, `tlhi` and `rthi` (best scores of the four
  new minigames); the Pokedex reward mask is stored as `dxrw`.

## [0.1.0] - 2026-11-24

### Added

- GitHub Pages installer published by CI from every push to `johan`: native tests,
  public Gen-3 release build with arduino-cli, both sprite packs, build info
  (`build-info.json`). The site never contains `dev.html`, the local manifest,
  historical firmware or debug commands (`tools/build_pages.sh`,
  `.github/workflows/pages.yml`, `make pages-check`).
- Desktop SDL emulator (`tools/emu/`, `make emu`, `make emu-fast`, `make emu-shot`)
  that runs the real firmware sources, with a `--fast` time speed-up, serial
  commands, step and shake simulation, headless screenshots and scripted taps.
  Derived from DylanPDao/TamaPoke's `tools/emu` (see `CREDITS.md`).
- Emulator audio: the real `audio.cpp` output is played through SDL.
- `FORKS.md`: comparison of public forks and a cherry-pick guide.
- Agent tooling for GitHub Copilot (`AGENTS.md`, `.github/` instructions, skills,
  shell guard hook, `.dev/` checks) and `make` targets (`make help`).

### Changed

- Fork versioning: `FW_VERSION` is now the fork's own SemVer starting at `0.1.0`;
  `FW_BASE_UPSTREAM` records the upstream base `1.36.2`. The device shows `v0.1.0`;
  serial boot, `SAVEINFO`, the Pages page and `build-info.json` also name the
  upstream base. Saves are unaffected.
- The local installer (`dev.html`, `manifest-local.json`, `tools/build_web_local.sh`)
  now uses the fork version `0.1.0-local`; the script reads it from `TamaPoke.ino`.
  `tools/build_web.sh` and `tools/build_web_gen3.sh` are frozen to the upstream
  `1.36.2` artifacts and refuse to run; `make web-check` now checks the Pages
  build and the local build.
- The Pages installer is labeled as the johan fork build (page title, a line with
  the upstream firmware version and commit) and links to this repository, its
  changelog and upstream (`tools/build_pages.sh`).
- `README.md` and `web/README.md` describe this fork, its installer and the
  emulator.
- Documentation of the branch strategy (`main` mirrors upstream, `johan` is the
  flashed integration branch).

### Fixed

- `pet.cpp`: cast `R_COMUN` to satisfy `-Werror=extra` on gcc 13 (no
  behavior change).
- Emulator: the save is persisted on every exit path (steps below a 100-step
  boundary, SIGHUP, `ESP.restart()`) and autosaved every 30 s.
