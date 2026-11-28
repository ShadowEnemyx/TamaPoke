#include <iostream>
#include <string.h>

#include "fishing.h"
#include "games_ui.h"
#include "lanes.h"
#include "rhythm.h"
#include "tilt.h"

static int failures = 0;

#define EXPECT_TRUE(expr) do { \
  if (!(expr)) { \
    std::cerr << "FAIL: " << __FILE__ << ":" << __LINE__ << ": " << #expr << "\n"; \
    failures++; \
  } \
} while (0)

// ---- picker table ----

static bool tableModesAreUniqueAndIconsValid() {
  for (uint8_t i = 0; i < GAME_COUNT; i++) {
    if (GAME_INFO[i].icon >= GAMEICON_COUNT) return false;
    for (uint8_t j = i + 1; j < GAME_COUNT; j++)
      if (GAME_INFO[i].mode == GAME_INFO[j].mode || GAME_INFO[i].icon == GAME_INFO[j].icon) return false;
  }
  return true;
}

static bool textFits(StrId id, size_t maxLen) {
  const char *t = T(id);
  if (!t || !t[0] || strlen(t) > maxLen) return false;
  for (const char *p = t; *p; p++)
    if ((unsigned char)*p < 32 || (unsigned char)*p > 126) return false;
  return true;
}

static bool allLanguagesHaveShortAsciiText() {
  for (uint8_t l = 0; l < LANG_COUNT; l++) {
    setLang((Lang)l);
    for (uint8_t i = 0; i < GAME_COUNT; i++) {
      const GameInfo &g = GAME_INFO[i];
      if (!textFits(g.title, 10) || !textFits(g.line1, 24) || !textFits(g.line2, 24) || !textFits(g.reward, 22)) return false;
    }
  }
  return true;
}

static void testPickerTable() {
  EXPECT_TRUE(GAME_COUNT >= 9);
  EXPECT_TRUE(tableModesAreUniqueAndIconsValid());
  EXPECT_TRUE(allLanguagesHaveShortAsciiText());
}

static void testPagerClampsAtBothEnds() {
  EXPECT_TRUE(pagerStep(0, -1, GAME_COUNT) == 0);
  EXPECT_TRUE(pagerStep(GAME_COUNT - 1, 1, GAME_COUNT) == GAME_COUNT - 1);
  EXPECT_TRUE(pagerStep(2, 1, GAME_COUNT) == 3);
  EXPECT_TRUE(pagerStep(2, -1, GAME_COUNT) == 1);
}

// ---- lanes ----

static LanesState runBot(uint32_t seed, uint32_t *crashes, uint16_t *score) {
  LanesState s;
  lanesInit(s, seed);
  while (!s.done) {
    // the bot stands in the free lane of the row that arrives next
    int best = -1;
    for (int i = 0; i < LANES_MAX_ROWS; i++)
      if (s.rows[i].active && (best < 0 || s.rows[i].yq > s.rows[best].yq) && s.rows[i].yq < ((int32_t)LANES_HIT_Y << 8)) best = i;
    if (best >= 0) lanesMoveTo(s, s.rows[best].safe);
    lanesStep(s, 16);
  }
  *crashes = s.crashes;
  *score = s.score;
  return s;
}

static bool rowsAlwaysDodgeable(uint32_t seed) {
  LanesState s;
  lanesInit(s, seed);
  uint8_t prevSafe = 1;
  for (int n = 0; n < 200; n++) {
    lanesSpawnRow(s);
    const LaneRow *row = nullptr;
    for (int i = 0; i < LANES_MAX_ROWS; i++)
      if (s.rows[i].active) { row = &s.rows[i]; break; }
    if (!row) return false;
    bool ok = row->mask != 0 && row->mask != 7 && !(row->mask & (1u << row->safe)) &&
              (row->safe == prevSafe || row->safe == prevSafe + 1 || row->safe + 1 == prevSafe);
    prevSafe = row->safe;
    s.rows[0].active = false;
    s.rows[1].active = false;
    s.rows[2].active = false;
    s.rows[3].active = false;
    s.rows[4].active = false;
    s.rows[5].active = false;
    if (!ok) return false;
  }
  return true;
}

