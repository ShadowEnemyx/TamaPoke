#pragma once
#include <stdint.h>
#include "audio.h"

// Pure logic of the settings pages (no hardware): page navigation, slider math
// and the brightness model. Drawing and touch handling stay in the sketch.

enum : uint8_t {
  SETPAGE_TIME = 0, SETPAGE_VOLUME, SETPAGE_VOLUME_CATS, SETPAGE_BRIGHT, SETPAGE_LANG, SETPAGE_ABOUT, SETPAGE_COUNT
};

// Next page of a pager with `count` pages for a step of dir (+1 = next, -1 = previous);
// clamps at both ends. Shared by the settings pages and the minigame picker.
inline uint8_t pagerStep(uint8_t page, int dir, uint8_t count) {
  int p = (int)page + (dir > 0 ? 1 : (dir < 0 ? -1 : 0));
  if (p < 0) p = 0;
  if (count && p >= count) p = count - 1;
  return (uint8_t)p;
}

inline uint8_t settingsPageStep(uint8_t page, int dir) {
  return pagerStep(page, dir, SETPAGE_COUNT);
}

// Maps a touch x on a horizontal track to minV..maxV (clamped at both ends, rounded).
inline int sliderValueFromX(int x, int trackX, int trackW, int minV, int maxV) {
  if (trackW <= 0) return minV;
  int dx = x - trackX;
  if (dx < 0) dx = 0;
  if (dx > trackW) dx = trackW;
  return minV + (dx * (maxV - minV) + trackW / 2) / trackW;
}

// Inverse of sliderValueFromX: thumb x for a value.
inline int sliderThumbX(int value, int trackX, int trackW, int minV, int maxV) {
  if (maxV <= minV) return trackX;
  if (value < minV) value = minV;
  if (value > maxV) value = maxV;
  return trackX + (value - minV) * trackW / (maxV - minV);
}

// The sound mode is no longer user-selectable: any stored audible mode
// (LOW/MED/FULL) becomes FULL so the per-group sliders are the only filter;
// OFF (a legacy muted save) stays OFF.
inline uint8_t soundModeMigrated(uint8_t stored) {
  return stored == SOUND_OFF ? (uint8_t)SOUND_OFF : (uint8_t)SOUND_FULL;
}

// Loudness: scales a base amplitude by pct (0..100, larger values count as 100),
// so the result never exceeds the base amplitude.
inline int32_t volumeScale(int32_t base, uint8_t pct) {
  if (pct > 100) pct = 100;
  return base * pct / 100;
}

// Loudness categories: every Sfx id belongs to exactly one. Each has its own
// 0..100 percent slider that multiplies the master loudness. The species chirp
// counts as pet voice. Heart/eat are the pet's reaction (pet voice); counter
// follows the interface group.
enum : uint8_t { VOLCAT_PET = 0, VOLCAT_UI, VOLCAT_GAME, VOLCAT_EVENT, VOLCAT_COUNT };

static const uint8_t SFX_CATEGORY[] = {
  VOLCAT_UI,     // TAP
  VOLCAT_PET,    // EAT
  VOLCAT_UI,     // PLAY
  VOLCAT_PET,    // HEART
  VOLCAT_EVENT,  // HATCH
  VOLCAT_EVENT,  // EVOLVE
  VOLCAT_EVENT,  // MEDAL
  VOLCAT_UI,     // DENY
  VOLCAT_EVENT,  // BYE
  VOLCAT_EVENT,  // LEVEL
  VOLCAT_GAME,   // BATTLE_WIN
  VOLCAT_GAME,   // BATTLE_LOSS
  VOLCAT_GAME,   // CATCH_OK
  VOLCAT_GAME,   // CATCH_FAIL
  VOLCAT_EVENT,  // DAILY_GOAL
  VOLCAT_EVENT,  // EVENT_SPARKLE
  VOLCAT_EVENT,  // REST
  VOLCAT_UI,     // COUNTER
  VOLCAT_UI,     // MENU
  VOLCAT_UI,     // GAME_START
  VOLCAT_UI,     // BALL_BOUNCE
  VOLCAT_UI,     // BALL_MISS
  VOLCAT_UI,     // MEMO_STEP
  VOLCAT_UI,     // MEMO_PAD_0
  VOLCAT_UI,     // MEMO_PAD_1
  VOLCAT_UI,     // MEMO_PAD_2
  VOLCAT_UI,     // MEMO_PAD_3
  VOLCAT_GAME,   // ATTACK_QUICK
  VOLCAT_GAME,   // ATTACK_HEAVY
  VOLCAT_GAME,   // ENEMY_HIT
  VOLCAT_GAME,   // EFFECTIVE
  VOLCAT_GAME,   // WEAK_HIT
  VOLCAT_GAME,   // MINIGAME_OK
  VOLCAT_GAME,   // MINIGAME_BAD
  VOLCAT_GAME,   // LOW_HP
  VOLCAT_GAME,   // EXPEDITION_START
  VOLCAT_GAME,   // EXPEDITION_FOUND
  VOLCAT_GAME,   // EXPEDITION_CLAIM
  VOLCAT_UI,     // ITEM_USE
  VOLCAT_PET,    // PET_HAPPY
  VOLCAT_PET,    // PET_HUNGRY
  VOLCAT_PET,    // PET_YAWN
  VOLCAT_PET,    // PET_SAD
  VOLCAT_PET,    // PET_PURR
};
static_assert(sizeof(SFX_CATEGORY) == SFX_COUNT, "every Sfx id needs exactly one loudness category");

// Master loudness times category loudness (both 0..100); never above the base.
inline int32_t volumeCombine(int32_t base, uint8_t master, uint8_t cat) {
  return volumeScale(volumeScale(base, master), cat);
}

// Brightness: user value in percent, 1..100. 100 is the firmware's old fixed
// brightness (145 on battery, 180 on USB) and the default.
#define BRIGHT_PCT_MIN 1
#define BRIGHT_PCT_MAX 100
#define BRIGHT_PCT_DEFAULT 100
#define PANEL_BRIGHT_MIN 25
#define PANEL_BRIGHT_MAX_BATT 145
#define PANEL_BRIGHT_MAX_USB 180

inline uint8_t brightClampPct(int pct) {
  if (pct < BRIGHT_PCT_MIN) return BRIGHT_PCT_MIN;
  if (pct > BRIGHT_PCT_MAX) return BRIGHT_PCT_MAX;
  return (uint8_t)pct;
}

// Awake panel brightness (0..255) for a percent; never below PANEL_BRIGHT_MIN.
inline uint8_t brightPanelValue(uint8_t pct, bool usb) {
  int maxV = usb ? PANEL_BRIGHT_MAX_USB : PANEL_BRIGHT_MAX_BATT;
  int p = brightClampPct(pct);
  return (uint8_t)(PANEL_BRIGHT_MIN + (maxV - PANEL_BRIGHT_MIN) * (p - 1) / (BRIGHT_PCT_MAX - 1));
}

// The chosen value is the awake ceiling; sleep and idle dimming only go below
// it, and the screen-off state is the only way to 0.
inline uint8_t brightTarget(uint8_t pct, bool usb, bool sleeping, uint8_t dimStage, bool screenOff) {
  if (screenOff) return 0;
  uint8_t t = brightPanelValue(pct, usb);
  uint8_t cap = 255;
  if (dimStage == 2) cap = 8;
  else if (dimStage == 1) cap = sleeping ? 10 : 60;
  else if (sleeping) cap = 25;
  return t < cap ? t : cap;
}
