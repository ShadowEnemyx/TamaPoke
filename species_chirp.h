#pragma once

#include <stdint.h>

// Own synthesized species chirps. These profiles contain no recorded or
// ROM-derived Pokemon audio data.
enum ChirpWave : uint8_t {
  CHIRP_SQUARE = 0,
  CHIRP_TRI,
  CHIRP_SOFT,
  CHIRP_NOISE,
};

#define SPECIES_CHIRP_MAX_NOTES 6

struct SpeciesChirpNote {
  uint16_t frequency;
  uint16_t durationMs;
  int16_t slide;
  uint8_t volume;
  uint8_t wave;
  uint16_t vibratoDepth;  // Hz, 0 = no vibrato
  uint8_t vibratoRate;    // Hz
};

struct SpeciesChirpProfile {
  SpeciesChirpNote notes[SPECIES_CHIRP_MAX_NOTES];
  uint8_t count;
};

// Returns a distinct, melodic synthesized call for every included dex number.
// Type sets timbre and gesture, body mass (HP+Atk+Def) sets pitch and note
// length, evolution stage and base stats set the phrase length (3..5 notes,
// plus an optional noise burst). Total duration <= 700 ms.
// Invalid dex numbers return false and never produce audio.
bool speciesChirpProfile(int16_t dex, SpeciesChirpProfile *out);