static void testLanesPatternAlwaysHasAFreeLane() {
  EXPECT_TRUE(rowsAlwaysDodgeable(1));
  EXPECT_TRUE(rowsAlwaysDodgeable(99));
  EXPECT_TRUE(rowsAlwaysDodgeable(123456789));
}

static void testLanesBotNeverCrashes() {
  uint32_t crashes = 0;
  uint16_t score = 0;
  runBot(7, &crashes, &score);
  EXPECT_TRUE(crashes == 0);
  EXPECT_TRUE(score >= 15);
}

static void testLanesAreDeterministicForASeed() {
  uint32_t c1 = 0, c2 = 0;
  uint16_t s1 = 0, s2 = 0;
  LanesState a = runBot(42, &c1, &s1);
  LanesState b = runBot(42, &c2, &s2);
  EXPECT_TRUE(s1 == s2 && c1 == c2 && a.rng == b.rng);
  LanesState c = runBot(43, &c2, &s2);
  EXPECT_TRUE(c.rng != a.rng);
}

static LanesState oneRowAtHit(uint8_t mask, uint8_t lane) {
  LanesState s;
  lanesInit(s, 5);
  s.spawnInMs = 20000;  // no spawns during the test
  s.lane = lane;
  s.rows[0].active = true;
  s.rows[0].mask = mask;
  s.rows[0].yq = ((int32_t)LANES_HIT_Y - 2) << 8;  // arrives in the first step
  return s;
}

static void testLanesDodgeCrashAndStun() {
  LanesState dodge = oneRowAtHit(0b001, 2);
  EXPECT_TRUE(lanesStep(dodge, 16) == LANE_EV_DODGE);
  EXPECT_TRUE(dodge.score == 1);

  LanesState crash = oneRowAtHit(0b100, 2);
  EXPECT_TRUE(lanesStep(crash, 16) == LANE_EV_CRASH);
  EXPECT_TRUE(crash.score == 0 && lanesStunned(crash));
  EXPECT_TRUE(!lanesMove(crash, -1));
  EXPECT_TRUE(!lanesShield(crash));
  lanesStep(crash, LANES_STUN_MS + 16);
  EXPECT_TRUE(!lanesStunned(crash) && lanesMove(crash, -1));
}

static void testLanesParryWindowEdges() {
  // shield raised, then the obstacle arrives after `delayMs`
  struct Case { uint16_t delayMs; uint8_t expected; };
  const Case cases[] = {
    { 0, LANE_EV_PARRY }, { LANES_PARRY_MS - 16, LANE_EV_PARRY }, { LANES_PARRY_MS + 32, LANE_EV_BLOCK },
    { LANES_SHIELD_MS - 32, LANE_EV_BLOCK }, { LANES_SHIELD_MS + 32, LANE_EV_CRASH },
  };
  for (const Case &c : cases) {
    LanesState s = oneRowAtHit(0b100, 2);
    s.rows[0].yq = ((int32_t)LANES_HIT_Y << 8) - (lanesSpeed(0) * (int32_t)c.delayMs * 256 / 1000) - 256;
    lanesShield(s);
    uint8_t ev = lanesStep(s, c.delayMs + 16);
    EXPECT_TRUE(ev == c.expected);
  }
}

static void testLanesShieldCooldownAndSpeedRamp() {
  LanesState s;
  lanesInit(s, 3);
  EXPECT_TRUE(lanesShield(s));
  EXPECT_TRUE(!lanesShield(s));
  lanesStep(s, LANES_COOLDOWN_MS + 16);
  EXPECT_TRUE(lanesShield(s));
  EXPECT_TRUE(lanesSpeed(LANES_ROUND_MS) > lanesSpeed(0));
  EXPECT_TRUE(lanesSpawnInterval(LANES_ROUND_MS) < lanesSpawnInterval(0));
}

static void testLanesRoundEnds() {
  LanesState s;
  lanesInit(s, 9);
  lanesStep(s, LANES_ROUND_MS + 100);
  EXPECT_TRUE(s.done);
}

// ---- fishing ----

