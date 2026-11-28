# Roadmap

Where this fork is heading and why. It is a living document: when a plan changes or an item ships,
update it here and add the user-facing line to `CHANGELOG.md`. `FORKS.md` has the comparison with the
other forks that several items below draw ideas from. Nothing is copied from other forks without an
explicit licence check; ideas are re-implemented.

## Principles

- **More life, not more chores.** The pet should feel alive on its own (sound, animation, scenery) and
  give small reasons to come back during the day.
- **The chip sets the limit.** Every visual or memory-heavy feature must be easy to switch off
  (compile-time switch or a small isolated file) if the board cannot take it. Items marked *hardware
  check* are only proven on the real board.
- **No required walking.** Steps may give bonuses; they never gate a feature.
- **Synthetic audio only.** No recorded, ROM-derived or game audio (see `AGENTS.md`).
- **Saves stay compatible within a major version.** Fork 1.0.0 was the one deliberate break (saves were free to be redesigned then); from here on persistence is additive (new NVS keys with safe defaults) and a break needs a MAJOR bump, `SAVE_FORMAT` and a changelog note.

## Where we stand (2026-11-28) and how to continue

Use this section to pick the work up in a fresh session. The plans and reasoning are below; the rules are
in `AGENTS.md`; `AI_HANDOFF.md` is German history and stays as it is.

**State of the code.**
- Work is on `feature/liveliness`, ahead of `johan`; check `git status` and `git log johan..HEAD` for the
  current state. Fork version `1.0.0` (`FW_VERSION` in `TamaPoke.ino`) is unreleased;
  `CHANGELOG.md` has a `[1.0.0]` section and later entries under `[Unreleased]`. Pushing, merging into
  `johan` (CI then deploys Pages), tagging `johan-v1.0.0` and any GitHub release are the owner's job.
- 1.0.0 deliberately breaks saves (`savever` / `SAVE_FORMAT`): the first install needs **Erase device on**,
  the README, the changelog and the generated installer page say so. Later 1.x versions keep saves.
- Everyday loop: `make test`, `make build && make server` (the same page as GitHub Pages, flash with
  Erase device off after the first 1.0.0 install). After changing `TamaPoke.ino` also run
  `bash tools/build_pages.sh --check`: the emulator build alone does not catch everything (a missing
  function prototype once passed the emulator and failed the real compile). `arduino-cli` setup is in
  the firmware-development skill.

**Confirmed on the board by the owner.** Brightness and volume sliders, fps with the new scenery,
species chirps and mood sounds, the sound test samples (after the amp lead-in fix), the tilt game
(axes and difficulty after two fixes), swipe chevrons, battle screens, the first guide pages and the
Adventure hub flow. The owner completed a trip and liked the route, chest, final badge and consistent
pager navigation; they also liked the power-save explanation and button labels.

**Not explicitly reported yet** (treat as unverified): seeing a claimed Adventure reward in the bag
on the board, the icon pages of the guide, Lanes, Fishing and Rhythm feel, the Pokedex swipe-close,
keyboard cancel, graveyard and wild residents on real hardware, heap and PSRAM over a long run
(`HEALTH`), SD read time on a biome change. The reported missing reward followed a flash with
**Erase device on**, which erased the bag; a headless emulator trip placed its reward in the bag.

**Known loose ends.**
- Dead code left after Adventure phase 1: strings `S_EXPEDITION`, `S_EXP_HUD_*`, `S_INVENTORY`,
  `S_EXP_IN_FMT`, `S_STEPS`, and `Pet::expeditionHudState` with its tests.
- The find icons on the destination pages omit training tokens for coast and forest, although a token can
  roll anywhere (training-chance roll) and the walk bonus can be a token.
- The Medals card has chips partly clipped by the round bezel; this predates the shared pager.
- Non-English languages are best effort and have not been layout-reviewed (policy in `AGENTS.md`).
- Open UI items are listed under "Navigation and UX sweep".

