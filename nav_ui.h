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
