#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "i18n.h"
#include "nav_ui.h"
#include "pet.h"

// Pure logic of the Adventure badge and hub (no hardware): which pages exist, the
// destination table, the badge state and its text, the trip chips and the layout
// rows. Drawing and touch handling stay in the sketch. The UI calls the feature
// "Adventure"; code and saved fields keep the "expedition" names.

// ---- pages ----
// One page per destination, then TRIP (only while away or ready), BAG and JOURNAL.
enum : uint8_t { ADV_PAGE_DEST = 0, ADV_PAGE_TRIP, ADV_PAGE_BAG, ADV_PAGE_JOURNAL };
#define ADV_DEST_COUNT EXPEDITION_SITE_COUNT
#define ADV_PAGE_MAX (ADV_DEST_COUNT + 3)
#define ADV_PAGE_NONE 0xFF

struct AdvPage {
  uint8_t kind;  // ADV_PAGE_*
  uint8_t site;  // ExpeditionSite for ADV_PAGE_DEST, else 0
};

inline uint8_t adventurePageCount(bool tripVisible) {
  return (uint8_t)(ADV_DEST_COUNT + (tripVisible ? 3 : 2));
}

// The page at an index (clamped to the last page).
inline AdvPage adventurePageAt(bool tripVisible, uint8_t index) {
  uint8_t count = adventurePageCount(tripVisible);
  if (index >= count) index = (uint8_t)(count - 1);
  if (index < ADV_DEST_COUNT) return { ADV_PAGE_DEST, index };
  uint8_t k = (uint8_t)(index - ADV_DEST_COUNT);
  if (!tripVisible) k++;  // no TRIP page: BAG and JOURNAL move up
  return { (uint8_t)(ADV_PAGE_TRIP + k), 0 };
}

// Index of the TRIP page, or ADV_PAGE_NONE when it does not exist.
inline uint8_t adventureTripPageIndex(bool tripVisible) {
  return tripVisible ? (uint8_t)ADV_DEST_COUNT : (uint8_t)ADV_PAGE_NONE;
}

// Page the hub opens on: the TRIP page while away or ready; otherwise the page the hub
// was left on (when that page still exists) or the first destination.
inline uint8_t adventureOpenPage(uint8_t lastPage, bool tripVisible) {
  if (tripVisible) return adventureTripPageIndex(true);
  if (lastPage == ADV_PAGE_NONE || lastPage >= adventurePageCount(false)) return 0;
  return lastPage;
}

// Keeps the same page selected when the TRIP page appears (a trip starts) or disappears
// (the trip is claimed): the pages after it shift by one; the TRIP page itself falls back
// to the first destination.
inline uint8_t adventureRemapPage(uint8_t page, bool wasTripVisible, bool tripVisible) {
  if (wasTripVisible == tripVisible) return page;
  if (tripVisible) return page >= ADV_DEST_COUNT ? (uint8_t)(page + 1) : page;
  if (page == ADV_DEST_COUNT) return 0;
  return page > ADV_DEST_COUNT ? (uint8_t)(page - 1) : page;
}

inline bool adventureTripVisible(const Pet &p, uint32_t nowEpoch) {
  return p.expeditionActive(nowEpoch) || p.expeditionReady(nowEpoch);
}

// ---- destinations ----
#define ADV_BIOME_COAST 1
#define ADV_BIOME_FOREST 2
#define ADV_BIOME_VOLCANO 3
#define ADV_FINDS_MAX 4

struct AdvDest {
  uint8_t site;                  // ExpeditionSite
  uint8_t biome;                 // drawScene biome used as the backdrop
  StrId name;
  uint8_t finds[ADV_FINDS_MAX];  // ExpeditionItem kinds this place can give (never the exact result)
  uint8_t findCount;
};

// The kinds mirror the reward tables of Pet::expeditionRewardFor.
static const AdvDest ADV_DEST[ADV_DEST_COUNT] = {
  { EXP_SITE_COAST, ADV_BIOME_COAST, S_EXP_COAST, { EXP_ITEM_ENERGY, EXP_ITEM_CARE, EXP_ITEM_SNACK, 0 }, 3 },
  { EXP_SITE_VOLCANO, ADV_BIOME_VOLCANO, S_EXP_VOLCANO, { EXP_ITEM_TRAIN, EXP_ITEM_CARE, EXP_ITEM_SNACK, EXP_ITEM_ENERGY }, 4 },
  { EXP_SITE_FOREST, ADV_BIOME_FOREST, S_EXP_FOREST, { EXP_ITEM_CARE, EXP_ITEM_SNACK, EXP_ITEM_ENERGY, 0 }, 3 },
};

