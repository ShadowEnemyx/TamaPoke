#pragma once
#include <stdint.h>

// Pure integer zoom for PMD actions (no hardware).
static inline uint8_t pmdIdleScale(uint8_t idleH, uint8_t maxS) {
  uint8_t s = idleH ? 170 / idleH : 5;
  if (s < 2) s = 2;
  if (s > maxS) s = maxS;
  return s;
}

// Zoom of every action except Hop: shrink while the padded canvas is over 250 px.
static inline uint8_t pmdActScale(uint8_t idleH, uint8_t actH, uint8_t maxS) {
  uint8_t s = pmdIdleScale(idleH, maxS);
  while (s > 2 && actH * s > 250) s--;
  return s;
}

// Highest screen row a hop may reach: keeps it below the name and mood lines of the main screen.
#define PMD_HOP_APEX_MIN_Y 104

// True when the top corners of a hop's drawn content (widest content distance `reach` from
// the canvas center, rows top..base, feet on groundY, centered on cx) stay inside the round
// 466 px display with a small margin and below PMD_HOP_APEX_MIN_Y.
static inline bool pmdHopFits(uint8_t reach, uint8_t base, uint8_t top, uint8_t s, int cx, int groundY) {
  const int c = 233, lim = 233 - 8;
  int apex = groundY - (int)(base > top ? base - top : base) * s;
  if (apex < PMD_HOP_APEX_MIN_Y) return false;
  int y = apex - c;
  int dx = (cx < c ? c - cx : cx - c) + (int)reach * s;
  return dx * dx + y * y <= lim * lim;
}

// Hop keeps the idle zoom (its canvas is mostly empty headroom, so the canvas
// rule would shrink the pet) and shrinks only to stay below the header lines and on the round display.
static inline uint8_t pmdHopScale(uint8_t idleH, uint8_t reach, uint8_t base, uint8_t top,
                                  uint8_t maxS, int cx, int groundY) {
  uint8_t s = pmdIdleScale(idleH, maxS);
  while (s > 2 && !pmdHopFits(reach, base, top, s, cx, groundY)) s--;
  return s;
}
