#pragma once
#include <stdint.h>

// Scenery residents: a small wild Pokemon that wanders in the background of the
// main screen. Set to 0 to compile the whole feature out (see the marked
// SCENE_RESIDENTS blocks in TamaPoke.ino).
#define SCENE_RESIDENTS 1

struct ResidentSpec {
  uint16_t dex;
  bool fly;  // hovers above the ground line instead of walking on it
};

// Candidates per biome (0 meadow .. 6 graveyard) for day and night. Every pack
// is <= ~165 KB so one resident stays well inside the PSRAM budget.
static const ResidentSpec RES_DAY[7][3] = {
  { {16, true}, {19, false}, {161, false} },   // meadow: Pidgey, Rattata, Sentret
  { {278, true}, {98, false}, {222, false} },  // beach: Wingull, Krabby, Corsola
  { {10, false}, {13, false}, {43, false} },   // forest: Caterpie, Weedle, Oddish
  { {218, false}, {322, false}, {240, false} },  // volcano: Slugma, Numel, Magby
  { {74, false}, {66, false}, {27, false} },   // mountain: Geodude, Machop, Sandshrew
  { {220, false}, {361, false}, {86, false} },  // snow: Swinub, Snorunt, Seel
  { {353, true}, {355, true}, {200, true} },   // graveyard: Shuppet, Duskull, Misdreavus
};
static const ResidentSpec RES_NIGHT[7][3] = {
  { {163, false}, {164, false}, {19, false} },  // meadow: Hoothoot, Noctowl, Rattata
  { {98, false}, {222, false}, {79, false} },   // beach: Krabby, Corsola, Slowpoke
  { {43, false}, {48, false}, {167, false} },   // forest: Oddish, Venonat, Spinarak
  { {218, false}, {322, false}, {240, false} },  // volcano: Slugma, Numel, Magby
  { {41, true}, {74, false}, {66, false} },     // mountain: Zubat, Geodude, Machop
  { {361, false}, {220, false}, {86, false} },  // snow: Snorunt, Swinub, Seel
  { {355, true}, {353, true}, {200, true} },    // graveyard: Duskull, Shuppet, Misdreavus
};

// Picks a resident dex number (0 = none). Starts at a seed-dependent candidate and
// takes the first one that is not `avoidDex` (the pet) and for which avail(dex) is true.
static inline uint16_t residentPick(uint8_t biome, bool night, uint32_t seed, uint16_t avoidDex,
                                    bool (*avail)(uint16_t), bool *fly) {
  if (biome > 6) biome = 0;
  const ResidentSpec *c = night ? RES_NIGHT[biome] : RES_DAY[biome];
  for (int i = 0; i < 3; i++) {
    const ResidentSpec &r = c[(seed + i) % 3];
    if (r.dex == avoidDex || (avail && !avail(r.dex))) continue;
    if (fly) *fly = r.fly;
    return r.dex;
  }
  return 0;
}