// Destination of a site id (the first one for an unknown id).
inline const AdvDest &adventureDest(uint8_t site) {
  for (uint8_t i = 0; i < ADV_DEST_COUNT; i++)
    if (ADV_DEST[i].site == site) return ADV_DEST[i];
  return ADV_DEST[0];
}

// ---- trip chips ----
#define ADV_CHIP_COUNT 3
static const uint8_t ADV_CHIP_MINUTES[ADV_CHIP_COUNT] = { 15, 30, 60 };
static const StrId ADV_CHIP_LABEL[ADV_CHIP_COUNT] = { S_EXP_15, S_EXP_30, S_EXP_60 };

// Bit i = chip i can start a trip right now (the single rule is Pet::canStartExpedition).
inline uint8_t adventureChipMask(const Pet &p, uint32_t nowEpoch) {
  uint8_t m = 0;
  for (uint8_t i = 0; i < ADV_CHIP_COUNT; i++)
    if (p.canStartExpedition(ADV_CHIP_MINUTES[i], nowEpoch)) m |= (uint8_t)(1 << i);
  return m;
}

// Keeps the selected chip when it can start; otherwise the longest chip that can; with
// none available the selection stays (the GO button is disabled anyway).
inline uint8_t adventureChipPick(uint8_t selected, uint8_t mask) {
  if (selected < ADV_CHIP_COUNT && (mask & (1 << selected))) return selected;
  for (int i = ADV_CHIP_COUNT - 1; i >= 0; i--)
    if (mask & (1 << i)) return (uint8_t)i;
  return selected < ADV_CHIP_COUNT ? selected : 0;
}

// Why the GO button is disabled (ADV_GO_OK when the trip can start).
enum : uint8_t {
  ADV_GO_OK = 0, ADV_GO_AWAY, ADV_GO_READY, ADV_GO_SLEEPING, ADV_GO_BAG_FULL, ADV_GO_NEED_ENERGY, ADV_GO_BLOCKED
};

inline uint8_t adventureGoReason(const Pet &p, uint8_t minutes, uint32_t nowEpoch) {
  if (p.canStartExpedition(minutes, nowEpoch)) return ADV_GO_OK;
  if (p.expeditionActive(nowEpoch)) return ADV_GO_AWAY;
  if (p.expeditionReady(nowEpoch)) return ADV_GO_READY;
  if (p.isEgg() || p.ceremony != CER_NONE) return ADV_GO_BLOCKED;
  if (p.sleeping) return ADV_GO_SLEEPING;
  if (p.expeditionInventoryFull()) return ADV_GO_BAG_FULL;
  if (p.energy < Pet::expeditionEnergyCost(minutes)) return ADV_GO_NEED_ENERGY;
  return ADV_GO_BLOCKED;
}

// ---- badge ----
enum : uint8_t { ADV_BADGE_HIDDEN = 0, ADV_BADGE_IDLE, ADV_BADGE_AWAY, ADV_BADGE_READY };

// overlayOpen: a menu, dialog or other screen element owns the main screen right now.
inline uint8_t adventureBadgeState(const Pet &p, uint32_t nowEpoch, bool overlayOpen) {
  if (overlayOpen || p.isEgg() || p.ceremony != CER_NONE) return ADV_BADGE_HIDDEN;
  if (p.expeditionReady(nowEpoch)) return ADV_BADGE_READY;
  if (p.expeditionActive(nowEpoch)) return ADV_BADGE_AWAY;
  return ADV_BADGE_IDLE;
}

// Time left as "12:34" (under 20 minutes) or "45m" (rounded up) so it fits the badge.
inline void adventureTimeLeftText(char *buf, size_t n, uint32_t secondsLeft) {
  if (secondsLeft >= 20UL * 60UL) snprintf(buf, n, "%um", (unsigned)((secondsLeft + 59UL) / 60UL));
  else snprintf(buf, n, "%02u:%02u", (unsigned)(secondsLeft / 60UL), (unsigned)(secondsLeft % 60UL));
}