static void testFishWaitIsWithinRangeAndSeeded() {
  FishState a, b;
  fishInit(a, 11);
  fishInit(b, 11);
  fishCast(a);
  fishCast(b);
  EXPECT_TRUE(a.waitMs == b.waitMs);
  bool inRange = true;
  for (uint32_t seed = 1; seed < 400; seed++) {
    FishState s;
    fishInit(s, seed);
    fishCast(s);
    if (s.waitMs < FISH_WAIT_MIN_MS || s.waitMs > FISH_WAIT_MAX_MS) inRange = false;
  }
  EXPECT_TRUE(inRange);
}

static void testFishReactionSizes() {
  EXPECT_TRUE(fishResultForReaction(0) == FISHRES_RARE);
  EXPECT_TRUE(fishResultForReaction(FISH_RARE_MS) == FISHRES_RARE);
  EXPECT_TRUE(fishResultForReaction(FISH_RARE_MS + 1) == FISHRES_MEDIUM);
  EXPECT_TRUE(fishResultForReaction(FISH_MEDIUM_MS) == FISHRES_MEDIUM);
  EXPECT_TRUE(fishResultForReaction(FISH_MEDIUM_MS + 1) == FISHRES_SMALL);
  EXPECT_TRUE(fishPoints(FISHRES_RARE) > fishPoints(FISHRES_MEDIUM));
  EXPECT_TRUE(fishPoints(FISHRES_MEDIUM) > fishPoints(FISHRES_SMALL));
  EXPECT_TRUE(fishPoints(FISHRES_AWAY) == 0 && fishPoints(FISHRES_EARLY) == 0);
}

static FishState biteAfter(uint32_t extraMs) {
  FishState s;
  fishInit(s, 21);
  fishTap(s);                       // cast
  fishStep(s, s.waitMs + extraMs);  // bite starts extraMs ago
  return s;
}

static void testFishHookTimingUsesExactReaction() {
  FishState s = biteAfter(100);
  EXPECT_TRUE(s.phase == FISH_BITE && s.phaseMs == 100);
  fishStep(s, 200);
  fishTap(s);
  EXPECT_TRUE(s.phase == FISH_RESULT && s.reactMs == 300 && s.result == FISHRES_RARE);
  EXPECT_TRUE(s.score == 4);
}

static void testFishWindowEdges() {
  FishState late = biteAfter(FISH_REACT_WINDOW_MS - 1);
  fishTap(late);
  EXPECT_TRUE(late.result == FISHRES_SMALL);
  FishState gone = biteAfter(FISH_REACT_WINDOW_MS);
  EXPECT_TRUE(gone.phase == FISH_RESULT && gone.result == FISHRES_AWAY && gone.score == 0);
}

static void testFishEarlyTapWastesTheCast() {
  FishState s;
  fishInit(s, 5);
  fishTap(s);
  fishStep(s, 100);
  fishTap(s);
  EXPECT_TRUE(s.result == FISHRES_EARLY && s.score == 0 && s.casts == 1);
}

static void testFishRoundEndsAfterFiveCasts() {
  FishState s;
  fishInit(s, 8);
  for (int i = 0; i < FISH_CASTS; i++) {
    fishTap(s);
    fishStep(s, s.waitMs);
    fishTap(s);
    fishStep(s, FISH_RESULT_MS);
  }
  EXPECT_TRUE(s.phase == FISH_DONE && s.casts == FISH_CASTS);
  EXPECT_TRUE(!fishCast(s));
}

// ---- tilt ----

static bool layoutIsValid(const TiltState &s) {
  if (tiltDist(s.goalX, s.goalY, TILT_CX, TILT_CY) > TILT_PLATE_R - TILT_GOAL_R) return false;
  if (s.holeCount < 1 || s.holeCount > TILT_MAX_HOLES) return false;
  for (uint8_t h = 0; h < s.holeCount; h++) {
    if (tiltDist(s.holes[h].x, s.holes[h].y, TILT_CX, TILT_CY) > TILT_PLATE_R - TILT_HOLE_R - 45) return false;
    if (tiltDist(s.holes[h].x, s.holes[h].y, s.goalX, s.goalY) < TILT_GOAL_R + TILT_HOLE_R + 40) return false;
    if (tiltDist(s.holes[h].x, s.holes[h].y, s.px, s.py) < TILT_HOLE_R + TILT_BALL_R + 40) return false;
    for (uint8_t o = h + 1; o < s.holeCount; o++)
      if (tiltDist(s.holes[h].x, s.holes[h].y, s.holes[o].x, s.holes[o].y) < 2 * TILT_HOLE_R + 40) return false;
  }
  return true;
}