**Suggested order.** (1) Finish phase 1 checks, especially claiming a reward and seeing it in the bag
on the board; address the two Adventure loose ends above. (2) Adventure phase 2: the story while away,
type fit and provisions. (3) Phase 3: treasures, the 24 gym badges (generator script and attribution
first) and new destinations. (4) The jukebox with the briefs and unlocks below, then music in Rhythm
tap. (5) The garden. (6) Phase 4 and pruning the older minigames. Other hardware checks remain open
independently.

**Working notes.**
- A fresh session per feature is much cheaper than one long session: everything needed is in the repo.
- Use English screenshots only for layout checks; other languages are best effort. Commit only when
  the owner asks, and sign every commit.
- Headless emulator taps cannot script swipes; a supported swipe option could make future UI checks easier.
- The bitmap font cannot be rotated, strings are ASCII, and every new string needs all six language
  entries (`make test` checks it).

## Shipped in 1.0.0

- Richer synthetic species chirps, mood sounds, and the short sounds made audible (amp lead-in).
- Animated scenery, graveyard biome and a wild resident per biome and time of day.
- Livelier idle behaviour and mood emotes.
- Separate settings pages with sliders for brightness, master volume and per-group volume; the sound mode
  selector is gone.
- Nine minigames behind a paginated picker (Lanes, Fishing, Tilt balance and Rhythm tap are new).
- The navigation sweep, the 19-page in-game guide and the Adventure hub (phase 1).
- Save format version (`savever`), legacy save code removed, the `@SE` watermark removed.
- Dev tooling: `make build`, `make server`, `build-dev` / `server-dev`, local site identical to Pages.

*Hardware checks still open for 1.0.0:* see "Not explicitly reported yet" above, plus brightness level 1
and the bezel clipping of the bottom settings buttons.

## Shipped, to prune later

### More and more varied minigames

The original five (ball keep-up, catch, memo, clean, type quiz) had three "tap things" that feel alike.
Four games with a different kind of input were added (shipped in 1.0.0, hardware check open); pruning
the older ones is still to decide.

| Game | Input | Idea from |
|---|---|---|
| Lanes: dodge and shield | swipe and timing | crenberries428 "brace and block" |
| Fishing | reaction timing | Mu-Muu fishing |
| Tilt balance | IMU (QMI8658), axis mapping in `tilt.h` | own idea, no fork uses the IMU this way |
| Rhythm tap | tap on the beat of a synth pattern | own idea |

The minigame popup is now a paginated picker (same navigation as the settings pages) with one page
per game: icon, short explanation, what it trains or rewards, and a PLAY button. Adding a game is one
row in a table. *Hardware checks:* IMU axis mapping and filter feel (Tilt), timing windows and touch
latency (Rhythm, Lanes, Fishing), swipe recognition, frame rate.

## Planned

### Navigation and UX sweep

The sweep makes swipe and button navigation consistent while showing where swiping works.

Shipped (1.0.0): the audit, subtle swipe chevrons (main screen, cards, Pokedex grid, settings and help),
a visible back button and a windowed page indicator in the Pokedex (a vertical swipe also goes one level
back; a detail opened from the Box returns to the Box), the evolution-chooser hit-test fix, a keyboard
cancel, the starter back button, swipes and the hold-to-release blocked under prompts, the Time page cancel
hint, keyboard/help buttons moved inside the round edge, battle buttons inside the round edge, a visible
close chip in the minigames and the sack, and result screens that a tap dismisses after one second.
The Pokédex grid, cards, Adventure, settings, guide and minigame picker now share previous / X / next
buttons and page dots; a swipe right from the first Pokédex page still closes it. The time page has
a separate APPLY button; X and vertical swipes cancel clock edits. The brightness page explains
PWR SAVE ON/OFF. The owner liked the navigation and the clarification.

Open:

- Pokedex detail view: swipe between species (it only goes back today) and a chevron hint there.
- Cards, settings and the Pokedex always reopen on their first page; remember the last page.
- The Pokedex region/filter chips are only 18 px high; the top-left battle names and HP bars still start
  close to the bezel.
- The Medals card chips are partly clipped by the round bezel.
- *Hardware check:* hint visibility on the AMOLED, touch targets near the round bezel, the new keyboard
  and help positions, the swipe close in the Pokedex.

