#include "species_chirp.h"

#include "dex.h"

#define CHIRP_MIN_HZ 140
#define CHIRP_MAX_HZ 2600
#define CHIRP_MAX_TOTAL_MS 680

enum ChirpGesture : uint8_t {
  GESTURE_SOFT = 0,  // Normal, Grass: soft triangles
  GESTURE_TRILL,     // Electric, Bug: fast zigzag with vibrato
  GESTURE_FALL,      // Water, Ghost: falling glides
  GESTURE_RISE,      // Flying, Fairy, Psychic: rising chirps
  GESTURE_RASP,      // Rock, Ground, Steel, Fighting: noise burst, rough tone
  GESTURE_GROWL,     // Fire, Dragon: low growl with vibrato
  GESTURE_WARBLE,    // Poison, Dark: wobbling tones
  GESTURE_BELL,      // Ice: short, bright bell tones
};

struct GestureDef {
  uint8_t noteMs;         // base length of a note
  int8_t slidePct;        // glide as percent of the frequency (negative = falling)
  uint8_t vibratoPct;     // vibrato depth as percent of the frequency
  uint8_t vibratoRate;    // Hz
  uint8_t waveA, waveB;
  uint8_t noiseOnset;     // length of the noise burst in ms, 0 = none
  uint8_t patterns[2];    // indices into CONTOURS
};

static const GestureDef GESTURES[] = {
  /* SOFT   */ { 70,   6,  0,  0, CHIRP_TRI,    CHIRP_SOFT,   0, {0, 3} },
  /* TRILL  */ { 44,   4,  7, 18, CHIRP_SQUARE, CHIRP_TRI,    0, {4, 3} },
  /* FALL   */ { 78, -14,  3,  5, CHIRP_SOFT,   CHIRP_TRI,    0, {2, 1} },
  /* RISE   */ { 56,  16,  0,  0, CHIRP_TRI,    CHIRP_SQUARE, 0, {0, 1} },
  /* RASP   */ { 58,  -6,  9, 38, CHIRP_SQUARE, CHIRP_SQUARE, 30, {2, 4} },
  /* GROWL  */ { 72,  -8,  6,  9, CHIRP_SQUARE, CHIRP_SOFT,   0, {2, 1} },
  /* WARBLE */ { 60,   0,  8,  9, CHIRP_SOFT,   CHIRP_TRI,    0, {3, 1} },
  /* BELL   */ { 50,  -4,  2,  6, CHIRP_TRI,    CHIRP_TRI,    0, {0, 4} },
};

// Pitch ratios in percent, for up to 5 notes.
static const uint8_t CONTOURS[5][5] = {
  { 100, 112, 126, 142, 160 },  // rising
  { 100, 126, 150, 126, 100 },  // arch
  { 150, 134, 119, 106,  95 },  // falling
  { 100, 135, 108, 150, 115 },  // zigzag
  { 100, 100, 135, 135, 160 },  // jumps
};

static int clampInt(int v, int lo, int hi) {
  return v < lo ? lo : (v > hi ? hi : v);
}

static int typePitchOffset(uint8_t type) {
  switch (type) {
    case TYPE_ELECTRIC: return 210;
    case TYPE_FIRE: return 105;
    case TYPE_FLYING: return 150;
    case TYPE_FAIRY: return 130;
    case TYPE_ICE: return 170;
    case TYPE_PSYCHIC: return 125;
    case TYPE_WATER: return -35;
    case TYPE_GRASS: return -65;
    case TYPE_BUG: return -85;
    case TYPE_ROCK: return -200;
    case TYPE_GROUND: return -170;
    case TYPE_STEEL: return -130;
    case TYPE_GHOST: return -110;
    case TYPE_DRAGON: return -90;
    default: return 0;
  }
}

static uint8_t gestureForType(uint8_t type) {
  switch (type) {
    case TYPE_ELECTRIC: case TYPE_BUG: return GESTURE_TRILL;
    case TYPE_WATER: case TYPE_GHOST: return GESTURE_FALL;
    case TYPE_FLYING: case TYPE_FAIRY: case TYPE_PSYCHIC: return GESTURE_RISE;
    case TYPE_ROCK: case TYPE_GROUND: case TYPE_STEEL: case TYPE_FIGHTING: return GESTURE_RASP;
    case TYPE_FIRE: case TYPE_DRAGON: return GESTURE_GROWL;
    case TYPE_POISON: case TYPE_DARK: return GESTURE_WARBLE;
    case TYPE_ICE: return GESTURE_BELL;
    default: return GESTURE_SOFT;
  }
}

static uint8_t evolutionStage(int16_t dex) {
  uint8_t stage = 0;
  int16_t cur = dex;
  for (uint8_t guard = 0; guard < 2; guard++) {
    int16_t pre = 0;
    for (int16_t i = 1; i <= DEX_COUNT; i++) {
      if (DEX_TBL[i].evolvesTo == cur) { pre = i; break; }
    }
    if (!pre) break;
    stage++;
    cur = pre;
  }
  return stage;
}

