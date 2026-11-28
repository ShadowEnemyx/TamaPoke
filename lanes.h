#pragma once
#include <stdint.h>

// Pure logic of the lanes minigame (no hardware): the pet stands in one of three
// lanes, rows of obstacles scroll down, the player changes lane or raises a short
// shield. A shield raised just before an obstacle arrives parries it for bonus points.

#define LANES_COUNT 3
#define LANES_ROUND_MS 20000
#define LANES_MAX_ROWS 6
#define LANES_TOP_Y 96          // rows appear here
#define LANES_HIT_Y 350         // rows reach the pet here
#define LANES_SHIELD_MS 450     // shield stays up this long
#define LANES_PARRY_MS 200      // an obstacle arriving within this time after raising is parried
#define LANES_COOLDOWN_MS 800   // from raising until the shield can be raised again
#define LANES_STUN_MS 600
#define LANES_SUBSTEP_MS 16

enum : uint8_t {
  LANE_EV_DODGE = 1, LANE_EV_BLOCK = 2, LANE_EV_PARRY = 4, LANE_EV_CRASH = 8
};

struct LaneRow {
  int32_t yq;       // y in 1/256 px
  uint8_t mask;     // lanes holding an obstacle (never all three)
  uint8_t safe;     // a lane that is guaranteed free (used by the tests' bot)
  bool active;
};

struct LanesState {
  uint32_t rng;
  uint32_t elapsedMs;
  int16_t spawnInMs;
  uint16_t shieldLeftMs, cooldownMs, shieldAgeMs, stunMs;
  uint8_t lane;
  uint8_t lastSafe;
  uint16_t score;
  uint8_t crashes;
  bool done;
  LaneRow rows[LANES_MAX_ROWS];
};

inline uint32_t lanesRand(LanesState &s) {
  uint32_t x = s.rng ? s.rng : 0x9E3779B9u;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  s.rng = x;
  return x;
}

inline void lanesInit(LanesState &s, uint32_t seed) {
  s = LanesState();
  s.rng = seed ? seed : 0x1234567u;
  s.lane = 1;
  s.lastSafe = 1;
  s.spawnInMs = 500;
  for (uint8_t i = 0; i < LANES_MAX_ROWS; i++) s.rows[i].active = false;
}

// Scroll speed in px/s: starts at 200 and ramps to 310 over the round.
inline int32_t lanesSpeed(uint32_t elapsedMs) {
  if (elapsedMs > LANES_ROUND_MS) elapsedMs = LANES_ROUND_MS;
  return 200 + (int32_t)(110u * elapsedMs / LANES_ROUND_MS);
}

// Time between two rows in ms: 950 ramping down to 600.
inline int16_t lanesSpawnInterval(uint32_t elapsedMs) {
  if (elapsedMs > LANES_ROUND_MS) elapsedMs = LANES_ROUND_MS;
  return (int16_t)(950 - (int32_t)(350u * elapsedMs / LANES_ROUND_MS));
}

inline bool lanesStunned(const LanesState &s) { return s.stunMs > 0; }
inline bool lanesShieldUp(const LanesState &s) { return s.shieldLeftMs > 0; }

inline bool lanesMove(LanesState &s, int dir) {
  if (s.done || s.stunMs) return false;
  int n = (int)s.lane + (dir > 0 ? 1 : -1);
  if (n < 0 || n >= LANES_COUNT) return false;
  s.lane = (uint8_t)n;
  return true;
}

inline bool lanesMoveTo(LanesState &s, uint8_t lane) {
  if (s.done || s.stunMs || lane >= LANES_COUNT || lane == s.lane) return false;
  s.lane = lane;
  return true;
}

inline bool lanesShield(LanesState &s) {
  if (s.done || s.stunMs || s.cooldownMs) return false;
  s.shieldLeftMs = LANES_SHIELD_MS;
  s.cooldownMs = LANES_COOLDOWN_MS;
  s.shieldAgeMs = 0;
  return true;
}