### In-game help and guide

**Shipped (1.0.0):** the Help page under Settings > About is a table-driven guide (`help_guide.h`, one row per
topic, strings in `i18n.cpp`) with 19 pages (basics, care buttons, supplies and what each item does with icons, growth, battles and
catching, collection, goals, minigames, steps, two Adventure pages, settings, buttons). Pages can be icon lists. Still open: a main-menu entry once the navigation sweep is
done, a sounds page, and pages for the battle details (types, counter) and the Hoenn seals.

Original plan: a help and guide section inside the firmware, so the features and what everything means are explained
on the device itself (the minigame picker already does this per game): a short overview of the main
screen and its icons, the care actions, evolution and the Pokedex, expeditions, minigames, settings and
sounds. Paged like the settings and picker pages, text in all six languages (ASCII). Reachable from the
settings About page and, once the navigation sweep is done, from the main menu. Keep the strings in one
table so a feature can add its page with one row.

### Garden (orchard)

Long-term persistence. Three plots in real time: plant a fruit, water it once, harvest after about 12 h
(24 h unwatered). Fruits feed into the existing item inventory and training. Needs a few additive NVS
keys (plot state and planting time) and a native test for the growth logic. Lives on its own screen,
not in the minigame list. Idea from Mu-Muu's orchard; implementation is our own.

### Adventure (Expeditions V2): the Adventure hub

Status: phase 1 (hub and badge, same rules) has shipped in 1.0.0; phases 2 to 4 are open. The design
(name, pet stays visible, badge replaces the step counter, treasures are collection only, supplies stay)
is agreed; the sections below describe the whole plan and mark what is already built.

**Today (facts from the code).** Three sites (coast, volcano, forest), three durations (15 / 30 / 60
min, energy cost 12 / 20 / 32). The single reward item is rolled when the trip starts; after the timer
you collect it. Four item kinds (snack, energy tonic, care kit, train token), at most 3 of each. Walking
1000 / 500 / 250 steps during the trip adds one bonus item. Each site gives a "seal" the first time
(the Hoenn explorer medal). The Adventure hub holds the destinations, trip, bag and journal; the main
screen badge shows whether the pet is ready to go, away or back.

**Name.** The feature is called **Adventure** in the UI (badge, hub, guide, strings). The code, the saved
fields, the seals and the medal keep their `expedition` names so saves and history stay untouched. What
you bring home are **treasures**. The badge reads ADVENTURE, the time left, or a chest.

**The idea in one line.** A top-left Adventure badge opens an Adventure hub: swipe through painted
destinations, send the pet off with a choice that matters, watch a short story unfold while it is away,
and open a chest with a small collection of finds when it comes back. No walking needed.

#### 1. Entry: the Adventure badge (idea from crenberries428)

A translucent tab nested into the top-left bezel, in the place of the step counter (the counter moved into
the hub). It has three looks: **idle** (compass, "ADVENTURE"), **away** (a progress ring with the time left)
and **ready** (a chest with a soft bounce, no sound spam). One tap opens the hub. It replaces the tiny
HUD icon on the right edge and the deep card page. Steps stay visible as a small line in the hub.

#### 2. The hub: swipe through destinations

Full-screen pages, one per destination, drawn with the existing scenery (`drawScene`: meadow, beach,
forest, volcano, mountain, snow, graveyard), so no assets. Each page shows: the place name, a pet-type
"good fit" tag, silhouette icons of possible finds (never the exact result), the three trip lengths as
chips, the energy cost and a big GO button. Locked places are dimmed with a hint ("Collect 2 seals").
Swipe sideways between places, chevrons and dots as in the other pagers, a visible close control.
Further pages in the same pager: **Trip** (only while away or ready), **Bag** (the four supplies, use
them from here) and **Journal** (treasure shelf, seals, steps and trail).

#### 3. Making the trip itself interesting

