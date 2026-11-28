#pragma once
#include <stdint.h>

// Pure logic of the rhythm minigame (no hardware): notes fall down three lanes
// toward a hit line, the player taps the lane when a note is due. All times are
// ms since the round started; the caller passes the time of the touch event, so
// the judgement does not depend on the frame rate.
// There is no music mixer yet: when a background track is added, start it at
// round start (time 0 = the first beat) and use its bpm in rhythmInit.

#define RHY_LANES 3
#define RHY_MAX_NOTES 64
#define RHY_LEADIN_MS 2000
#define RHY_ROUND_MS 30000
#define RHY_LAST_NOTE_MS 28000   // no note is due later than this
#define RHY_FALL_MS 1500         // time a note needs from the top to the hit line
#define RHY_PERFECT_MS 90
#define RHY_GOOD_MS 170
#define RHY_MIN_GAP_STEPS 2      // at least a quarter note between two notes
#define RHY_TAIL_MS 700          // time after the last note before the round ends

enum : uint8_t { RHY_PENDING = 0, RHY_PERFECT, RHY_GOOD, RHY_MISS };
enum : uint8_t { RHY_NONE = 0, RHY_J_PERFECT, RHY_J_GOOD, RHY_J_MISS };

struct RhyNote {
  uint32_t dueMs;
  uint8_t lane;
  uint8_t state;   // RHY_*
};

struct RhythmState {
  uint32_t rng;
  uint16_t bpm;
  uint16_t stepMs;       // one eighth note
  uint8_t count;
  RhyNote notes[RHY_MAX_NOTES];
  uint16_t score;
  uint16_t combo, bestCombo;
  uint8_t perfects, goods, misses;
  uint32_t endMs;
  bool done;
  uint8_t lastJudge;     // RHY_J_* of the most recent judgement
  uint8_t lastLane;
  uint32_t lastJudgeMs;
};

inline uint32_t rhythmRand(RhythmState &s) {
  uint32_t x = s.rng ? s.rng : 0x9E3779B9u;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  s.rng = x;
  return x;
}

// Score multiplier for the current combo: x1, x2 from 10, x3 from 25.
inline uint8_t rhythmMultiplier(uint16_t combo) {
  return (uint8_t)(1 + (combo >= 10) + (combo >= 25));
}

// Seeded pattern: 100-130 bpm, notes on an eighth-note grid, never closer than a
// quarter note, one note at a time (no chords), and never the same lane more than
// twice in a row.
inline void rhythmInit(RhythmState &s, uint32_t seed) {
  s = RhythmState();
  s.rng = seed ? seed : 0x5EED1u;
  s.bpm = (uint16_t)(100 + 10 * (rhythmRand(s) % 4));
  s.stepMs = (uint16_t)(60000u / s.bpm / 2);
  int lastStep = -RHY_MIN_GAP_STEPS;
  uint8_t sameLane = 0, lastLane = 255;
  for (int step = 0; s.count < RHY_MAX_NOTES; step++) {
    uint32_t due = RHY_LEADIN_MS + (uint32_t)step * s.stepMs;
    if (due > RHY_LAST_NOTE_MS) break;
    if (step - lastStep < RHY_MIN_GAP_STEPS) continue;
    uint32_t chance = (step % 2 == 0) ? 70 : 28;
    if (rhythmRand(s) % 100 >= chance) continue;
    uint8_t lane = (uint8_t)(rhythmRand(s) % RHY_LANES);
    if (lane == lastLane && sameLane >= 2) lane = (uint8_t)((lane + 1 + rhythmRand(s) % (RHY_LANES - 1)) % RHY_LANES);
    sameLane = (lane == lastLane) ? (uint8_t)(sameLane + 1) : (uint8_t)1;
    lastLane = lane;
    lastStep = step;
    s.notes[s.count].dueMs = due;
    s.notes[s.count].lane = lane;
    s.notes[s.count].state = RHY_PENDING;
    s.count++;
  }
  uint32_t end = s.count ? s.notes[s.count - 1].dueMs + RHY_TAIL_MS : RHY_LEADIN_MS + RHY_TAIL_MS;
  s.endMs = end > RHY_ROUND_MS ? RHY_ROUND_MS : end;
}

inline uint32_t rhythmAbsDiff(uint32_t a, uint32_t b) { return a > b ? a - b : b - a; }

// Judges a tap in `lane` at time tMs: the pending note of that lane closest to its
// due time within the good window is hit. Returns RHY_NONE for a stray tap.
inline uint8_t rhythmTap(RhythmState &s, uint8_t lane, uint32_t tMs) {
  if (s.done || lane >= RHY_LANES) return RHY_NONE;
  int best = -1;
  uint32_t bestDiff = RHY_GOOD_MS + 1;
  for (uint8_t i = 0; i < s.count; i++) {
    if (s.notes[i].state != RHY_PENDING || s.notes[i].lane != lane) continue;
    uint32_t diff = rhythmAbsDiff(tMs, s.notes[i].dueMs);
    if (diff < bestDiff) {
      bestDiff = diff;
      best = i;
    }
  }
  if (best < 0) return RHY_NONE;
  bool perfect = bestDiff <= RHY_PERFECT_MS;
  s.notes[best].state = perfect ? RHY_PERFECT : RHY_GOOD;
  s.score = (uint16_t)(s.score + (perfect ? 2 : 1) * rhythmMultiplier(s.combo));
  s.combo++;
  if (s.combo > s.bestCombo) s.bestCombo = s.combo;
  if (perfect) s.perfects++;
  else s.goods++;
  s.lastJudge = perfect ? RHY_J_PERFECT : RHY_J_GOOD;
  s.lastLane = lane;
  s.lastJudgeMs = tMs;
  return s.lastJudge;
}

// Marks notes whose good window has passed as missed; ends the round. Returns the
// number of new misses.
inline uint8_t rhythmStep(RhythmState &s, uint32_t nowMs) {
  uint8_t newMisses = 0;
  for (uint8_t i = 0; i < s.count; i++) {
    if (s.notes[i].state == RHY_PENDING && nowMs > s.notes[i].dueMs + RHY_GOOD_MS) {
      s.notes[i].state = RHY_MISS;
      s.combo = 0;
      if (s.misses < 255) s.misses++;
      newMisses++;
      s.lastJudge = RHY_J_MISS;
      s.lastLane = s.notes[i].lane;
      s.lastJudgeMs = nowMs;
    }
  }
  if (nowMs >= s.endMs) s.done = true;
  return newMisses;
}
