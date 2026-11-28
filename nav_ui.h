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
// Bit = a swipe in this direction works. The chevron sits at the edge where the other
// page or content lives and points OUT toward that edge ("there is more on this side"),
// never along the finger: DOWN swipe -> top-centre chevron points UP, UP swipe ->
// bottom-centre chevron points DOWN, RIGHT swipe -> left-edge chevron points LEFT,
// LEFT swipe -> right-edge chevron points RIGHT. A pager that shows the right-edge
// chevron therefore has a next page, one that shows the left-edge chevron a previous
// page. The vertical "swipe up to leave" hint on settings/help/cards follows the same
// rule (bottom-centre, pointing down); it only marks that the swipe leaves the page.
enum : uint8_t { SWIPE_UP = 1, SWIPE_DOWN = 2, SWIPE_LEFT = 4, SWIPE_RIGHT = 8 };

// One chevron: tip, two wing ends and the 1 px offset of the second pass that makes the
// line 2 px wide (the offset points away from the screen edge).
struct SwipeChevron {
  int16_t tx, ty, w1x, w1y, w2x, w2y, ox, oy;
};

// Geometry of the chevron for one swipe bit (SWIPE_*), centred on cx.
inline SwipeChevron swipeChevron(uint8_t dirBit, int cx) {
  switch (dirBit) {
    case SWIPE_DOWN:  return { (int16_t)cx, 3, (int16_t)(cx - 8), 10, (int16_t)(cx + 8), 10, 0, 1 };      // top, points up
    case SWIPE_UP:    return { (int16_t)cx, 462, (int16_t)(cx - 8), 454, (int16_t)(cx + 8), 454, 0, -1 };  // bottom, points down
    case SWIPE_RIGHT: return { 8, 200, 16, 192, 16, 208, 1, 0 };                                           // left edge, points left
    default:          return { 458, 200, 450, 192, 450, 208, -1, 0 };                                      // right edge, points right
  }
}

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

// Pokedex grid: left = next page (stops at the last); right = previous page, or leaves from
// page 0 (the previous button is hidden there, the swipe still exits).
inline uint8_t gallerySwipeHints(int page, int pages) {
  uint8_t m = SWIPE_RIGHT;
  if (page + 1 < pages) m |= SWIPE_LEFT;
  return m;
}

// Shared bottom pager row of every paged screen (settings, picker, guide, Adventure, cards,
// Pokedex): dots (at most PAGER_DOTS_MAX, windowed) at y 372, previous / close / next buttons at y 392..436. A tap in the row
// returns -1 previous page, +1 next page, 0 close, 2 none (above the row).
#define PAGER_NAV_Y 392
#define PAGER_DOT_TOP 367         // dots are drawn at y 372 with radius 5
#define PAGER_DOTS_MAX 9
inline int pagerNavHit(int x, int y) {
  if (y < PAGER_NAV_Y - 4) return 2;
  if (x < 190) return -1;
  if (x >= 276) return 1;
  return 0;
}

