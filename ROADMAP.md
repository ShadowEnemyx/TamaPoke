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
- **Saves stay compatible.** New persistence is additive (new NVS keys with safe defaults).

## Shipped in 0.2.0

- Richer synthetic species chirps and mood sounds.
- Animated scenery, graveyard biome and a wild resident per biome and time of day.
- Livelier idle behaviour and mood emotes.
- Separate settings pages with sliders for brightness, volume and per-group volume.
- The `@SE` watermark is removed.

*Hardware checks still open for 0.2.0:* fps and tearing with the extra scenery draws, heap and PSRAM
use (`HEALTH`) around biome changes, SD read time on a biome change, sound quality and loudness, slider
feel, `sit` and `hop` animations, brightness level 1, bezel clipping of the bottom settings buttons.

## Shipped, to prune later

### More and more varied minigames

The original five (ball keep-up, catch, memo, clean, type quiz) had three "tap things" that feel alike.
Four games with a different kind of input were added (shipped in 0.2.0, hardware check open); pruning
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

Navigation is inconsistent: sometimes you swipe, sometimes you tap buttons, and it is not visible where
swiping works. The Pokedex can be swiped through but closing it means swiping all the way back.

Shipped (0.2.0): the audit, subtle swipe chevrons (main screen, cards, Pokedex grid, settings and help),
a visible back button and a windowed page indicator in the Pokedex (a vertical swipe also goes one level
back; a detail opened from the Box returns to the Box), the evolution-chooser hit-test fix, a keyboard
cancel, the starter back button, swipes and the hold-to-release blocked under prompts, the Time page cancel
hint, keyboard/help buttons moved inside the round edge, battle buttons inside the round edge, a visible
close chip in the minigames and the sack, and result screens that a tap dismisses after one second.

Open:

- Pokedex detail view: swipe between species (it only goes back today) and a chevron hint there.
- Cards, settings and the Pokedex always reopen on their first page; remember the last page.
- The Pokedex region/filter chips are only 18 px high; the top-left battle names and HP bars still start
  close to the bezel.
- *Hardware check:* hint visibility on the AMOLED, touch targets near the round bezel, the new keyboard
  and help positions, the swipe close in the Pokedex.

### In-game help and guide

**Shipped (0.2.0):** the Help page under Settings > About is a table-driven guide (`help_guide.h`, one row per
topic, strings in `i18n.cpp`) with 17 pages (basics, care, growth, battles and catching, collection, goals, minigames, steps,
expeditions and items, settings, buttons). Still open: a main-menu entry once the navigation sweep is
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

### Expedition rework into treasure hunts

Reasons: the current expedition screen is small buttons whose purpose is not obvious, and the system
leans heavily on steps.

- One clear screen: choose where to send the pet, see the duration, the chance and the possible
  rewards before starting, and a clear "ready to collect" state.
- Destination (or loot table) by the pet's type, so a Ghost finds different things than a Normal pet
  (idea from Mu-Muu's treasure hunt).
- Steps become an optional bonus, never a requirement.
- Keep the existing inventory, Hoenn sites and seals working; migrate rather than replace so saves
  keep loading.
- Needs a design pass before code: rewards, durations, energy cost and how it ties into the garden.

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