- **The pet stays visible and visibly busy.** While it is away the main screen shows the
  **destination's scenery** instead of the home biome (the same `drawScene`, just another biome), and the
  pet explores there: it walks around more, sniffs and digs (the existing hop and pose animations), shows
  small emotes (`!`, `?`, a sparkle) and a small found-item icon floats up when it picks something up. The
  care buttons keep working. When the trip ends the scene returns to the home biome and the badge shows
  the chest.

- **A short story while it is away.** At the start the trip gets a seed (one byte). Waypoints and events
  (2 to 5, by duration) are derived from the seed and the time that passed, with a pure function, so no
  event list has to be saved. The Trip page shows the pet moving along a path and a postcard log that
  reveals event lines as their time comes ("Found a shiny pebble", "Splashed in a tide pool", "A wild
  Geodude watched from the rocks"). The badge pulses once when a new line arrives.
- **Fit and time of day matter.** A destination suits some types (Water on the coast, Fire at the
  volcano, Grass and Bug in the forest, Rock and Ground in the mountains, Ice in the snow, Ghost and Dark in
  the graveyard). A good fit raises the chance of a rare find, never the amount. Some places are
  day-only or night-only (the graveyard at night), using the RTC.
- **A choice before leaving.** Pick the trip length, and optionally take one supply item along as
  "provisions": it is used up and improves the odds of a rare find for that trip. Items get a purpose
  beyond sitting in the bag.
- **Mood.** The same care average and bond as today lift the chance of rare finds a little.
- **Small mishaps** (a muddy pet, a lost item you get back) keep it lively and never take away
  something you already own.

#### 4. The return: a chest and a small haul

Instead of a single item, the pet returns with a **haul**. What is in it is decided by the trip's seed;
the pieces are "picked up" during the trip (you see the icon float up and a line in the log), and the
chest at the end shows the total with a short reveal animation and the existing sounds.

**The current items stay.** Snack, energy tonic, care kit and train token do something useful, so they
remain the backbone:

| Part of the haul | When | Notes |
|---|---|---|
| **Main supply** | always, one | the same four item kinds as today; each destination favours some (the volcano more train tokens, as now) and the existing training-token chance rules stay |
| **Treasure** | often (about every second trip) | collection only; common and uncommon mostly, rare when the type fits, provisions are used or the trip is long |
| **Extra supply** | sometimes (about one trip in six) | a second item of the destination's kind, still bound by the cap of 3 per kind; over the cap it becomes a small direct boost (like the walk bonus today) |
| **Lucky find** | rarely | two supplies at once, or a rare treasure |
| **Wild encounter** | later phase, sometimes | a catch attempt through the existing wild battle and catch flow |

The average number of supplies per trip only grows by about 15 % compared with today, and the caps and the
energy cost stay, so nothing is farmable. Random finds therefore add surprise without replacing what
the items already do for care and training.

Treasures: collectible trinkets, 4 per destination (common, uncommon, rare, special), no power, only a
collection. They fill a shelf in the Journal. A duplicate turns into a small supply item. Completing a
destination's set earns a medal and can unlock a jukebox tune. Encounters (later phase): a wild Pokemon
that matches the destination (the same per-biome list as the scenery residents), offered at the end as a
catch attempt; legendary Pokemon stay uncatchable as today.

#### 4b. Ultra rare treasures: the gym badges

The top treasure tier can be the **Pokemon gym badges**, found as "lost badges" on adventures. Facts:

- **Source.** The forks crenberries428 and Dylan use `SteGriff/pokemon-badges`: SVG recreations of the
  league badges (Kanto, Johto, Hoenn and more), made by Stephen Griffiths in 2011 from Bulbapedia, under
  **CC BY 3.0** (attribution required, also for a firmware binary). Kanto, Johto and Hoenn are 8 each,
  **24 badges**, which are exactly the three regions this fork covers. They render to 32x32 sprites (the
  crenberries428 build packs all six regions into about 170 KB of flash; our three regions would take
  about 85 KB, and the firmware uses 25 % of its flash today).
- **We have no gyms**, so the badges would be pure collectibles, not rewards for beating leaders.
- **A fit with the destinations.** Each badge has a type (Boulder rock, Cascade water, Thunder electric,
  Rainbow grass, Soul poison, Marsh psychic, Volcano fire, Earth ground and so on), which maps to the
  destination types: the Volcano badge turns up at the volcano, the Cascade badge on the coast. A badge
  is the ultra rare slot of a destination's treasure set. All 24 is a long-term collection goal.
- **Where they show.** A badge case in the Journal, and on the profile card (the trainer card idea of
  crenberries428). The first badge can unlock the "Gym and trainer battle" tune of the jukebox.
- **The caveat.** CC BY 3.0 covers the recreation, not Nintendo's underlying designs. That is the same kind
  of situation as the PMD sprites (CC BY-NC, non-commercial, personal use, disclaimers in `CREDITS.md`),
  but it is a conscious choice, not a free pass. Needs: an attribution entry in `CREDITS.md`, the README
  and the About page, and a generator script (`tools/gen_badges.py` style, needs `rsvg-convert`) so the
  repository holds the generated data with the attribution.
- **The safe alternative.** Original badge-style emblems drawn for each destination (our own art, no
  third-party terms) and no Pokemon badges at all. Same collection mechanics, nothing to credit.

**Decision (owner): use the real gym badges from `SteGriff/pokemon-badges`, for the nostalgia.** Plan:

- Our own generator script (`tools/gen_badges.py`, it downloads the Kanto, Johto and Hoenn SVGs and needs
  `rsvg-convert`), not a copy of the crenberries428 file. 24 badges at 32x32, palette plus index data,
  generated into a header that is checked in together with the attribution in its header comment.
- `CREDITS.md` gets the entry (Stephen Griffiths 2011, CC BY 3.0, traced from Bulbapedia, link to the
  licence), and the README and the About page of the settings carry the attribution, because the licence
  requires it to travel with the firmware binary. A native test checks that the credits line exists.
- The Nintendo-design caveat above stays documented in `CREDITS.md` next to the sprites note.

#### 5. Steps: a small boost, never a requirement

Keep exactly today's cap: reaching the trip's step goal while away adds **one** extra common supply
item. The hub shows it as a small "walk bonus" line. Someone who never walks is at most one common item
behind per trip, so nothing becomes overpowered and nothing is locked behind walking.

#### 6. Keeping it balanced

- One trip at a time, energy cost as today, the same item caps, so supplies cannot be farmed.
- The power comes only from supplies (small stat changes as today, about 15 % more of them on average);
  treasures and encounters are collection value, not strength.
- A longer trip gives a larger haul and better rare odds, but with diminishing returns per minute.
- Good fit and provisions only move odds; every number sits in one table so it can be tuned.

#### 7. Progression and long-term fun

Coast, volcano and forest are open from the start. New places unlock from state that already exists,
the seals: two seals open the mountains, three open the snow, and the graveyard opens when the
collection holds a Ghost or Dark Pokemon. A **long trek** (4 h, which still fits the saved minutes
field) suits the night; start it before bed and open the chest in the morning.

#### 8. What changes technically

- A pure `adventure.h`: destination table, unlock rules, type fit, loot and event generation from a
  seed, treasure sets. Native tests (determinism, caps, no overpowered result, every event line fits).
- Saves: since 1.0.0 dropped save compatibility, the expedition fields can be restructured freely now
  (no migration needed, but the backup layout and `SAVE_FORMAT` must change together with a MAJOR bump
  if this ships as 2.0.0). Within 1.x it stays additive: the trip seed (1 byte), treasures found (a
  bitmask of about 4 bytes) and provisions (1 byte). The seal mask grows from 3 bits to more bits (the
  restore code currently masks it with 7; widen that carefully).
- UI: the badge, the pager with the existing nav helpers, a chest reveal drawn with primitives,
  scenery reused from `drawScene`. The guide gets an Expeditions page update.
- Hardware checks: fps with the extra drawing in the hub, readability of the badge near the bezel and
  the top status bar.

#### 9. Phases (each ships and can be tested on its own)

1. **Hub and badge, same rules (shipped in 1.0.0).** New entry, destination pager with the three sites,
   clear trip and ready states, the destination scenery and a busy pet on the main screen while away,
   chest reveal for the one item, the bag. Fixes "buried and unclear" with no new saves. Built as the
   top-left badge, the hub pages (destinations, TRIP, BAG, JOURNAL), the destination scenery with a
   matching background resident, an explore mood with `?`, `!` and sparkle emotes and a floating
   pick-up icon, and the chest reveal (the walk bonus is a second opening, a full bag shows a message).
   The old expedition and steps cards are gone. Pure logic and layout rows: `adventure_ui.h`.
2. **A story while away.** Seeded events and postcard log, type fit, day and night spots, provisions.
3. **Treasures and new places.** Hauls of 1 to 3, the treasure shelf and sets, three or four new
   destinations with seal unlocks, medals and tune unlocks.
4. **Encounters and the long trek.** Wild encounter at the end through the catch flow, the 4 h trek.

#### Decisions

- Name: **Adventure** (decided).
- The pet stays visible and is visibly busy; the main screen shows the destination's scenery while away
  (decided).
- The Adventure badge replaces the step counter in its place; steps move into the hub (decided).
- Treasures and encounters are collection only; the existing supplies stay and random extra finds are
  added on top (decided).
- Still open: exact drop rates (they live in one table and are tuned on the board), and whether the long
  trek (4 h) is part of phase 4 or earlier.

### Jukebox with Game Boy style music

Wanted, because the chiptune sound adds a lot of atmosphere. Needs a small mixer that runs next to the
sound effects in the audio task (pulse and noise channels, like a Game Boy), a jukebox screen and
per-group volume (the music group joins the existing volume sliders). The tunes themselves must be
legal: **our own compositions** or **public-domain melodies** (classical pieces, folk songs) written
for the synth. Note-for-note copies of Pokemon themes are not allowed even when "only imitated": the
copyright covers the melody, not just the recording (see the audio policy in `AGENTS.md` and the
credits note of crenberries428 in `FORKS.md`). Dylan's `gbsynth.cpp` is a self-contained idea to study.

Composition guidelines (inspired by, never copied from): take the *feel* of the Game Boy era (pulse
channels with 12.5/25/50/75 % duty, triangle-like bass, noise drums, short looping sections, tempo and
mood per scene) and build something that feels more modern: richer harmony (seventh and sus chords),
syncopation or light swing, a proper bass line with its own drum patterns, gentle vibrato and delay on
the lead. Write original melodies; do not transcribe or lightly alter the recognizable main melody or
motifs of any existing theme, and do not name tunes after them. This reduces risk but is not legal
advice.

#### Music briefs (to refine together)

One short brief per tune: the *role* and *feel*, not a melody. The owner adjusts the words, the tunes are
then composed to match. Tempo is a starting guess.

| Tune | Role and mood | Rhythm and instruments | Structure |
|---|---|---|---|
| Healing center | warm, reassuring, a small "all better" moment | slow rocking arpeggios, soft pulse lead, low triangle bass, bell-like chime | 8 bars loop, bright chime phrase as the last bar |
| Home village | light, cosy, unhurried | gentle bouncing bass, plucky pulse melody, airy 12.5 % duty counter-line | 16 bars, A-B-A |
| Gym and trainer battle | tense, driving, determined | fast arpeggios, marching drums on noise, strong bass line | 16 bars loop with a build-up and a drop |
| Wild encounter | sudden, playful danger | short punchy motifs, quick tempo, noise snare | 8 bars loop |
| Evolution | wonder, rising, a little sacred | slow rising pad of stacked pulse notes, shimmering high arpeggio | 8 bars build, ends on a held chord |
| Night | quiet, sleepy, a bit mysterious | sparse notes, soft triangle lead, slow delay, almost no drums | 16 bars, very slow |
| Wilderness | chill, relaxed, curious, a breath of fresh air | slow easy walking bass, soft pulse melody with lots of space, airy 12.5 % duty counter-line, very light hi-hat | 16 bars loop, A-B-A |
| Walk and adventure | stirring, a journey with a goal, makes you want to go on | brisk walking bass, bright and bold pulse melody that climbs, snare on noise, a rising lift every 4 bars | 16 bars loop with a stronger second half |

#### Unlocking tunes as achievements

Not everything is there from the start: each tune unlocks through something the player does, and the
jukebox shows locked tunes as a silhouette with a hint ("Heal your Pokemon after a long adventure").
Ideas, tied to systems that exist or are planned:

| Tune | Possible unlock |
|---|---|
| Wilderness | available from the start and the first tune in the jukebox: the pet hatches in the wilderness, so it is also the natural tune for the egg and hatch moment |
| Walk and adventure | first daily step reward, or the first expedition or treasure hunt |
| Home village | first 3-day streak, or the first time the pet gets a name |
| Healing center | first care actions, or first evolution of a pet that was sick |
| Wild encounter | first wild battle or catch |
| Gym and trainer battle | first gym win or battle streak |
| Evolution | first evolution |
| Night | pet sleeps through a whole night, or 7-day streak |
| Bonus tunes | collector ranks and cosmetic frames (10 / 25 / 50 / 100 / 151 / 251 / 386 Pokedex entries), medals, harvests from the garden |

To avoid a new save format, derive unlocks from state that is already saved (medals, collection
counts, streak, lifetime steps, daily goals). Only tunes that need a flag nobody stores get one
additive NVS key (a bitmask) with a safe default of "locked". Unlock moments reuse the medal
celebration and a short jingle.

#### Music in the Rhythm tap game

The Rhythm tap game has no music today: the beat is only visual plus the tap tones. With the jukebox it
gets a real soundtrack: each round plays a random tune from the jukebox (locked or unlocked, it does
not matter; playing one in the game does not unlock it), and the notes you must tap follow the tune.

- **Notes from the tune, kept simple.** Follow the tune's tempo and drum track (kick, snare) on its beat
  grid, not the melody: beats sit on a fixed grid, are easy to make fair (minimum spacing, no impossible
  chords) and can ship as a small pattern table next to each tune. Lanes alternate in simple, readable
  patterns. A melody-following mode (lanes by pitch) stays an optional later upgrade.
- **Tune data.** Each tune carries its tempo, beat grid and a difficulty marker, so a slow tune can give
  an easy round and a busy one a hard round.
- **Pretend sync, no tap sounds.** The music is atmosphere and tempo: the round starts together with the
  tune and runs on the game clock (a 30 s round does not drift noticeably because the audio output runs
  at a fixed sample rate). One constant covers the output latency and is adjusted after the hardware
  check, so there is no calibration step. Tap windows stay generous (about 90 ms perfect, 170 ms good).
  Feedback is visual only (a flash on the lane and Perfect or Good); a miss is silent. That removes the
  need to mix tap tones over the music and a separate volume group for them.
- *Hardware check:* the latency constant, touch latency, and whether the windows feel fair with real
  music.

### Features worth taking from other forks

Candidates, each as its own small change and re-implemented (see `FORKS.md` for licences):

| Feature | Fork | Note |
|---|---|---|
| Training bag (timed hits, trains strength) | crenberries428, Spocky2024 | could be a minigame page |
| Brace and block as a training game for defense | crenberries428 | covered by the Lanes game |
| Mining (tap the rock until it breaks) | Mu-Muu | possible minigame; rewards fit the garden or items |
| Real-time weather and seasons | Mu-Muu | needs Wi-Fi and secrets handling; high effort |
| Step counter accelerometer threshold | crenberries428 | small upgrade for the existing counter |

## Parked

- **Real Gen 1 to 3 cries.** No fork covers Gen 3, and the Gen 1 and 2 data from crenberries428 is
  Nintendo material, which conflicts with the audio policy. See `FORKS.md`.
- **Player-supplied audio from the SD card** (the ccs21 approach). Possible without audio in the
  repository; not planned.
- **Language cleanup.** Old Spanish and German comments are translated only when a line is edited
  anyway. A single translation commit right after an upstream merge is the least painful moment.

## Open questions

- Which of the old minigames can go once the new ones exist (candidates: the tap-heavy ones).
- Whether the orchard should also have visible plots on the main screen or only a screen of its own.
- How the expedition rework should treat existing expeditions in progress at update time.
