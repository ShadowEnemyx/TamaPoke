#pragma once
#include <stdint.h>

// Pure navigation helpers (no hardware): back-target decisions and the windowed
// page indicator. Drawing and touch handling stay in the sketch.

// Where a "back" action (back control, vertical swipe) of the Pokedex leads.
// One level per action: detail -> where it was opened from, grid -> main screen.
enum : uint8_t { GALLERY_BACK_TO_GRID = 0, GALLERY_BACK_TO_CARD, GALLERY_BACK_TO_MAIN };

inline uint8_t galleryBackTarget(bool detailOpen, bool openedFromBox) {
  if (!detailOpen) return GALLERY_BACK_TO_MAIN;
  return openedFromBox ? GALLERY_BACK_TO_CARD : GALLERY_BACK_TO_GRID;
}

// Compact page indicator: at most maxDots dots around the current page.
// moreBefore / moreAfter tell that pages exist outside the window (drawn smaller).
struct PageDots {
  uint8_t first;
  uint8_t count;
  bool moreBefore;
  bool moreAfter;
};

inline PageDots windowedDots(int page, int pages, int maxDots) {
  PageDots d = { 0, 0, false, false };
  if (pages <= 0 || maxDots <= 0) return d;
  if (pages > 255) pages = 255;
  if (page < 0) page = 0;
  if (page >= pages) page = pages - 1;
  if (pages <= maxDots) {
    d.count = (uint8_t)pages;
    return d;
  }
  int first = page - maxDots / 2;
  if (first < 0) first = 0;
  if (first > pages - maxDots) first = pages - maxDots;
  d.first = (uint8_t)first;
  d.count = (uint8_t)maxDots;
  d.moreBefore = first > 0;
  d.moreAfter = first + maxDots < pages;
  return d;
}

// ---- swipe hints ----
// Bit = a swipe in this direction works. The chevron points the way the finger moves
// and sits at the edge the finger starts from (UP at the bottom, DOWN at the top,
// LEFT at the right edge, RIGHT at the left edge).
enum : uint8_t { SWIPE_UP = 1, SWIPE_DOWN = 2, SWIPE_LEFT = 4, SWIPE_RIGHT = 8 };

// Main screen: up = cards (not for the egg), down = settings, left/right = Pokedex.
// Nothing while a modal prompt is up or during the farewell/runaway ceremony.
inline uint8_t mainSwipeHints(bool egg, bool ceremony, bool modalOpen) {
  if (ceremony || modalOpen) return 0;
  uint8_t m = SWIPE_DOWN | SWIPE_LEFT | SWIPE_RIGHT;
  if (!egg) m |= SWIPE_UP;
  return m;
}

// Cards: left = next card, right = previous card, up closes.
inline uint8_t cardSwipeHints(uint8_t page, uint8_t count) {
  uint8_t m = SWIPE_UP;
  if (count && page + 1 < count) m |= SWIPE_LEFT;
  if (page > 0) m |= SWIPE_RIGHT;
  return m;
}

// Pokedex grid: left = next page; right = previous page (or leaves from page 0).
inline uint8_t gallerySwipeHints(int page, int pages) {
  uint8_t m = SWIPE_RIGHT;
  if (page + 1 < pages) m |= SWIPE_LEFT;
  return m;
}

// ---- evolution target chooser (modal list of evolutions plus a cancel button) ----
#define EVOCH_ROW_X 82
#define EVOCH_ROW_W 312
#define EVOCH_ROW_Y0 158
#define EVOCH_ROW_STEP 45
#define EVOCH_ROW_H 36
#define EVOCH_CANCEL_X 118       // narrower than the rows so both bottom corners stay inside the circle
#define EVOCH_CANCEL_Y 386
#define EVOCH_CANCEL_W 230
#define EVOCH_CANCEL_H 40

enum : int { EVOCH_NONE = -1, EVOCH_CANCEL = 255 };

// Which button a tap hits: an option index (0..options-1), EVOCH_CANCEL, or EVOCH_NONE.
inline int evoChooserHit(int x, int y, int options) {
  for (int i = 0; i < options; i++) {
    int ry = EVOCH_ROW_Y0 + i * EVOCH_ROW_STEP;
    if (x >= EVOCH_ROW_X && x < EVOCH_ROW_X + EVOCH_ROW_W && y >= ry && y < ry + EVOCH_ROW_H) return i;
  }
  if (x >= EVOCH_CANCEL_X - 6 && x < EVOCH_CANCEL_X + EVOCH_CANCEL_W + 6 &&
      y >= EVOCH_CANCEL_Y - 6 && y < EVOCH_CANCEL_Y + EVOCH_CANCEL_H + 12) return EVOCH_CANCEL;
  return EVOCH_NONE;
}
