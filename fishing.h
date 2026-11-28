#pragma once
#include <stdint.h>

// Pure logic of the fishing minigame (no hardware): cast, wait a random time,
// react to the bite. The faster the reaction, the bigger the fish.

#define FISH_CASTS 5
#define FISH_WAIT_MIN_MS 1500
#define FISH_WAIT_MAX_MS 4000
#define FISH_REACT_WINDOW_MS 1000   // after this the fish is gone
#define FISH_RARE_MS 380            // reaction up to this: rare fish
#define FISH_MEDIUM_MS 650          // up to this: medium fish, otherwise small
#define FISH_RESULT_MS 1400         // how long a result is shown

enum : uint8_t { FISH_IDLE = 0, FISH_WAIT, FISH_BITE, FISH_RESULT, FISH_DONE };
enum : uint8_t {
  FISHRES_NONE = 0, FISHRES_EARLY, FISHRES_AWAY, FISHRES_SMALL, FISHRES_MEDIUM, FISHRES_RARE
};

struct FishState {
  uint32_t rng;
  uint32_t phaseMs;     // time spent in the current phase
  uint32_t waitMs;      // chosen wait before the bite
  uint16_t reactMs;     // reaction time of the last hook
  uint16_t score;
  uint8_t phase;
  uint8_t casts;        // casts used so far
  uint8_t result;       // FISHRES_* of the last cast
};

inline uint32_t fishRand(FishState &s) {
  uint32_t x = s.rng ? s.rng : 0x9E3779B9u;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  s.rng = x;
  return x;
}

inline void fishInit(FishState &s, uint32_t seed) {
  s = FishState();
  s.rng = seed ? seed : 0x7654321u;
  s.phase = FISH_IDLE;
}

inline uint8_t fishResultForReaction(uint32_t reactMs) {
  if (reactMs <= FISH_RARE_MS) return FISHRES_RARE;
  if (reactMs <= FISH_MEDIUM_MS) return FISHRES_MEDIUM;
  return FISHRES_SMALL;
}

inline uint8_t fishPoints(uint8_t result) {
  switch (result) {
    case FISHRES_RARE: return 4;
    case FISHRES_MEDIUM: return 2;
    case FISHRES_SMALL: return 1;
    default: return 0;
  }
}

inline void fishEnterResult(FishState &s, uint8_t result) {
  s.phase = FISH_RESULT;
  s.result = result;
  s.phaseMs = 0;
  s.score += fishPoints(result);
}

inline bool fishCast(FishState &s) {
  if (s.phase != FISH_IDLE || s.casts >= FISH_CASTS) return false;
  s.casts++;
  s.phase = FISH_WAIT;
  s.phaseMs = 0;
  s.result = FISHRES_NONE;
  s.waitMs = FISH_WAIT_MIN_MS + fishRand(s) % (FISH_WAIT_MAX_MS - FISH_WAIT_MIN_MS + 1);
  return true;
}

// A tap: casts when idle, ruins the cast when too early, hooks the fish on a bite.
inline void fishTap(FishState &s) {
  if (s.phase == FISH_IDLE) fishCast(s);
  else if (s.phase == FISH_WAIT) fishEnterResult(s, FISHRES_EARLY);
  else if (s.phase == FISH_BITE) {
    s.reactMs = (uint16_t)(s.phaseMs > 0xFFFFu ? 0xFFFFu : s.phaseMs);
    fishEnterResult(s, fishResultForReaction(s.phaseMs));
  }
}

// Advances time. Returns true when the bite starts during this step (play the cue).
// The excess over the wait time carries into the bite phase so the reaction time
// stays exact even with coarse frame steps.
inline bool fishStep(FishState &s, uint32_t dtMs) {
  bool bite = false;
  s.phaseMs += dtMs;
  if (s.phase == FISH_WAIT && s.phaseMs >= s.waitMs) {
    s.phaseMs -= s.waitMs;
    s.phase = FISH_BITE;
    bite = true;
  }
  if (s.phase == FISH_BITE && s.phaseMs >= FISH_REACT_WINDOW_MS) fishEnterResult(s, FISHRES_AWAY);
  if (s.phase == FISH_RESULT && s.phaseMs >= FISH_RESULT_MS) {
    s.phase = s.casts >= FISH_CASTS ? FISH_DONE : FISH_IDLE;
    s.phaseMs = 0;
  }
  return bite;
}