static bool layoutsStayValidForManySeeds() {
  for (uint32_t seed = 1; seed <= 60; seed++) {
    TiltState s;
    tiltInit(s, seed);
    for (int n = 0; n < 12; n++) {
      if (!layoutIsValid(s)) return false;
      s.score = (uint16_t)(n * 2);  // more holes later in the round
      s.px = TILT_CX + (int)(tiltRand(s) % 100) - 50;
      s.py = TILT_CY + (int)(tiltRand(s) % 100) - 50;
      tiltPlaceLayout(s);
    }
  }
  return true;
}

// Breadth-first search on a coarse grid: can the ball roll from its start to the goal
// without touching a hole?
static bool goalIsReachable(const TiltState &s) {
  const int cell = 8, n = 2 * TILT_PLATE_R / cell + 1;
  static bool seen[2 * TILT_PLATE_R / 8 + 1][2 * TILT_PLATE_R / 8 + 1];
  static int qx[(2 * TILT_PLATE_R / 8 + 1) * (2 * TILT_PLATE_R / 8 + 1)];
  static int qy[(2 * TILT_PLATE_R / 8 + 1) * (2 * TILT_PLATE_R / 8 + 1)];
  for (int i = 0; i < n; i++)
    for (int j = 0; j < n; j++) seen[i][j] = false;
  int head = 0, tail = 0;
  int sx = (int)(s.px - (TILT_CX - TILT_PLATE_R)) / cell, sy = (int)(s.py - (TILT_CY - TILT_PLATE_R)) / cell;
  seen[sx][sy] = true;
  qx[tail] = sx;
  qy[tail++] = sy;
  while (head < tail) {
    int cx = qx[head], cy = qy[head++];
    float wx = TILT_CX - TILT_PLATE_R + cx * cell, wy = TILT_CY - TILT_PLATE_R + cy * cell;
    if (tiltDist(wx, wy, s.goalX, s.goalY) < TILT_GOAL_R - 6) return true;
    const int dx[4] = { 1, -1, 0, 0 }, dy[4] = { 0, 0, 1, -1 };
    for (int d = 0; d < 4; d++) {
      int nx = cx + dx[d], ny = cy + dy[d];
      if (nx < 0 || ny < 0 || nx >= n || ny >= n || seen[nx][ny]) continue;
      float px = TILT_CX - TILT_PLATE_R + nx * cell, py = TILT_CY - TILT_PLATE_R + ny * cell;
      if (tiltDist(px, py, TILT_CX, TILT_CY) > TILT_PLATE_R - TILT_BALL_R) continue;
      bool blocked = false;
      for (uint8_t h = 0; h < s.holeCount; h++)
        if (tiltDist(px, py, s.holes[h].x, s.holes[h].y) < TILT_HOLE_R + 6) blocked = true;
      if (blocked) continue;
      seen[nx][ny] = true;
      qx[tail] = nx;
      qy[tail++] = ny;
    }
  }
  return false;
}

static bool allSeedsHaveAReachableGoal() {
  for (uint32_t seed = 1; seed <= 80; seed++) {
    TiltState s;
    tiltInit(s, seed);
    s.score = 9;
    tiltPlaceLayout(s);
    if (!goalIsReachable(s)) return false;
  }
  return true;
}

static void testTiltLayoutIsFairAndReachable() {
  EXPECT_TRUE(layoutsStayValidForManySeeds());
  EXPECT_TRUE(allSeedsHaveAReachableGoal());
}

