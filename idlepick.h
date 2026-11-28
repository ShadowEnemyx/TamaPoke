#pragma once
#include <stdint.h>

// Pure choice of the pet's next idle action (no hardware).
// The action ids equal the PMD_* values of sdmon.h (static_assert in the sketch).
enum : uint8_t {
  IDLEACT_POSE = 7, IDLEACT_HOP = 8, IDLEACT_NOD = 9, IDLEACT_BREATH = 10, IDLEACT_SIT = 11
};
enum : uint8_t { IDLE_STAY = 0, IDLE_WALK = 1, IDLE_GESTURE = 2 };
#define IDLE_WALK_BIT (1u << 15)  // in availMask: the sprite has a walk animation

struct IdleInput {
  uint8_t fullness, joy, energy, hygiene;
  bool night;
  bool explore = false;  // on an Adventure: walk around, sniff (nod), hop and pose more, stand still less
};

struct IdlePick {
  uint8_t kind;      // IDLE_*
  uint8_t act;       // PMD action for IDLE_GESTURE
  uint16_t holdMs;   // pause for IDLE_STAY
  bool slow;         // walk slowly (tired/hungry/sad)
};

static inline uint32_t idleMix(uint32_t &s) {
  s ^= s << 13; s ^= s >> 17; s ^= s << 5;
  return s;
}

// availMask: bit n = PMD action n exists, plus IDLE_WALK_BIT. Any seed is valid.
static inline IdlePick idlePick(const IdleInput &in, uint16_t availMask, uint32_t seed) {
  uint32_t s = seed * 2654435761u + 0x9E3779B9u;
  idleMix(s); idleMix(s);
  uint8_t low = in.fullness < in.joy ? in.fullness : in.joy;
  if (in.energy < low) low = in.energy;
  if (in.hygiene < low) low = in.hygiene;
  bool happy = in.joy >= 70 && low >= 40;
  bool tired = in.energy < 30;
  bool down = in.fullness < 30 || in.joy < 30 || in.hygiene < 25;

  // weights: stay, walk, pose, hop, nod, breath, sit
  int w[7] = { 30, 25, 8, 6, 10, 12, 5 };
  if (happy) { w[0] -= 15; w[1] += 15; w[2] += 10; w[3] += 10; }
  if (tired) { w[1] = w[1] * 3 / 10; w[2] = 0; w[3] = 0; w[5] += 20; w[6] += 20; }
  if (down)  { w[0] += 10; w[1] = w[1] * 4 / 10; w[2] = 0; w[3] = 0; w[5] += 10; }
  if (in.night) w[1] = w[1] * 3 / 10;
  if (in.explore) {  // after the mood: a tired pet still explores, only less eagerly
    w[0] /= 4;
    w[1] = w[1] * 2 + 20;
    w[4] += 14;
    if (!tired && !down) { w[2] += 8; w[3] += 10; }
    w[5] /= 2;
    w[6] = 0;
  }

  static const uint8_t ACT[7] = { 0, 0, IDLEACT_POSE, IDLEACT_HOP, IDLEACT_NOD, IDLEACT_BREATH, IDLEACT_SIT };
  if (!(availMask & IDLE_WALK_BIT)) w[1] = 0;
  for (int i = 2; i < 7; i++)
    if (!(availMask & (1u << ACT[i]))) w[i] = 0;

  int total = 0;
  for (int i = 0; i < 7; i++) total += w[i];
  int r = (int)(idleMix(s) % (uint32_t)total);  // w[0] > 0 keeps total > 0
  int k = 0;
  while (k < 6 && r >= w[k]) { r -= w[k]; k++; }

  IdlePick p = { IDLE_STAY, 0, 0, tired || down };
  uint32_t hold = 2000 + idleMix(s) % 3000;
  if (tired || down) hold = hold * 8 / 5;
  if (in.explore) hold = hold * 2 / 3;
  p.holdMs = (uint16_t)hold;
  if (k == 1) p.kind = IDLE_WALK;
  else if (k >= 2) { p.kind = IDLE_GESTURE; p.act = ACT[k]; }
  return p;
}
