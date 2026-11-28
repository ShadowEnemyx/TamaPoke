#include <iostream>

#include "idlepick.h"
#include "pmd_scale.h"

static int failures = 0;

#define EXPECT_TRUE(expr) do { \
  if (!(expr)) { \
    std::cerr << "FAIL: " << __FILE__ << ":" << __LINE__ << ": " << #expr << "\n"; \
    failures++; \
  } \
} while (0)

static const uint16_t ALL = IDLE_WALK_BIT | (1u << IDLEACT_POSE) | (1u << IDLEACT_HOP) |
                            (1u << IDLEACT_NOD) | (1u << IDLEACT_BREATH) | (1u << IDLEACT_SIT);

static int countKind(const IdleInput &in, uint16_t mask, uint8_t kind) {
  int n = 0;
  for (uint32_t seed = 0; seed < 2000; seed++)
    if (idlePick(in, mask, seed).kind == kind) n++;
  return n;
}

static bool onlyAllowed(uint16_t mask) {
  IdleInput in = { 90, 90, 90, 90, false };
  for (uint32_t seed = 0; seed < 2000; seed++) {
    IdlePick p = idlePick(in, mask, seed);
    if (p.kind == IDLE_WALK && !(mask & IDLE_WALK_BIT)) return false;
    if (p.kind == IDLE_GESTURE && !(mask & (1u << p.act))) return false;
  }
  return true;
}

static void testRespectsAvailabilityMask() {
  EXPECT_TRUE(onlyAllowed(0));
  EXPECT_TRUE(onlyAllowed(1u << IDLEACT_NOD));
  EXPECT_TRUE(onlyAllowed(IDLE_WALK_BIT | (1u << IDLEACT_SIT)));
}

static void testMoodChangesDistribution() {
  IdleInput happy = { 90, 95, 90, 90, false };
  IdleInput tired = { 90, 60, 10, 90, false };
  IdleInput night = { 90, 95, 90, 90, true };
  EXPECT_TRUE(countKind(happy, ALL, IDLE_WALK) > countKind(tired, ALL, IDLE_WALK));
  EXPECT_TRUE(countKind(happy, ALL, IDLE_WALK) > countKind(night, ALL, IDLE_WALK));
  EXPECT_TRUE(idlePick(tired, ALL, 1).slow);
  EXPECT_TRUE(!idlePick(happy, ALL, 1).slow);
}

// Pose, hop and nod: the actions that read as sniffing and digging.
static int countGestures(const IdleInput &in, uint16_t mask) {
  int n = 0;
  for (uint32_t seed = 0; seed < 2000; seed++) {
    IdlePick p = idlePick(in, mask, seed);
    if (p.kind == IDLE_GESTURE && (p.act == IDLEACT_POSE || p.act == IDLEACT_HOP || p.act == IDLEACT_NOD)) n++;
  }
  return n;
}

static void testExploreFavoursWalkAndGestures() {
  IdleInput calm = { 70, 70, 70, 70, false };
  IdleInput away = calm;
  away.explore = true;
  EXPECT_TRUE(countKind(away, ALL, IDLE_WALK) > countKind(calm, ALL, IDLE_WALK) + 300);
  EXPECT_TRUE(countGestures(away, ALL) > countGestures(calm, ALL));
  EXPECT_TRUE(countKind(away, ALL, IDLE_STAY) * 2 < countKind(calm, ALL, IDLE_STAY));
  // a tired pet still explores more than it would otherwise, but never poses or hops
  IdleInput tired = { 90, 60, 10, 90, false };
  IdleInput tiredAway = tired;
  tiredAway.explore = true;
  EXPECT_TRUE(countKind(tiredAway, ALL, IDLE_WALK) > countKind(tired, ALL, IDLE_WALK));
  for (uint32_t seed = 0; seed < 2000; seed++) {
    IdlePick p = idlePick(tiredAway, ALL, seed);
    EXPECT_TRUE(!(p.kind == IDLE_GESTURE && (p.act == IDLEACT_POSE || p.act == IDLEACT_HOP)));
  }
  // exploring pauses are shorter
  EXPECT_TRUE(idlePick(away, ALL, 77).holdMs < 5000 * 2 / 3 + 1);
}

static void testExploreStillRespectsAvailabilityMask() {
  IdleInput away = { 90, 90, 90, 90, false, true };
  for (uint32_t seed = 0; seed < 500; seed++) {
    IdlePick p = idlePick(away, 1u << IDLEACT_NOD, seed);
    EXPECT_TRUE(p.kind != IDLE_WALK);
    EXPECT_TRUE(p.kind != IDLE_GESTURE || p.act == IDLEACT_NOD);
  }
}

static void testDeterministicForSeed() {
  IdleInput in = { 50, 50, 50, 50, false };
  IdlePick a = idlePick(in, ALL, 1234), b = idlePick(in, ALL, 1234);
  EXPECT_TRUE(a.kind == b.kind && a.act == b.act && a.holdMs == b.holdMs);
  EXPECT_TRUE(a.holdMs >= 2000 && a.holdMs < 5000);
}

static void testPmdScaleKeepsApparentSize() {
  // Charmander (p004): idle 32x40, Hop canvas 32x88 with content rows 2..50.
  EXPECT_TRUE(pmdIdleScale(40, 5) == 4);
  EXPECT_TRUE(pmdHopScale(40, 10, 50, 2, 5, 233, 304) == 4);  // hop keeps idle zoom
  EXPECT_TRUE(pmdHopScale(40, 10, 50, 2, 5, 356, 304) == 4);  // right end of the walk range
  EXPECT_TRUE(pmdHopScale(40, 10, 50, 2, 5, 110, 304) == 4);
  // Other actions keep the canvas rule: the 88 px canvas would shrink, so this
  // is exactly the old behavior for them.
  EXPECT_TRUE(pmdActScale(40, 88, 5) == 2);
  EXPECT_TRUE(pmdActScale(40, 40, 5) == 4);
  EXPECT_TRUE(pmdActScale(0, 10, 5) == 5);
  // Hop shrinks (never below 2) when its apex would leave the round display.
  EXPECT_TRUE(pmdHopScale(40, 10, 50, 2, 5, 233, 120) < 4);
  EXPECT_TRUE(pmdHopScale(32, 10, 50, 2, 5, 233, 304) == 4);  // 5x would reach row 54, over the header
  EXPECT_TRUE(pmdHopScale(40, 10, 50, 2, 5, 233, 40) == 2);
  EXPECT_TRUE(!pmdHopFits(10, 50, 2, 4, 233, 120));
  EXPECT_TRUE(pmdHopFits(10, 50, 2, 4, 233, 304));
  EXPECT_TRUE(pmdHopScale(40, 10, 50, 2, 2, 233, 394) == 2);  // minigame cap
}

int main() {
  testPmdScaleKeepsApparentSize();
  testRespectsAvailabilityMask();
  testMoodChangesDistribution();
  testExploreFavoursWalkAndGestures();
  testExploreStillRespectsAvailabilityMask();
  testDeterministicForSeed();
  if (failures) {
    std::cerr << failures << " test failures\n";
    return 1;
  }
  std::cout << "All idlepick tests passed\n";
  return 0;
}