static void testTiltInputClampAndDeadzone() {
  EXPECT_TRUE(tiltClampDeadzone(0.03f) == 0.0f);
  EXPECT_TRUE(tiltClampDeadzone(-0.04f) == 0.0f);
  EXPECT_TRUE(fabsf(tiltClampDeadzone(5.0f) - (TILT_MAX_TILT - TILT_DEADZONE)) < 1e-6f);
  EXPECT_TRUE(fabsf(tiltClampDeadzone(-5.0f) + (TILT_MAX_TILT - TILT_DEADZONE)) < 1e-6f);
  float tx, ty;
  tiltFromDrag(110, -220, &tx, &ty);
  EXPECT_TRUE(fabsf(tx - TILT_MAX_TILT) < 1e-6f && ty < -TILT_MAX_TILT);
  // board-verified: forward (ball up) = ax < 0, backward (down) = ax > 0, right = ay < 0, left = ay > 0
  tiltAxisMap(-0.2f, 0.0f, &tx, &ty);
  EXPECT_TRUE(fabsf(tx) < 1e-6f && fabsf(ty + 0.2f) < 1e-6f);   // forward: up
  tiltAxisMap(0.2f, 0.0f, &tx, &ty);
  EXPECT_TRUE(fabsf(tx) < 1e-6f && fabsf(ty - 0.2f) < 1e-6f);   // backward: down
  tiltAxisMap(0.0f, -0.1f, &tx, &ty);
  EXPECT_TRUE(fabsf(tx - 0.1f) < 1e-6f && fabsf(ty) < 1e-6f);   // right: right
  tiltAxisMap(0.0f, 0.1f, &tx, &ty);
  EXPECT_TRUE(fabsf(tx + 0.1f) < 1e-6f && fabsf(ty) < 1e-6f);   // left: left
}

static void feedSteady(TiltCalib &c, float ax, float ay, int ms) {
  for (int t = 0; t < ms && c.active; t += 25) tiltCalibFeed(c, 25, true, ax, ay);
}

static void testTiltCalibrationBaselineAndZeroAtRest() {
  TiltCalib c = TiltCalib();
  tiltCalibBegin(c, TILT_CALIB_START_MS);
  EXPECT_TRUE(c.active && tiltCalibPercent(c) == 0);
  feedSteady(c, 0.35f, -0.2f, 2000);
  EXPECT_TRUE(!c.active);
  EXPECT_TRUE(fabsf(c.baseX - 0.35f) < 1e-5f && fabsf(c.baseY + 0.2f) < 1e-5f);
  float rx, ry, tx, ty;
  tiltRelative(c, 0.35f, -0.2f, &rx, &ry);
  tiltAxisMap(rx, ry, &tx, &ty);
  EXPECT_TRUE(tiltClampDeadzone(tx) == 0.0f && tiltClampDeadzone(ty) == 0.0f);
  // symmetric response around the slanted rest pose
  float px, py, mx, my;
  tiltRelative(c, 0.35f + 0.2f, -0.2f + 0.1f, &rx, &ry);
  tiltAxisMap(rx, ry, &px, &py);
  tiltRelative(c, 0.35f - 0.2f, -0.2f - 0.1f, &rx, &ry);
  tiltAxisMap(rx, ry, &mx, &my);
  EXPECT_TRUE(fabsf(px + mx) < 1e-5f && fabsf(py + my) < 1e-5f && fabsf(px) > 0.05f && fabsf(py) > 0.1f);
}

static void testTiltCalibrationNoiseIsAveraged() {
  TiltCalib c = TiltCalib();
  tiltCalibBegin(c, TILT_CALIB_START_MS);
  for (int i = 0; i < 100 && c.active; i++) tiltCalibFeed(c, 25, true, 0.1f + ((i & 1) ? 0.02f : -0.02f), 0.3f);
  EXPECT_TRUE(!c.active && fabsf(c.baseX - 0.1f) < 0.01f && fabsf(c.baseY - 0.3f) < 1e-5f);
}

static void testTiltCalibrationRestartsWhenUnsteady() {
  TiltCalib c = TiltCalib();
  tiltCalibBegin(c, TILT_CALIB_START_MS);
  feedSteady(c, 0.0f, 0.0f, 600);
  EXPECT_TRUE(c.active && tiltCalibPercent(c) > 50);
  tiltCalibFeed(c, 25, true, 0.5f, 0.5f);  // a jolt: averaging restarts with this sample
  EXPECT_TRUE(c.active && c.n == 1 && tiltCalibPercent(c) < 10);
  feedSteady(c, 0.5f, 0.5f, 2000);
  EXPECT_TRUE(!c.active && fabsf(c.baseX - 0.5f) < 1e-5f && fabsf(c.baseY - 0.5f) < 1e-5f);
}

