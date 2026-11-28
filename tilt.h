#pragma once
#include <math.h>
#include <stdint.h>

// Pure logic of the tilt-balance minigame (no hardware): a ball rolls on a round
// plate under the tilt of the board and must reach the goal circle while avoiding
// holes. The goal and the holes are placed again after every goal.

#define TILT_CX 233              // plate center on screen
#define TILT_CY 250
#define TILT_PLATE_R 160
#define TILT_BALL_R 12
#define TILT_GOAL_R 32
#define TILT_HOLE_R 17
#define TILT_MAX_HOLES 4
#define TILT_ROUND_MS 30000
#define TILT_RESPAWN_MS 900      // penalty after falling into a hole
#define TILT_MAX_TILT 0.5f       // clamp, in g (about 30 degrees)
#define TILT_DEADZONE 0.05f      // ignore smaller tilts (hand tremor, sensor noise, table not level)
#define TILT_ACCEL 2600.0f       // px/s^2 for a tilt of 1 g
#define TILT_FRICTION 4.5f       // 1/s, velocity decay: the ball stops soon after the board is leveled
#define TILT_SPEED_CAP 220.0f    // px/s
#define TILT_WALL_BOUNCE 1.2f    // 1.0 = dead stop at the wall, 2.0 = perfect bounce
#define TILT_FILTER_MS 70.0f     // low-pass time constant of the tilt input
#define TILT_STEP_MS 10

#define TILT_CALIB_START_MS 800   // "hold still" phase when the game starts
#define TILT_CALIB_RECENTER_MS 500  // re-center on demand (tap on the plate)
#define TILT_CALIB_STEADY_G 0.08f // max spread (max - min, per axis) of a steady pose
#define TILT_CALIB_TIMEOUT_MS 3000  // take whatever average exists after this

enum : uint8_t { TILT_EV_GOAL = 1, TILT_EV_HOLE = 2 };

struct TiltHole {
  int16_t x, y;
};

struct TiltState {
  uint32_t rng;
  uint32_t elapsedMs;
  float px, py, vx, vy;    // ball position (screen px) and velocity (px/s)
  float fx, fy;            // low-passed tilt (g), +x right, +y down
  int16_t goalX, goalY;
  uint8_t holeCount;
  TiltHole holes[TILT_MAX_HOLES];
  uint16_t respawnMs;      // > 0: the ball is out of play
  uint16_t score;
  uint8_t falls;
  bool done;
};

// ---- input mapping ----

// Maps the raw accelerometer reading (g, board frame) to the tilt of the screen:
// +x = ball rolls right, +y = ball rolls down the screen. Verified on the board in two
// rounds: the sensor frame is rotated 90 degrees in the case (not mirrored). With
// x = ax, y = -ay the owner saw: tilt forward -> ball left, backward -> right,
// right -> down, left -> up. So forward gives ax < 0, backward ax > 0, right ay < 0
// and left ay > 0, hence x = -ay, y = ax. Fix the mapping here and nowhere else.
inline void tiltAxisMap(float ax, float ay, float *tx, float *ty) {
  *tx = -ay;
  *ty = ax;
}

// ---- calibration (relative tilt) ----
// The board sits in a slanted case, so the raw reading is never zero at rest. The
// rest pose is measured as the average of raw samples over a steady window; the
// game then uses the raw reading minus that baseline.

struct TiltCalib {
  bool active;
  uint32_t durMs;        // steady time needed
  uint32_t elapsedMs;    // time since begin (for the timeout)
  uint32_t steadyMs;     // time of valid samples in the current steady window
  uint16_t n;            // samples in the current window
  float sumX, sumY, minX, maxX, minY, maxY;
  float baseX, baseY;    // result (kept across recalibrations)
};

// Starts (or restarts) a calibration; the previous baseline stays until it finishes.
inline void tiltCalibBegin(TiltCalib &c, uint32_t durMs) {
  c.active = true;
  c.durMs = durMs;
  c.elapsedMs = 0;
  c.steadyMs = 0;
  c.n = 0;
  c.sumX = c.sumY = c.minX = c.maxX = c.minY = c.maxY = 0.0f;
}

inline void tiltCalibFinish(TiltCalib &c) {
  if (c.n > 0) {
    c.baseX = c.sumX / (float)c.n;
    c.baseY = c.sumY / (float)c.n;
  }
  c.active = false;
}