// Content that shares a screen with the pager must end above PAGER_DOT_TOP (tests check it).
#define BOX_PAGER_Y 330        // inner list pager of the Box card (its own pages), ends y 362
#define BOX_PAGER_H 32
#define STATS_WILD_Y 286       // Battle card buttons, the last one ends y 360
#define STATS_TRAIN_Y 324
#define STATS_BTN_H 36
#define GAL_X 105              // Pokedex grid: 4 x 4 cells of 64 px, ends y 364
#define GAL_Y 108
#define GAL_CELL 64
#define THUMB_CELL_REF 74      // drawThumb's centring box for the starter, battle and detail fallbacks (the grid passes GAL_CELL)
#define CLOCK_APPLY_X 143      // Time page: the only control that applies the time (X and swipes cancel)
#define CLOCK_APPLY_Y 306
#define CLOCK_APPLY_W 180
#define CLOCK_APPLY_H 40
// Thumbnail scale in a grid cell: 2x only if it stays at least 2 px inside the cell, else 1x.
inline int galleryThumbScale(int w, int h) {
  int m = w > h ? w : h;
  return (m * 2 <= GAL_CELL - 4) ? 2 : 1;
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

// ---- battle buttons: every corner stays inside the round panel (radius 233, 5 px margin) ----
#define BATTLE_BTN_Y 356          // attack / dodge / rest row
#define BATTLE_BTN_H 44
#define BATTLE_BTN_W 94
#define BATTLE_BTN_X0 82
#define BATTLE_BTN_X1 186
#define BATTLE_BTN_X2 290
#define BATTLE_RES_Y 388          // result screen: catch + leave, or a single OK
#define BATTLE_RES_H 42
#define BATTLE_CATCH_X 122
#define BATTLE_RES_HALF_W 108
#define BATTLE_LEAVE_X 236
#define BATTLE_OK_X 122
#define BATTLE_OK_W 222

// Battle result screen text rows (y of the top of each line). The title is text size 4
// (28 px tall), the other lines size 2 (14 px). `extras` is the number of lines below the
// damage line (training reward, catch outcome or "close" hint): with two of them the
// rows are packed tighter so every line keeps its own row above the buttons.
#define BATTLE_RES_TITLE_H 28
#define BATTLE_RES_LINE_H 14
struct BattleResultRows {
  int16_t titleY, roundsY, damageY, extraY[2];
};

// The title sits just under the HP bars and type chips (they end at y 146); the sprites
// occupy about y 225..290 and the scene horizon is at BATTLE_HORIZON_Y. The text rows go
// between the sprites and the horizon, so no row straddles the ground line.
#define BATTLE_HORIZON_Y 376
#define BATTLE_RES_BARS_BOTTOM 146
#define BATTLE_RES_SPRITES_TOP 225
#define BATTLE_RES_SPRITES_BOTTOM 292
inline BattleResultRows battleResultRows(uint8_t extras) {
  if (extras >= 2) return { 152, 298, 316, { 334, 352 } };
  return { 152, 302, 322, { 342, 0 } };
}

// Personality card rows (top y of each element). Title (size 3, 21 px) at y 44 and the
// banner (86..156) are fixed. Order: age line, bond bar, joy bar, records label, two
// rows of record boxes (34 px tall, 118 px wide, three per row).
#define PERS_BANNER_BOTTOM 156
#define PERS_REC_W 118
#define PERS_REC_H 34
struct PersonalityRows {
  int16_t ageY, bondY, joyY, recLabelY, recRowY[2];
};

inline PersonalityRows personalityRows() {
  return { 170, 196, 226, 260, { 284, 324 } };
}

// Box card header: title, caught count (size 2, centred), then a size-1 info row (known
// left, dex goal right) and the sort chip centred below it. The list rows start at 122.
struct BoxHeaderRows {
  int16_t titleY, caughtY, infoY, chipX, chipY, chipW, chipH;
};

inline BoxHeaderRows boxHeaderRows() {
  return { 30, 56, 78, 180, 92, 106, 24 };
}

// Medal chips are 196 px wide with the label starting 44 px in: a label that does not fit
// at text size 2 (12 px per character) drops to size 1.
#define MEDAL_TEXT_W 148
inline uint8_t medalTextSize(int chars) {
  return chars * 12 <= MEDAL_TEXT_W ? 2 : 1;
}

// Profile card rows below the portrait frame (the frame's bottom edge is at y 302, its
// ornaments reach y 317): info line, the size-1 collection title, then one
// rank + known-count line that ends at y 360, above the pager dots (y 372). The rename hint (size 1) sits at the top inside
// the portrait frame, the frame buttons beside it (see PROFILE_FRAME_*).
#define PROFILE_FRAME_BTN_Y 190      // frame previous / next buttons: left and right of the portrait
#define PROFILE_FRAME_BTN_W 44
#define PROFILE_FRAME_BTN_H 36
#define PROFILE_FRAME_PREV_X 36
#define PROFILE_FRAME_NEXT_X 386
#define PROFILE_FRAME_LABEL_Y 230    // "FRAME n/m" under the previous button (the sprite animates over the frame top)
struct ProfileRows {
  int16_t infoY, hintY, collectionY, rankY, knownY;
};

inline ProfileRows profileRows() {
  return { 318, 100, 340, 352, 352 };  // rank and known count share the line at 352
}

// True when the whole rectangle lies inside the circle of radius r around (233, 233).
inline bool rectInsideCircle(int x, int y, int w, int h, int r) {
  const int xs[2] = { x, x + w }, ys[2] = { y, y + h };
  for (int i = 0; i < 2; i++)
    for (int j = 0; j < 2; j++) {
      int dx = xs[i] - 233, dy = ys[j] - 233;
      if (dx * dx + dy * dy > r * r) return false;
    }
  return true;
}

// Touch zones are the drawn buttons plus slack (taps below the circle cannot happen).
// Returns 0 attack, 1 dodge, 2 rest, or -1.
inline int battleMainHit(int x, int y) {
  if (y < BATTLE_BTN_Y - 10 || y > BATTLE_BTN_Y + BATTLE_BTN_H + 30 || x < 56 || x > 412) return -1;
  if (x < (BATTLE_BTN_X0 + BATTLE_BTN_W + BATTLE_BTN_X1) / 2) return 0;
  if (x < (BATTLE_BTN_X1 + BATTLE_BTN_W + BATTLE_BTN_X2) / 2) return 1;
  return 2;
}

// Result screen. Returns 0 catch, 1 leave (when the catch is offered) or 2 OK, or -1.
inline int battleResultHit(int x, int y, bool catchOffered) {
  if (y < BATTLE_RES_Y - 8 || y > BATTLE_RES_Y + BATTLE_RES_H + 30 || x < 100 || x > 366) return -1;
  if (!catchOffered) return 2;
  return x < 233 ? 0 : 1;
}

// ---- minigame / sack close control and result skipping ----
#define GAME_CLOSE_STRIP_H 72     // a tap above this y leaves the game (the drawn chip marks it)
#define GAME_CLOSE_CHIP_X 211     // visible chip, 44x18 at the top centre (clear of the score below)
#define GAME_CLOSE_CHIP_Y 8
#define GAME_CLOSE_CHIP_W 44
#define GAME_CLOSE_CHIP_H 18
#define GAME_RESULT_MS 4000          // how long a minigame result screen stays (unchanged)
#define SACK_RESULT_MS 3500
#define GAME_RESULT_PROTECT_MS 1000  // a result screen ignores taps for this long, then a tap closes it

inline bool gameCloseHit(int y) { return y < GAME_CLOSE_STRIP_H; }

// A result screen lasts totalMs (until = its end); a tap closes it once protectMs have passed.
// Wrap-safe (millis() arithmetic); false when the result has already ended.
inline bool gameResultSkippable(uint32_t now, uint32_t until, uint32_t totalMs, uint32_t protectMs) {
  uint32_t elapsed = now - (until - totalMs);
  int32_t left = (int32_t)(until - now);
  return left > 0 && elapsed >= protectMs;
}