static void testTiltCalibrationTimeoutAndInvalidSamples() {
  TiltCalib c = TiltCalib();
  c.baseX = 0.3f;
  c.baseY = 0.1f;
  tiltCalibBegin(c, TILT_CALIB_START_MS);
  // never a valid sample: no division by zero, the previous baseline is kept
  bool fin = false;
  for (int t = 0; t < 4000 && !fin; t += 25) fin = tiltCalibFeed(c, 25, false, 9.0f, 9.0f);
  EXPECT_TRUE(fin && !c.active && c.baseX == 0.3f && c.baseY == 0.1f);
  EXPECT_TRUE(!tiltCalibFeed(c, 25, true, 1.0f, 1.0f));  // inactive: ignored
  EXPECT_TRUE(c.baseX == 0.3f);
  // invalid samples are not averaged in; constant jolting ends at the timeout with an average
  tiltCalibBegin(c, TILT_CALIB_START_MS);
  int i = 0;
  fin = false;
  for (int t = 0; t < 5000 && !fin; t += 25, i++) {
    fin = tiltCalibFeed(c, 25, (i % 2) == 0, (i / 2 % 2) ? 0.4f : -0.4f, 7.0f);
    if (!fin && (i % 2)) EXPECT_TRUE(c.n <= 2);
  }
  EXPECT_TRUE(fin && c.elapsedMs >= TILT_CALIB_TIMEOUT_MS && c.elapsedMs < TILT_CALIB_TIMEOUT_MS + 50);
  EXPECT_TRUE(fabsf(c.baseY - 7.0f) < 1e-4f);
}

static void testTiltCalibratedBallStaysPutOnASlant() {
  TiltCalib c = TiltCalib();
  tiltCalibBegin(c, TILT_CALIB_RECENTER_MS);
  feedSteady(c, 0.35f, -0.2f, 1000);
  TiltState s;
  tiltInit(s, 11);
  float rx, ry, tx, ty;
  tiltRelative(c, 0.35f, -0.2f, &rx, &ry);
  tiltAxisMap(rx, ry, &tx, &ty);
  for (int i = 0; i < 100; i++) tiltStep(s, 20, tx, ty);
  EXPECT_TRUE(s.px == TILT_CX && s.py == TILT_CY);
}

static TiltState tiltRun(uint32_t seed, float tx, float ty, int ms) {
  TiltState s;
  tiltInit(s, seed);
  for (int i = 0; i < ms / 20; i++) tiltStep(s, 20, tx, ty);
  return s;
}

static void testTiltIsDeterministicForASeed() {
  TiltState a = tiltRun(5, 0.3f, -0.2f, 6000);
  TiltState b = tiltRun(5, 0.3f, -0.2f, 6000);
  EXPECT_TRUE(a.px == b.px && a.py == b.py && a.score == b.score && a.falls == b.falls && a.rng == b.rng);
}

static bool ballNeverLeavesThePlateOrExceedsTheCap() {
  TiltState s;
  tiltInit(s, 3);
  for (int i = 0; i < 3000; i++) {
    tiltStep(s, 10, (i / 400) % 2 ? 0.5f : -0.5f, (i / 250) % 2 ? 0.5f : -0.5f);
    if (tiltDist(s.px, s.py, TILT_CX, TILT_CY) > TILT_PLATE_R) return false;
    if (sqrtf(s.vx * s.vx + s.vy * s.vy) > TILT_SPEED_CAP + 1.0f) return false;
  }
  return true;
}

static void testTiltBoundsAndSpeedCap() {
  EXPECT_TRUE(ballNeverLeavesThePlateOrExceedsTheCap());
}

static void testTiltFrictionStopsABallAndLevelPlateKeepsItStill() {
  TiltState s;
  tiltInit(s, 4);
  s.holeCount = 0;
  s.goalX = 400;  // out of the way
  s.goalY = 400;
  s.vx = 200;
  tiltStep(s, 3000, 0, 0);
  EXPECT_TRUE(fabsf(s.vx) < 3.0f);
  TiltState level = tiltRun(4, 0.02f, -0.03f, 4000);  // within the deadzone
  EXPECT_TRUE(level.px == TILT_CX && level.py == TILT_CY);
}