// Advances by dtMs; valid = a fresh accelerometer sample (ax, ay raw, g) is given.
// A sample that widens the window beyond the steady spread restarts the averaging
// with that sample. Returns true when the calibration finished with this call.
inline bool tiltCalibFeed(TiltCalib &c, uint32_t dtMs, bool valid, float ax, float ay) {
  if (!c.active) return false;
  c.elapsedMs += dtMs;
  if (valid) {
    if (c.n == 0) {
      c.minX = c.maxX = ax;
      c.minY = c.maxY = ay;
    } else {
      float nminX = ax < c.minX ? ax : c.minX, nmaxX = ax > c.maxX ? ax : c.maxX;
      float nminY = ay < c.minY ? ay : c.minY, nmaxY = ay > c.maxY ? ay : c.maxY;
      if (nmaxX - nminX > TILT_CALIB_STEADY_G || nmaxY - nminY > TILT_CALIB_STEADY_G) {
        c.n = 0;
        c.steadyMs = 0;
        c.sumX = c.sumY = 0.0f;
        nminX = nmaxX = ax;
        nminY = nmaxY = ay;
      }
      c.minX = nminX; c.maxX = nmaxX; c.minY = nminY; c.maxY = nmaxY;
    }
    c.sumX += ax;
    c.sumY += ay;
    c.n++;
    c.steadyMs += dtMs;
  }
  if ((c.n > 0 && c.steadyMs >= c.durMs) || c.elapsedMs >= TILT_CALIB_TIMEOUT_MS) {
    tiltCalibFinish(c);
    return true;
  }
  return false;
}

// Progress of the steady window, 0..100.
inline uint8_t tiltCalibPercent(const TiltCalib &c) {
  if (!c.active) return 100;
  if (c.durMs == 0) return 100;
  uint32_t p = c.steadyMs * 100 / c.durMs;
  return (uint8_t)(p > 100 ? 100 : p);
}

// Raw reading minus the rest baseline; map the result with tiltAxisMap.
inline void tiltRelative(const TiltCalib &c, float ax, float ay, float *rx, float *ry) {
  *rx = ax - c.baseX;
  *ry = ay - c.baseY;
}

// Finger-drag fallback when no IMU is available: offset of the finger from the
// plate center, 110 px = full tilt.
inline void tiltFromDrag(int dx, int dy, float *tx, float *ty) {
  *tx = (float)dx / 110.0f * TILT_MAX_TILT;
  *ty = (float)dy / 110.0f * TILT_MAX_TILT;
}

inline float tiltClampDeadzone(float v) {
  if (v > TILT_MAX_TILT) v = TILT_MAX_TILT;
  if (v < -TILT_MAX_TILT) v = -TILT_MAX_TILT;
  if (fabsf(v) < TILT_DEADZONE) return 0.0f;
  return v > 0 ? v - TILT_DEADZONE : v + TILT_DEADZONE;
}

// ---- layout ----

inline uint32_t tiltRand(TiltState &s) {
  uint32_t x = s.rng ? s.rng : 0x9E3779B9u;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  s.rng = x;
  return x;
}

inline float tiltDist(float ax, float ay, float bx, float by) {
  float dx = ax - bx, dy = ay - by;
  return sqrtf(dx * dx + dy * dy);
}

// Picks a random point inside a circle of the given radius around the plate center.
inline void tiltRandomPoint(TiltState &s, int maxR, int16_t *x, int16_t *y) {
  for (;;) {
    int dx = (int)(tiltRand(s) % (2 * maxR + 1)) - maxR;
    int dy = (int)(tiltRand(s) % (2 * maxR + 1)) - maxR;
    if (dx * dx + dy * dy <= maxR * maxR) {
      *x = (int16_t)(TILT_CX + dx);
      *y = (int16_t)(TILT_CY + dy);
      return;
    }
  }
}

// Holes on the plate: one at the start, then 2, 3 and 4 as the score grows.
inline uint8_t tiltHoleCountFor(uint16_t score) {
  return (uint8_t)(1 + (score >= 2) + (score >= 5) + (score >= 9));
}

// Places a new goal and holes. Every gap between two things (ball, goal, holes) is
// at least 40 px and the holes stay at least 45 px from the wall, so the ball can
// always roll around the holes to the goal.
inline void tiltPlaceLayout(TiltState &s) {
  for (int attempt = 0; attempt < 200; attempt++) {
    int16_t gx, gy;
    tiltRandomPoint(s, 105, &gx, &gy);
    if (tiltDist(gx, gy, s.px, s.py) >= 90) {
      s.goalX = gx;
      s.goalY = gy;
      break;
    }
    if (attempt == 199) {  // fallback: opposite side of the ball
      s.goalX = (int16_t)(2 * TILT_CX - s.px);
      s.goalY = (int16_t)(2 * TILT_CY - s.py);
    }
  }
  uint8_t want = tiltHoleCountFor(s.score);
  s.holeCount = 0;
  for (uint8_t h = 0; h < want; h++) {
    for (int attempt = 0; attempt < 400; attempt++) {
      int16_t hx, hy;
      tiltRandomPoint(s, 95, &hx, &hy);
      bool ok = tiltDist(hx, hy, s.goalX, s.goalY) >= TILT_GOAL_R + TILT_HOLE_R + 40 &&
                tiltDist(hx, hy, s.px, s.py) >= TILT_HOLE_R + TILT_BALL_R + 40;
      for (uint8_t o = 0; ok && o < s.holeCount; o++)
        if (tiltDist(hx, hy, s.holes[o].x, s.holes[o].y) < 2 * TILT_HOLE_R + 40) ok = false;
      if (ok) {
        s.holes[s.holeCount].x = hx;
        s.holes[s.holeCount].y = hy;
        s.holeCount++;
        break;
      }
    }
  }
}