// Every row keeps at least one lane free, and its free lane is never more than
// one lane away from the previous row's free lane, so a pattern is always
// dodgeable with single lane changes.
inline void lanesSpawnRow(LanesState &s) {
  for (uint8_t i = 0; i < LANES_MAX_ROWS; i++) {
    if (s.rows[i].active) continue;
    int safe = (int)s.lastSafe + (int)(lanesRand(s) % 3) - 1;
    if (safe < 0) safe = 0;
    if (safe >= LANES_COUNT) safe = LANES_COUNT - 1;
    uint8_t others[2];
    uint8_t n = 0;
    for (uint8_t l = 0; l < LANES_COUNT; l++)
      if (l != safe) others[n++] = l;
    uint8_t mask;
    uint32_t r = lanesRand(s) % 4;
    if (r == 0) mask = (uint8_t)(1u << others[0]);
    else if (r == 1) mask = (uint8_t)(1u << others[1]);
    else mask = (uint8_t)((1u << others[0]) | (1u << others[1]));
    s.rows[i].yq = (int32_t)LANES_TOP_Y << 8;
    s.rows[i].mask = mask;
    s.rows[i].safe = (uint8_t)safe;
    s.rows[i].active = true;
    s.lastSafe = (uint8_t)safe;
    return;
  }
}

inline uint8_t lanesResolveRow(LanesState &s, const LaneRow &row) {
  if (!(row.mask & (1u << s.lane))) {
    s.score += 1;
    return LANE_EV_DODGE;
  }
  if (s.shieldLeftMs) {
    if (s.shieldAgeMs <= LANES_PARRY_MS) {
      s.score += 3;
      return LANE_EV_PARRY;
    }
    s.score += 1;
    return LANE_EV_BLOCK;
  }
  s.stunMs = LANES_STUN_MS;
  s.shieldLeftMs = 0;
  if (s.crashes < 255) s.crashes++;
  return LANE_EV_CRASH;
}

inline uint16_t lanesSub(uint16_t v, uint16_t d) { return v > d ? (uint16_t)(v - d) : (uint16_t)0; }

inline uint8_t lanesStepOnce(LanesState &s, uint16_t dtMs) {
  uint8_t events = 0;
  s.elapsedMs += dtMs;
  s.stunMs = lanesSub(s.stunMs, dtMs);
  s.shieldLeftMs = lanesSub(s.shieldLeftMs, dtMs);
  s.cooldownMs = lanesSub(s.cooldownMs, dtMs);
  if (s.shieldAgeMs < 60000) s.shieldAgeMs += dtMs;
  s.spawnInMs -= (int16_t)dtMs;
  if (s.spawnInMs <= 0 && s.elapsedMs < LANES_ROUND_MS - 1000) {
    lanesSpawnRow(s);
    s.spawnInMs = (int16_t)(s.spawnInMs + lanesSpawnInterval(s.elapsedMs));
  }
  int32_t dyq = lanesSpeed(s.elapsedMs) * (int32_t)dtMs * 256 / 1000;
  for (uint8_t i = 0; i < LANES_MAX_ROWS; i++) {
    LaneRow &row = s.rows[i];
    if (!row.active) continue;
    int32_t before = row.yq;
    row.yq += dyq;
    if (before < ((int32_t)LANES_HIT_Y << 8) && row.yq >= ((int32_t)LANES_HIT_Y << 8)) events |= lanesResolveRow(s, row);
    if (row.yq > (int32_t)470 << 8) row.active = false;
  }
  if (s.elapsedMs >= LANES_ROUND_MS) s.done = true;
  return events;
}

// Advances the game by dtMs in small fixed steps; returns the LANE_EV_* bits seen.
inline uint8_t lanesStep(LanesState &s, uint32_t dtMs) {
  uint8_t events = 0;
  while (dtMs > 0 && !s.done) {
    uint16_t d = dtMs > LANES_SUBSTEP_MS ? (uint16_t)LANES_SUBSTEP_MS : (uint16_t)dtMs;
    events |= lanesStepOnce(s, d);
    dtMs -= d;
  }
  return events;
}