static void testTiltHoleCostsARespawnAndGoalScores() {
  TiltState s;
  tiltInit(s, 6);
  s.px = s.holes[0].x;
  s.py = s.holes[0].y;
  EXPECT_TRUE(tiltStep(s, 10, 0, 0) == TILT_EV_HOLE);
  EXPECT_TRUE(s.respawnMs > 0 && s.score == 0 && s.px == TILT_CX);
  tiltStep(s, 400, 0.5f, 0.5f);  // tilt is ignored while respawning
  EXPECT_TRUE(s.px == TILT_CX && s.py == TILT_CY);
  tiltStep(s, TILT_RESPAWN_MS, 0, 0);
  EXPECT_TRUE(s.respawnMs == 0);
  int gx = s.goalX, gy = s.goalY;
  s.px = (float)gx;
  s.py = (float)gy;
  EXPECT_TRUE(tiltStep(s, 10, 0, 0) == TILT_EV_GOAL);
  EXPECT_TRUE(s.score == 1 && (s.goalX != gx || s.goalY != gy));
}

static void testTiltRoundEnds() {
  TiltState s;
  tiltInit(s, 8);
  tiltStep(s, TILT_ROUND_MS + 50, 0, 0);
  EXPECT_TRUE(s.done);
}

// ---- rhythm ----

static bool patternIsFair(const RhythmState &s) {
  if (s.count < 20 || s.count > RHY_MAX_NOTES) return false;
  if (s.bpm < 100 || s.bpm > 130) return false;
  uint8_t run = 1;
  for (uint8_t i = 0; i < s.count; i++) {
    if (s.notes[i].lane >= RHY_LANES || s.notes[i].dueMs < RHY_LEADIN_MS || s.notes[i].dueMs > RHY_LAST_NOTE_MS) return false;
    if (i == 0) continue;
    if (s.notes[i].dueMs < s.notes[i - 1].dueMs + RHY_MIN_GAP_STEPS * s.stepMs) return false;
    run = (s.notes[i].lane == s.notes[i - 1].lane) ? (uint8_t)(run + 1) : (uint8_t)1;
    if (run > 2) return false;
  }
  return s.endMs <= RHY_ROUND_MS;
}

static bool allSeedsGiveFairPatterns() {
  for (uint32_t seed = 1; seed <= 200; seed++) {
    RhythmState s;
    rhythmInit(s, seed);
    if (!patternIsFair(s)) return false;
  }
  return true;
}

static void testRhythmPatternsAreFairAndSeeded() {
  EXPECT_TRUE(allSeedsGiveFairPatterns());
  RhythmState a, b, c;
  rhythmInit(a, 77);
  rhythmInit(b, 77);
  rhythmInit(c, 78);
  EXPECT_TRUE(a.count == b.count && a.notes[3].dueMs == b.notes[3].dueMs && a.notes[3].lane == b.notes[3].lane);
  EXPECT_TRUE(a.rng != c.rng);
}

static RhythmState rhythmWithNote(uint8_t lane, uint32_t due) {
  RhythmState s;
  rhythmInit(s, 1);
  s.count = 1;
  s.notes[0].dueMs = due;
  s.notes[0].lane = lane;
  s.notes[0].state = RHY_PENDING;
  s.endMs = due + 5000;
  return s;
}

static void testRhythmJudgementWindows() {
  const uint32_t due = 5000;
  struct Case { int offset; uint8_t expected; };
  const Case cases[] = {
    { 0, RHY_J_PERFECT }, { RHY_PERFECT_MS, RHY_J_PERFECT }, { -RHY_PERFECT_MS, RHY_J_PERFECT },
    { RHY_PERFECT_MS + 1, RHY_J_GOOD }, { -(RHY_GOOD_MS), RHY_J_GOOD }, { RHY_GOOD_MS, RHY_J_GOOD },
    { RHY_GOOD_MS + 1, RHY_NONE }, { -(RHY_GOOD_MS + 1), RHY_NONE },
  };
  for (const Case &c : cases) {
    RhythmState s = rhythmWithNote(1, due);
    EXPECT_TRUE(rhythmTap(s, 1, (uint32_t)((int)due + c.offset)) == c.expected);
  }
  RhythmState wrong = rhythmWithNote(1, due);
  EXPECT_TRUE(rhythmTap(wrong, 0, due) == RHY_NONE);
}