inline uint32_t adventureSecondsLeft(const Pet &p, uint32_t nowEpoch) {
  return p.expeditionEndEpoch > nowEpoch ? p.expeditionEndEpoch - nowEpoch : 0;
}

// Trip progress 0..1000 (0 when no trip runs; 1000 once the timer is done).
inline uint16_t adventureProgressPermille(const Pet &p, uint32_t nowEpoch) {
  uint32_t total = (uint32_t)p.expeditionMinutes * 60UL;
  if (!p.expeditionEndEpoch || !total) return 0;
  uint32_t left = adventureSecondsLeft(p, nowEpoch);
  if (left == 0) return 1000;
  if (left >= total) return 0;
  return (uint16_t)((total - left) * 1000UL / total);
}

// Soft bounce of the chest on the ready badge: a short hop (0..3 px) every 1.6 s.
inline uint8_t adventureBounce(uint32_t nowMs) {
  static const uint8_t HOP[8] = { 0, 2, 3, 3, 2, 1, 0, 0 };
  uint32_t phase = nowMs % 1600UL;
  return phase < 640UL ? HOP[phase / 80UL] : 0;
}

// ---- trip on the main screen ----
// Biome of the main-screen scenery: the destination while a trip is away or waiting to be
// claimed, otherwise the home biome the caller passes (0 for an egg).
inline uint8_t adventureSceneBiome(const Pet &p, uint8_t homeBiome) {
  if (p.isEgg() || !p.expeditionEndEpoch || p.expeditionSite >= EXPEDITION_SITE_COUNT) return homeBiome;
  return adventureDest(p.expeditionSite).biome;
}

// The pet explores (busier idle behaviour, emotes) only while the trip timer runs.
inline bool adventureAway(const Pet &p, uint32_t nowEpoch) {
  return !p.isEgg() && p.expeditionActive(nowEpoch);
}

// Explore emotes (drawn next to the mood emotes of PetVoice, whose ids stay below these).
enum : uint8_t { EMOTE_QUESTION = 10, EMOTE_EXCLAIM, EMOTE_SPARKLE };
inline uint8_t adventureEmoteKind(uint32_t roll) {
  return (uint8_t)(EMOTE_QUESTION + roll % 3);
}
// Pause until the next explore emote: 5 to 10.9 s.
inline uint32_t adventureEmoteDelayMs(uint32_t roll) {
  return 5000UL + roll % 6000UL;
}

// The reward icon floats up once in the last ADV_PICKUP_LEAD_S seconds of a running trip.
#define ADV_PICKUP_LEAD_S 45
#define ADV_PICKUP_MS 1800
#define ADV_PICKUP_RISE_PX 60
inline bool adventurePickupDue(const Pet &p, uint32_t nowEpoch) {
  if (!p.expeditionActive(nowEpoch) || p.expeditionRewardItem >= EXP_ITEM_COUNT) return false;
  return adventureSecondsLeft(p, nowEpoch) <= ADV_PICKUP_LEAD_S;
}
// How far the icon has risen after elapsedMs (0..ADV_PICKUP_RISE_PX, easing out).
inline uint8_t adventurePickupRise(uint32_t elapsedMs) {
  if (elapsedMs >= ADV_PICKUP_MS) return ADV_PICKUP_RISE_PX;
  uint32_t p = elapsedMs * 1000UL / ADV_PICKUP_MS;
  uint32_t inv = 1000UL - p;
  uint32_t eased = 1000UL - inv * inv / 1000UL;
  return (uint8_t)(ADV_PICKUP_RISE_PX * eased / 1000UL);
}

// ---- layout ----
struct AdvRect {
  int16_t x, y, w, h;
};

inline bool advRectHit(const AdvRect &r, int x, int y) {
  return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
}

// Badge: a parallelogram tab, its top edge shifted right by ADV_BADGE_SKEW so the left side
// follows the curve of the round panel. Bottom-left corner (ADV_BADGE_X, ADV_BADGE_Y + H);
// the top edge sits just below the battery (y 12..23) and above the name row (y 52).
#define ADV_BADGE_X 132
#define ADV_BADGE_Y 26
#define ADV_BADGE_W 88
#define ADV_BADGE_H 22
#define ADV_BADGE_SKEW 8
// Touch target: much larger than the drawn tab (the area has no other action).
static const AdvRect ADV_BADGE_HIT = { 96, 6, 140, 56 };