inline void tiltInit(TiltState &s, uint32_t seed) {
  s = TiltState();
  s.rng = seed ? seed : 0xABCDEFu;
  s.px = TILT_CX;
  s.py = TILT_CY;
  tiltPlaceLayout(s);
}

// ---- physics ----

inline uint8_t tiltStepOnce(TiltState &s, float dtSec, float tx, float ty) {
  uint8_t events = 0;
  uint16_t dtMs = (uint16_t)(dtSec * 1000.0f + 0.5f);
  s.elapsedMs += dtMs;
  if (s.respawnMs) {
    s.respawnMs = s.respawnMs > dtMs ? (uint16_t)(s.respawnMs - dtMs) : (uint16_t)0;
    return 0;
  }
  // low-pass the raw tilt, then clamp and apply the deadzone
  float k = dtSec * 1000.0f / (dtSec * 1000.0f + TILT_FILTER_MS);
  s.fx += (tx - s.fx) * k;
  s.fy += (ty - s.fy) * k;
  float ax = tiltClampDeadzone(s.fx) * TILT_ACCEL;
  float ay = tiltClampDeadzone(s.fy) * TILT_ACCEL;
  s.vx += ax * dtSec;
  s.vy += ay * dtSec;
  float damp = 1.0f - TILT_FRICTION * dtSec;
  if (damp < 0.0f) damp = 0.0f;
  s.vx *= damp;
  s.vy *= damp;
  float sp = sqrtf(s.vx * s.vx + s.vy * s.vy);
  if (sp > TILT_SPEED_CAP) {
    s.vx *= TILT_SPEED_CAP / sp;
    s.vy *= TILT_SPEED_CAP / sp;
  }
  s.px += s.vx * dtSec;
  s.py += s.vy * dtSec;
  // the plate edge: keep the ball inside and bounce softly
  float dx = s.px - TILT_CX, dy = s.py - TILT_CY;
  float d = sqrtf(dx * dx + dy * dy);
  float maxD = TILT_PLATE_R - TILT_BALL_R;
  if (d > maxD) {
    float nx = dx / d, ny = dy / d;
    float dot = s.vx * nx + s.vy * ny;
    if (dot > 0) {
      s.vx -= TILT_WALL_BOUNCE * dot * nx;
      s.vy -= TILT_WALL_BOUNCE * dot * ny;
    }
    s.px = TILT_CX + nx * maxD;
    s.py = TILT_CY + ny * maxD;
  }
  for (uint8_t h = 0; h < s.holeCount; h++) {
    if (tiltDist(s.px, s.py, s.holes[h].x, s.holes[h].y) < TILT_HOLE_R - 4) {
      s.respawnMs = TILT_RESPAWN_MS;
      if (s.falls < 255) s.falls++;
      s.px = TILT_CX;
      s.py = TILT_CY;
      s.vx = s.vy = 0;
      s.fx = s.fy = 0;
      return TILT_EV_HOLE;
    }
  }
  if (tiltDist(s.px, s.py, s.goalX, s.goalY) < TILT_GOAL_R - 6) {
    s.score++;
    events |= TILT_EV_GOAL;
    tiltPlaceLayout(s);
  }
  return events;
}

// Advances by dtMs in fixed 10 ms steps with the current raw tilt (g, screen frame).
inline uint8_t tiltStep(TiltState &s, uint32_t dtMs, float tx, float ty) {
  uint8_t events = 0;
  while (dtMs > 0 && !s.done) {
    uint32_t d = dtMs > TILT_STEP_MS ? (uint32_t)TILT_STEP_MS : dtMs;
    events |= tiltStepOnce(s, (float)d / 1000.0f, tx, ty);
    dtMs -= d;
    if (s.elapsedMs >= TILT_ROUND_MS) s.done = true;
  }
  return events;
}