static void testRhythmNoteIsJudgedOnceAndMissesCountAfterTheWindow() {
  RhythmState s = rhythmWithNote(2, 5000);
  EXPECT_TRUE(rhythmTap(s, 2, 5000) == RHY_J_PERFECT);
  EXPECT_TRUE(rhythmTap(s, 2, 5010) == RHY_NONE);
  RhythmState m = rhythmWithNote(0, 5000);
  EXPECT_TRUE(rhythmStep(m, 5000 + RHY_GOOD_MS) == 0);
  EXPECT_TRUE(rhythmStep(m, 5000 + RHY_GOOD_MS + 1) == 1);
  EXPECT_TRUE(m.misses == 1 && m.combo == 0 && m.notes[0].state == RHY_MISS);
  EXPECT_TRUE(rhythmTap(m, 0, 5000 + RHY_GOOD_MS + 20) == RHY_NONE);
}

static void testRhythmComboAndMultiplier() {
  EXPECT_TRUE(rhythmMultiplier(0) == 1 && rhythmMultiplier(9) == 1);
  EXPECT_TRUE(rhythmMultiplier(10) == 2 && rhythmMultiplier(24) == 2);
  EXPECT_TRUE(rhythmMultiplier(25) == 3);
  RhythmState s;
  rhythmInit(s, 9);
  for (uint8_t i = 0; i < s.count; i++) rhythmTap(s, s.notes[i].lane, s.notes[i].dueMs);
  EXPECT_TRUE(s.perfects == s.count && s.misses == 0 && s.bestCombo == s.count);
  EXPECT_TRUE(s.score > s.count * 2 && s.score <= 255);
}

static void testRhythmMissBreaksComboAndRoundEnds() {
  RhythmState s = rhythmWithNote(0, 3000);
  s.count = 2;
  s.notes[1].dueMs = 4000;
  s.notes[1].lane = 0;
  s.notes[1].state = RHY_PENDING;
  rhythmTap(s, 0, 3000);
  EXPECT_TRUE(s.combo == 1);
  rhythmStep(s, 4000 + RHY_GOOD_MS + 1);
  EXPECT_TRUE(s.combo == 0 && s.misses == 1);
  rhythmStep(s, s.endMs);
  EXPECT_TRUE(s.done);
}

int main() {
  testPickerTable();
  testPagerClampsAtBothEnds();
  testLanesPatternAlwaysHasAFreeLane();
  testLanesBotNeverCrashes();
  testLanesAreDeterministicForASeed();
  testLanesDodgeCrashAndStun();
  testLanesParryWindowEdges();
  testLanesShieldCooldownAndSpeedRamp();
  testLanesRoundEnds();
  testFishWaitIsWithinRangeAndSeeded();
  testFishReactionSizes();
  testFishHookTimingUsesExactReaction();
  testFishWindowEdges();
  testFishEarlyTapWastesTheCast();
  testFishRoundEndsAfterFiveCasts();
  testTiltLayoutIsFairAndReachable();
  testTiltInputClampAndDeadzone();
  testTiltCalibrationBaselineAndZeroAtRest();
  testTiltCalibrationNoiseIsAveraged();
  testTiltCalibrationRestartsWhenUnsteady();
  testTiltCalibrationTimeoutAndInvalidSamples();
  testTiltCalibratedBallStaysPutOnASlant();
  testTiltIsDeterministicForASeed();
  testTiltBoundsAndSpeedCap();
  testTiltFrictionStopsABallAndLevelPlateKeepsItStill();
  testTiltHoleCostsARespawnAndGoalScores();
  testTiltRoundEnds();
  testRhythmPatternsAreFairAndSeeded();
  testRhythmJudgementWindows();
  testRhythmNoteIsJudgedOnceAndMissesCountAfterTheWindow();
  testRhythmComboAndMultiplier();
  testRhythmMissBreaksComboAndRoundEnds();
  if (failures) return 1;
  std::cout << "minigame tests passed\n";
  return 0;
}