static uint16_t chirpRand(uint16_t &state) {
  state = (uint16_t)(state * 25173u + 13849u);
  return (uint16_t)(state >> 4);
}

bool speciesChirpProfile(int16_t dex, SpeciesChirpProfile *out) {
  if (!out || dex < 1 || dex > DEX_COUNT) return false;

  const DexEntry &entry = DEX_TBL[dex];
  uint16_t rng = (uint16_t)(dex * 2654u + entry.bAtk * 31u + entry.bSpe * 7u + 1u);

  const int bulk = clampInt(entry.bHp + entry.bDef + entry.bAtk, 90, 400);
  const int sizePct = 135 - (bulk - 90) * 80 / 310;   // 135% (small) .. 55% (large)
  const int lengthPct = 75 + (bulk - 90) * 60 / 310;  // 75% (small) .. 135% (large)

  const int total = entry.bHp + entry.bAtk + entry.bDef + entry.bSpe;
  int tier = evolutionStage(dex) + (total >= 300 ? 1 : 0) + (total >= 400 ? 1 : 0);
  if (tier > 2) tier = 2;
  const uint8_t noteCount = (uint8_t)(3 + tier);

  const uint8_t g = gestureForType(entry.type1);
  const GestureDef &def = GESTURES[g];
  // A secondary type tints the gesture slightly: vibrato if the primary type has none.
  const uint8_t g2 = gestureForType(entry.type2);
  const bool borrowVibrato = entry.type2 != TYPE_NONE && def.vibratoPct == 0 && GESTURES[g2].vibratoPct > 0;

  const int base = (430 + entry.bSpe * 3 + typePitchOffset(entry.type1) + typePitchOffset(entry.type2) / 3) * sizePct / 100;
  const uint8_t *contour = CONTOURS[def.patterns[chirpRand(rng) & 1]];

  uint8_t n = 0;
  int totalMs = 0;
  if (def.noiseOnset) {
    out->notes[n++] = { 220, def.noiseOnset, 0, 62, CHIRP_NOISE, 0, 0 };
    totalMs += def.noiseOnset;
  }
  for (uint8_t i = 0; i < noteCount; i++) {
    const bool last = i == noteCount - 1;
    int f = base * contour[i] / 100;
    f = f * (94 + (int)(chirpRand(rng) % 13)) / 100;
    f = clampInt(f, CHIRP_MIN_HZ + 20, CHIRP_MAX_HZ - 20);

    int ms = def.noteMs * lengthPct / 100 + (int)(chirpRand(rng) % 12);
    if (last) ms = ms * 135 / 100;
    ms = clampInt(ms, 30, 200);

    int slide = f * def.slidePct / 100;
    if (last) slide = slide * 3 / 2 - f / 12;  // the last note trails off
    int depth = f * (def.vibratoPct ? def.vibratoPct : (borrowVibrato ? GESTURES[g2].vibratoPct / 2 : 0)) / 100;
    uint8_t rate = def.vibratoPct ? def.vibratoRate : (borrowVibrato ? GESTURES[g2].vibratoRate : 0);
    if (last && depth) depth = depth * 3 / 2;

    // Neither glide nor vibrato may leave the safe frequency window.
    slide = clampInt(f + slide, CHIRP_MIN_HZ, CHIRP_MAX_HZ) - f;
    int room = f - CHIRP_MIN_HZ;
    if (CHIRP_MAX_HZ - f < room) room = CHIRP_MAX_HZ - f;
    if (slide < 0 && f + slide - depth < CHIRP_MIN_HZ) depth = f + slide - CHIRP_MIN_HZ;
    if (slide > 0 && f + slide + depth > CHIRP_MAX_HZ) depth = CHIRP_MAX_HZ - f - slide;
    if (depth > room) depth = room;
    if (depth < 0) depth = 0;

    int vol = 76 + (int)(chirpRand(rng) % 14) + (last ? 6 : 0);
    out->notes[n++] = {
      (uint16_t)f, (uint16_t)ms, (int16_t)slide, (uint8_t)vol,
      (uint8_t)((i & 1) ? def.waveB : def.waveA), (uint16_t)depth, depth ? rate : (uint8_t)0,
    };
    totalMs += ms;
  }

  if (totalMs > CHIRP_MAX_TOTAL_MS) {
    for (uint8_t i = 0; i < n; i++) {
      int ms = out->notes[i].durationMs * CHIRP_MAX_TOTAL_MS / totalMs;
      out->notes[i].durationMs = (uint16_t)(ms < 30 ? 30 : ms);
    }
  }
  out->count = n;
  return true;
}