// True when the point lies inside the round panel with the given margin.
inline bool advInsideCircle(int x, int y, int r) {
  int dx = x - 233, dy = y - 233;
  return dx * dx + dy * dy <= r * r;
}

// Page element rows (shared by drawing and touch handling). Everything stays inside the
// circle of radius 228 around (233, 233) and above the pager dots (y 372).
enum : uint8_t { ADV_D_NAME = 0, ADV_D_FINDS, ADV_D_CHIP0, ADV_D_CHIP1, ADV_D_CHIP2, ADV_D_GO, ADV_D_HINT, ADV_D_COUNT };
static const AdvRect ADV_RECTS_DEST[ADV_D_COUNT] = {
  { 133, 34, 200, 34 },   // place name ribbon
  { 113, 80, 240, 48 },   // find icons
  { 66, 142, 104, 60 },   // chips
  { 181, 142, 104, 60 },
  { 296, 142, 104, 60 },
  { 133, 218, 200, 60 },  // GO
  { 83, 290, 300, 26 },   // why GO is disabled
};

enum : uint8_t { ADV_T_NAME = 0, ADV_T_TIME, ADV_T_PATH, ADV_T_WALK, ADV_T_CLAIM, ADV_T_NOTE, ADV_T_COUNT };
static const AdvRect ADV_RECTS_TRIP[ADV_T_COUNT] = {
  { 133, 34, 200, 34 },   // place name ribbon
  { 143, 78, 180, 44 },   // time left
  { 70, 138, 326, 64 },   // path with the pet marker
  { 93, 214, 280, 26 },   // walk bonus line
  { 133, 252, 200, 60 },  // CLAIM (ready only)
  { 83, 322, 300, 26 },   // note under CLAIM
};

enum : uint8_t { ADV_B_TITLE = 0, ADV_B_TILE0, ADV_B_TILE1, ADV_B_TILE2, ADV_B_TILE3, ADV_B_COUNT };
static const AdvRect ADV_RECTS_BAG[ADV_B_COUNT] = {
  { 133, 34, 200, 34 },   // title
  { 62, 88, 168, 92 },    // snack, energy / care, train
  { 236, 88, 168, 92 },
  { 62, 188, 168, 92 },
  { 236, 188, 168, 92 },
};

enum : uint8_t {
  ADV_J_TITLE = 0, ADV_J_TODAY, ADV_J_TOTAL, ADV_J_RANK, ADV_J_BONUS,
  ADV_J_GOAL0, ADV_J_GOAL1, ADV_J_GOAL2, ADV_J_SEALS, ADV_J_SEAL0, ADV_J_SEAL1, ADV_J_SEAL2, ADV_J_COUNT
};
static const AdvRect ADV_RECTS_JOURNAL[ADV_J_COUNT] = {
  { 133, 30, 200, 26 },   // title
  { 80, 70, 148, 42 },    // steps today
  { 238, 70, 148, 42 },   // steps total
  { 103, 120, 260, 20 },  // trail rank
  { 73, 144, 320, 12 },   // shiny luck and catch bonus
  { 70, 164, 326, 28 },   // daily step goals
  { 70, 198, 326, 28 },
  { 70, 232, 326, 28 },
  { 133, 272, 200, 12 },  // seals label
  { 82, 288, 94, 36 },    // coast, volcano, forest
  { 186, 288, 94, 36 },
  { 290, 288, 94, 36 },
};

// Pager row (the settings/picker pager): previous / close / next.
static const AdvRect ADV_NAV_PREV = { 126, 392, 56, 44 };
static const AdvRect ADV_NAV_CLOSE = { 190, 392, 86, 44 };
static const AdvRect ADV_NAV_NEXT = { 284, 392, 56, 44 };
#define ADV_DOTS_Y 372

// A tap in the bottom row (same zones as the picker): -1 previous page, +1 next page,
// 0 close, 2 none.
inline int advNavHit(int x, int y) {
  if (y < 388) return 2;
  if (x < 190) return -1;
  if (x >= 276) return 1;
  return 0;
}

// Largest text size (2 or 1) at which `chars` characters (6 px per size step) fit in widthPx.
inline uint8_t advFitSize(int chars, int widthPx) {
  return chars * 12 <= widthPx ? 2 : 1;
}
