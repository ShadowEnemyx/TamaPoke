#include <iostream>
#include <string.h>

#include "adventure_ui.h"

uint32_t gMockMillis = 0;
SerialMock Serial;

static int failures = 0;

#define EXPECT_TRUE(expr) do { \
  if (!(expr)) { \
    std::cerr << "FAIL: " << __FILE__ << ":" << __LINE__ << ": " << #expr << "\n"; \
    failures++; \
  } \
} while (0)

#define EXPECT_EQ(actual, expected) do { \
  auto a = (actual); \
  auto e = (expected); \
  if (!(a == e)) { \
    std::cerr << "FAIL: " << __FILE__ << ":" << __LINE__ << ": " << #actual \
              << " was " << +a << ", expected " << +e << "\n"; \
    failures++; \
  } \
} while (0)

static Pet hatchedPet(int16_t dex) {
  Pet pet;
  pet.chooseStarter(dex);
  pet.eggTap();
  pet.eggTap();
  pet.eggTap();
  pet.energy = 100;
  return pet;
}

static void testPagesFollowTheTripState() {
  EXPECT_EQ(adventurePageCount(false), 5);
  EXPECT_EQ(adventurePageCount(true), 6);
  EXPECT_EQ(adventurePageAt(false, 0).kind, ADV_PAGE_DEST);
  EXPECT_EQ(adventurePageAt(false, 2).site, EXP_SITE_FOREST);
  EXPECT_EQ(adventurePageAt(false, 3).kind, ADV_PAGE_BAG);
  EXPECT_EQ(adventurePageAt(false, 4).kind, ADV_PAGE_JOURNAL);
  EXPECT_EQ(adventurePageAt(true, 3).kind, ADV_PAGE_TRIP);
  EXPECT_EQ(adventurePageAt(true, 4).kind, ADV_PAGE_BAG);
  EXPECT_EQ(adventurePageAt(true, 5).kind, ADV_PAGE_JOURNAL);
  EXPECT_EQ(adventurePageAt(true, 200).kind, ADV_PAGE_JOURNAL);  // clamped
  EXPECT_EQ(adventureTripPageIndex(false), ADV_PAGE_NONE);
}

static void testOpenPageAndRemap() {
  EXPECT_EQ(adventureOpenPage(ADV_PAGE_NONE, false), 0);
  EXPECT_EQ(adventureOpenPage(4, false), 4);   // remembers the last page
  EXPECT_EQ(adventureOpenPage(5, false), 0);   // that page no longer exists
  EXPECT_EQ(adventureOpenPage(1, true), 3);    // the TRIP page wins while away or ready
  EXPECT_EQ(adventureRemapPage(3, false, true), 4);  // BAG stays BAG when TRIP appears
  EXPECT_EQ(adventureRemapPage(4, false, true), 5);
  EXPECT_EQ(adventureRemapPage(1, false, true), 1);
  EXPECT_EQ(adventureRemapPage(3, true, false), 0);  // TRIP disappears: first destination
  EXPECT_EQ(adventureRemapPage(5, true, false), 4);  // JOURNAL stays JOURNAL
  EXPECT_EQ(adventureRemapPage(2, true, false), 2);
  EXPECT_EQ(adventureRemapPage(2, true, true), 2);
}

static void testTripVisibleWhileAwayOrReady() {
  Pet pet = hatchedPet(4);
  EXPECT_TRUE(!adventureTripVisible(pet, 1000));
  EXPECT_TRUE(pet.startExpedition(15, 1000, 99, 0));
  EXPECT_TRUE(adventureTripVisible(pet, 1100));  // away
  EXPECT_TRUE(adventureTripVisible(pet, 1900));  // ready
  EXPECT_TRUE(pet.claimExpedition(1900) != EXP_ITEM_NONE);
  EXPECT_TRUE(!adventureTripVisible(pet, 1900));
}

static void testDestinationsMatchTheRewardTables() {
  for (uint8_t d = 0; d < ADV_DEST_COUNT; d++) {
    const AdvDest &dest = ADV_DEST[d];
    uint8_t seen = 0;
    for (uint8_t roll = 0; roll < 4; roll++) {
      Pet pet = hatchedPet(4);
      EXPECT_TRUE(pet.startExpedition(15, 1000, 99, roll, (ExpeditionSite)dest.site));  // 99: no training luck
      seen |= (uint8_t)(1 << pet.expeditionRewardItem);
    }
    uint8_t listed = 0;
    for (uint8_t i = 0; i < dest.findCount; i++) listed |= (uint8_t)(1 << dest.finds[i]);
    EXPECT_EQ(seen, listed);
  }
  EXPECT_EQ(adventureDest(EXP_SITE_VOLCANO).biome, ADV_BIOME_VOLCANO);
  EXPECT_EQ(adventureDest(EXP_SITE_COAST).biome, ADV_BIOME_COAST);
  EXPECT_EQ(adventureDest(EXP_SITE_FOREST).biome, ADV_BIOME_FOREST);
  EXPECT_EQ(adventureDest(EXP_SITE_NONE).site, EXP_SITE_COAST);  // unknown id falls back
}

static void testChipsAndGoReasons() {
  Pet pet = hatchedPet(4);
  EXPECT_EQ(adventureChipMask(pet, 1000), 7);
  EXPECT_EQ(adventureGoReason(pet, 60, 1000), ADV_GO_OK);

  pet.energy = 25;  // 15 and 30 min fit (12, 20), 60 min needs 32
  EXPECT_EQ(adventureChipMask(pet, 1000), 3);
  EXPECT_EQ(adventureGoReason(pet, 60, 1000), ADV_GO_NEED_ENERGY);
  EXPECT_EQ(adventureChipPick(2, 3), 1);  // selected chip no longer affordable: the longest that is
  EXPECT_EQ(adventureChipPick(0, 3), 0);  // an affordable selection stays
  EXPECT_EQ(adventureChipPick(1, 0), 1);  // nothing affordable: unchanged

  pet.energy = 100;
  pet.sleeping = true;
  EXPECT_EQ(adventureChipMask(pet, 1000), 0);
  EXPECT_EQ(adventureGoReason(pet, 15, 1000), ADV_GO_SLEEPING);
  pet.sleeping = false;

  for (uint8_t i = 0; i < EXP_ITEM_COUNT; i++) pet.itemCounts[i] = EXP_ITEM_MAX;
  EXPECT_EQ(adventureChipMask(pet, 1000), 0);
  EXPECT_EQ(adventureGoReason(pet, 15, 1000), ADV_GO_BAG_FULL);
  for (uint8_t i = 0; i < EXP_ITEM_COUNT; i++) pet.itemCounts[i] = 0;

  EXPECT_TRUE(pet.startExpedition(15, 1000, 99, 0));
  EXPECT_EQ(adventureChipMask(pet, 1100), 0);
  EXPECT_EQ(adventureGoReason(pet, 15, 1100), ADV_GO_AWAY);
  EXPECT_EQ(adventureGoReason(pet, 15, 1900), ADV_GO_READY);

  Pet egg;
  EXPECT_EQ(adventureGoReason(egg, 15, 1000), ADV_GO_BLOCKED);
}

static void testBadgeState() {
  Pet egg;
  EXPECT_EQ(adventureBadgeState(egg, 1000, false), ADV_BADGE_HIDDEN);

  Pet pet = hatchedPet(4);
  EXPECT_EQ(adventureBadgeState(pet, 1000, false), ADV_BADGE_IDLE);
  EXPECT_EQ(adventureBadgeState(pet, 1000, true), ADV_BADGE_HIDDEN);  // a dialog is up
  pet.ceremony = CER_FAREWELL;
  EXPECT_EQ(adventureBadgeState(pet, 1000, false), ADV_BADGE_HIDDEN);
  pet.ceremony = CER_NONE;
  EXPECT_TRUE(pet.startExpedition(30, 1000, 99, 0));
  EXPECT_EQ(adventureBadgeState(pet, 1100, false), ADV_BADGE_AWAY);
  EXPECT_EQ(adventureBadgeState(pet, 2800, false), ADV_BADGE_READY);
  EXPECT_EQ(adventureBadgeState(pet, 2800, true), ADV_BADGE_HIDDEN);
  pet.sleeping = true;  // the badge stays visible while the pet sleeps
  EXPECT_EQ(adventureBadgeState(pet, 1100, false), ADV_BADGE_AWAY);
}

static void testTimeLeftText() {
  char b[12];
  adventureTimeLeftText(b, sizeof(b), 754);
  EXPECT_TRUE(!strcmp(b, "12:34"));
  adventureTimeLeftText(b, sizeof(b), 0);
  EXPECT_TRUE(!strcmp(b, "00:00"));
  adventureTimeLeftText(b, sizeof(b), 1199);
  EXPECT_TRUE(!strcmp(b, "19:59"));
  adventureTimeLeftText(b, sizeof(b), 1200);
  EXPECT_TRUE(!strcmp(b, "20m"));
  adventureTimeLeftText(b, sizeof(b), 2641);
  EXPECT_TRUE(!strcmp(b, "45m"));  // rounded up
  adventureTimeLeftText(b, sizeof(b), 3600);
  EXPECT_TRUE(!strcmp(b, "60m"));
}

static void testProgress() {
  Pet pet = hatchedPet(4);
  EXPECT_EQ(adventureProgressPermille(pet, 1000), 0);
  EXPECT_TRUE(pet.startExpedition(15, 1000, 99, 0));  // ends at 1900
  EXPECT_EQ(adventureProgressPermille(pet, 1000), 0);
  EXPECT_EQ(adventureProgressPermille(pet, 1450), 500);
  EXPECT_EQ(adventureProgressPermille(pet, 1900), 1000);
  EXPECT_EQ(adventureProgressPermille(pet, 5000), 1000);
  EXPECT_EQ(adventureProgressPermille(pet, 500), 0);  // clock before the start
  EXPECT_EQ(adventureSecondsLeft(pet, 1450), 450u);
  EXPECT_EQ(adventureSecondsLeft(pet, 2000), 0u);
}

static void testBounceStaysSmall() {
  uint8_t peak = 0;
  for (uint32_t t = 0; t < 3200; t += 20) {
    uint8_t b = adventureBounce(t);
    if (b > peak) peak = b;
  }
  EXPECT_EQ(peak, 3);
  EXPECT_EQ(adventureBounce(1000), 0);  // at rest between hops
}

static bool rectInside(const AdvRect &r, int radius) {
  return advInsideCircle(r.x, r.y, radius) && advInsideCircle(r.x + r.w, r.y, radius) &&
         advInsideCircle(r.x, r.y + r.h, radius) && advInsideCircle(r.x + r.w, r.y + r.h, radius);
}

static bool overlap(const AdvRect &a, const AdvRect &b) {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}

static bool pageRowsValid(const AdvRect *rows, int n) {
  for (int i = 0; i < n; i++) {
    if (!rectInside(rows[i], 228)) return false;
    if (rows[i].y + rows[i].h > ADV_DOTS_Y - 6) return false;  // clear of the pager dots
    for (int j = i + 1; j < n; j++)
      if (overlap(rows[i], rows[j])) return false;
  }
  return true;
}

static void testPageLayoutsFitTheRoundPanel() {
  EXPECT_TRUE(pageRowsValid(ADV_RECTS_DEST, ADV_D_COUNT));
  EXPECT_TRUE(pageRowsValid(ADV_RECTS_TRIP, ADV_T_COUNT));
  EXPECT_TRUE(pageRowsValid(ADV_RECTS_BAG, ADV_B_COUNT));
  EXPECT_TRUE(pageRowsValid(ADV_RECTS_JOURNAL, ADV_J_COUNT));
  EXPECT_TRUE(rectInside(ADV_NAV_PREV, 233));
  EXPECT_TRUE(rectInside(ADV_NAV_CLOSE, 233));
  EXPECT_TRUE(rectInside(ADV_NAV_NEXT, 233));
}

static void testTouchTargetsAreLargeEnough() {
  for (uint8_t i = ADV_D_CHIP0; i <= ADV_D_GO; i++) {
    EXPECT_TRUE(ADV_RECTS_DEST[i].w >= 44 && ADV_RECTS_DEST[i].h >= 44);
  }
  EXPECT_TRUE(ADV_RECTS_TRIP[ADV_T_CLAIM].w >= 44 && ADV_RECTS_TRIP[ADV_T_CLAIM].h >= 44);
  for (uint8_t i = ADV_B_TILE0; i <= ADV_B_TILE3; i++) {
    EXPECT_TRUE(ADV_RECTS_BAG[i].w >= 44 && ADV_RECTS_BAG[i].h >= 44);
  }
  EXPECT_TRUE(ADV_NAV_PREV.h >= 44 && ADV_NAV_CLOSE.h >= 44 && ADV_NAV_NEXT.h >= 44);
}

static bool rectInsidePoly(int x, int y, int w, int h) {
  const AdvPoint *p = ADV_BADGE_POLY;
  return advInsidePoly(p, 4, x, y) && advInsidePoly(p, 4, x + w, y) &&
         advInsidePoly(p, 4, x, y + h) && advInsidePoly(p, 4, x + w, y + h);
}

static void testBadgeSitsClearOfTheOtherMainScreenElements() {
  const AdvPoint *p = ADV_BADGE_POLY;
  int minX = 999, maxX = -1, minY = 999, maxY = -1;
  for (int i = 0; i < 4; i++) {
    if (p[i].x < minX) minX = p[i].x;
    if (p[i].x > maxX) maxX = p[i].x;
    if (p[i].y < minY) minY = p[i].y;
    if (p[i].y > maxY) maxY = p[i].y;
  }
  // content: every row is centred on the slanted centre line, with equal margins left and right
  const int iy = ADV_BADGE_ICON_Y, ix = advBadgeCenterX(iy), ty = ADV_BADGE_TEXT_MID_Y, tx = advBadgeCenterX(ty);
  static const int8_t RING[8][2] = { { 19, 0 }, { 13, 13 }, { 0, 19 }, { -13, 13 }, { -19, 0 }, { -13, -13 }, { 0, -19 }, { 13, -13 } };
  for (int i = 0; i < 8; i++) {  // the progress ring (radius 19) is fully on the panel and the screen
    EXPECT_TRUE(advInsidePoly(p, 4, ix + RING[i][0], iy + RING[i][1]));
    EXPECT_TRUE(advInsideCircle(ix + RING[i][0], iy + RING[i][1], 228));
  }
  const int tw = ADV_BADGE_TEXT_MAX_W;  // widest size-2 text
  EXPECT_TRUE(rectInsidePoly(tx - tw / 2, ty - 7, tw, 14));
  EXPECT_TRUE(rectInside({ (int16_t)(tx - tw / 2), (int16_t)(ty - 7), (int16_t)tw, 14 }, 228));
  // sloped text: the corner glyph boxes of the widest label stay inside the tab and the screen
  for (int sgn = -1; sgn <= 1; sgn += 2) {
    int gx = tx + sgn * (tw / 2 - 6), dy = advBadgeTextDy(gx, tx);
    EXPECT_TRUE(rectInsidePoly(gx - 6, ty + dy - 7, 12, 14));
    EXPECT_TRUE(rectInside({ (int16_t)(gx - 6), (int16_t)(ty + dy - 7), 12, 14 }, 228));
  }
  EXPECT_EQ(advBadgeTextDy(tx, tx), 0);
  EXPECT_TRUE(advBadgeTextDy(tx + 40, tx) > 0 && advBadgeTextDy(tx - 40, tx) < 0);
  EXPECT_EQ(advBadgeTextDy(tx + 40, tx), -advBadgeTextDy(tx - 40, tx));
  const int idleW = 9 * 7;  // "ADVENTURE" at size 1, with space between bold glyphs
  EXPECT_TRUE(rectInsidePoly(tx - idleW / 2, ty - 4 + advBadgeTextDy(tx - idleW / 2, tx), 7, 9));
  EXPECT_TRUE(rectInsidePoly(tx + idleW / 2 - 7, ty - 4 + advBadgeTextDy(tx + idleW / 2, tx), 7, 9));
  EXPECT_TRUE(rectInsidePoly(ix - 21, iy - 13 - 3, 42, 36 + 3));  // chest with its hop
  EXPECT_TRUE(rectInside({ (int16_t)(ix - 21), (int16_t)(iy - 16), 42, 39 }, 228));
  // anchored: the outer corners lie off screen (the bezel clips them) and the inner side stays on screen
  EXPECT_TRUE(p[0].x < 0 && p[3].x < 0 && p[1].x > 0 && p[2].x > 0);
  EXPECT_TRUE(advInsideCircle(p[1].x, p[1].y, 232) && advInsideCircle(p[2].x, p[2].y, 232));
  // roughly even margins: the gap to the bezel and the gap to the inner edge differ by at most 6 px on every content row
  for (int y = 120; y <= 180; y += 20) {
    int cx = advBadgeCenterX(y), l = 0, r = 0;
    while (advInsideCircle(cx - l - 1, y, 233)) l++;
    while (advInsidePoly(p, 4, cx + r + 1, y)) r++;
    EXPECT_TRUE(l - r <= 6 && r - l <= 6);
  }
  EXPECT_EQ(advBadgeTextSize(5), 2);   // 12:34
  EXPECT_EQ(advBadgeTextSize(9), 1);   // ADVENTURE
  EXPECT_EQ(advBadgeTextSize(6), 1);   // READY!
  // clearances
  const AdvRect battery = { 219, 12, 30, 12 };
  const AdvRect nameRow = { 0, 52, 466, 21 };  // drawHeader name (text size 3)
  EXPECT_TRUE(minY > nameRow.y + nameRow.h);
  EXPECT_TRUE(minY > battery.y + battery.h);
  const AdvRect leftChevron = { 6, 190, 12, 20 };  // Pokedex hint at the left edge
  EXPECT_TRUE(maxY < 233 && !advInsidePoly(p, 4, leftChevron.x, leftChevron.y) && !advInsidePoly(p, 4, leftChevron.x + leftChevron.w, leftChevron.y));
  EXPECT_TRUE(maxY < 240);  // poop row starts at y 244
  EXPECT_TRUE(maxY < 200);  // above the poop row and below the chevron
  // touch target: large, on the screen, clear of the pet zone (x > 110) and of the CTA buttons
  EXPECT_TRUE(ADV_BADGE_HIT.w >= 90 && ADV_BADGE_HIT.h >= 90 && ADV_BADGE_HIT_CTA_H >= 80);
  EXPECT_TRUE(ADV_BADGE_HIT.x >= 0 && ADV_BADGE_HIT.x + ADV_BADGE_HIT.w <= 110);
  EXPECT_TRUE(advBadgeHit(60, 140, false) && advBadgeHit(60, 140, true));
  EXPECT_TRUE(advBadgeHit(60, 195, false) && !advBadgeHit(60, 195, true));  // evolve/farewell row (y >= 172)
  EXPECT_TRUE(advBadgeHit(60, 100, true));
  EXPECT_TRUE(ADV_BADGE_HIT.y + ADV_BADGE_HIT_CTA_H <= 172);
  EXPECT_TRUE(!advBadgeHit(150, 140, false));
  EXPECT_TRUE(advInsidePoly(p, 4, 60, 140) && !advInsidePoly(p, 4, 160, 140));
}

static void testSceneFollowsTheDestinationUntilClaimed() {
  Pet pet = hatchedPet(4);  // home biome is whatever the caller passes
  EXPECT_EQ(adventureSceneBiome(pet, 3), 3);
  EXPECT_TRUE(pet.startExpedition(15, 1000, 99, 0, EXP_SITE_COAST));
  EXPECT_EQ(adventureSceneBiome(pet, 3), ADV_BIOME_COAST);   // away
  EXPECT_EQ(adventureSceneBiome(pet, 3), ADV_BIOME_COAST);   // and ready: the scenery stays until the claim
  EXPECT_TRUE(pet.claimExpedition(1900) != EXP_ITEM_NONE);
  EXPECT_EQ(adventureSceneBiome(pet, 3), 3);                 // home biome is back
  Pet egg;
  EXPECT_EQ(adventureSceneBiome(egg, 0), 0);
}

static void testAwayOnlyWhileTheTimerRuns() {
  Pet pet = hatchedPet(4);
  EXPECT_TRUE(!adventureAway(pet, 1000));
  EXPECT_TRUE(pet.startExpedition(15, 1000, 99, 0));
  EXPECT_TRUE(adventureAway(pet, 1500));
  EXPECT_TRUE(!adventureAway(pet, 1900));  // back: no longer busy
}

static void testExploreEmotesStayInRange() {
  for (uint32_t r = 0; r < 12; r++) {
    uint8_t k = adventureEmoteKind(r);
    EXPECT_TRUE(k >= EMOTE_QUESTION && k <= EMOTE_SPARKLE);
    EXPECT_TRUE(k > VOICE_SAD);  // never collides with a mood emote
  }
  EXPECT_EQ(adventureEmoteKind(0), EMOTE_QUESTION);
  EXPECT_EQ(adventureEmoteKind(1), EMOTE_EXCLAIM);
  EXPECT_EQ(adventureEmoteKind(2), EMOTE_SPARKLE);
  EXPECT_TRUE(adventureEmoteDelayMs(0) == 5000u && adventureEmoteDelayMs(5999) == 10999u);
  EXPECT_TRUE(adventureEmoteDelayMs(123456) >= 5000u && adventureEmoteDelayMs(123456) <= 10999u);
}

static void testPickupFloatsOnceNearTheEnd() {
  Pet pet = hatchedPet(4);
  EXPECT_TRUE(!adventurePickupDue(pet, 1000));  // no trip
  EXPECT_TRUE(pet.startExpedition(15, 1000, 99, 0));  // ends at 1900
  EXPECT_TRUE(!adventurePickupDue(pet, 1500));
  EXPECT_TRUE(!adventurePickupDue(pet, 1854));        // 46 s left
  EXPECT_TRUE(adventurePickupDue(pet, 1855));         // 45 s left
  EXPECT_TRUE(adventurePickupDue(pet, 1899));
  EXPECT_TRUE(!adventurePickupDue(pet, 1900));        // ready: the chest takes over
  EXPECT_EQ(adventurePickupRise(0), 0);
  EXPECT_TRUE(adventurePickupRise(900) > ADV_PICKUP_RISE_PX / 2);  // easing out: fast start
  EXPECT_EQ(adventurePickupRise(ADV_PICKUP_MS), ADV_PICKUP_RISE_PX);
  EXPECT_EQ(adventurePickupRise(100000), ADV_PICKUP_RISE_PX);
  EXPECT_TRUE(adventurePickupRise(600) <= adventurePickupRise(1200));
}

static void testBonusOutcomeMatchesTheRealClaim() {
  // walk bonus earned and room in the bag: one more item of the bonus kind
  Pet pet = hatchedPet(4);
  EXPECT_TRUE(pet.startExpedition(15, 1000, 99, 2, EXP_SITE_COAST));  // reward: care kit, bonus kind: tonic
  pet.expeditionSteps = Pet::expeditionStepGoal(15);
  uint8_t before[EXP_ITEM_COUNT], after[EXP_ITEM_COUNT];
  uint8_t bonusItem = pet.expeditionBonusItem;
  bool earned = pet.expeditionWalkBonusEarned();
  EXPECT_TRUE(earned);
  for (uint8_t i = 0; i < EXP_ITEM_COUNT; i++) before[i] = pet.itemCounts[i];
  ExpeditionItem reward = pet.claimExpedition(1900);
  for (uint8_t i = 0; i < EXP_ITEM_COUNT; i++) after[i] = pet.itemCounts[i];
  EXPECT_EQ(adventureBonusOutcome(earned, bonusItem, reward, before, after), ADV_BONUS_ITEM);

  // the bonus kind is already at the cap: it turns into energy, as claimExpedition does
  Pet full = hatchedPet(4);
  EXPECT_TRUE(full.startExpedition(15, 1000, 99, 2, EXP_SITE_COAST));
  full.expeditionSteps = Pet::expeditionStepGoal(15);
  full.itemCounts[EXP_ITEM_ENERGY] = EXP_ITEM_MAX;
  full.energy = 50;
  bonusItem = full.expeditionBonusItem;
  earned = full.expeditionWalkBonusEarned();
  for (uint8_t i = 0; i < EXP_ITEM_COUNT; i++) before[i] = full.itemCounts[i];
  reward = full.claimExpedition(1900);
  for (uint8_t i = 0; i < EXP_ITEM_COUNT; i++) after[i] = full.itemCounts[i];
  EXPECT_EQ(adventureBonusOutcome(earned, bonusItem, reward, before, after), ADV_BONUS_ENERGY);
  EXPECT_EQ(full.energy, 50 + ADV_BONUS_ENERGY_GAIN);

  // the reward and the bonus are the same kind: the extra one is still counted
  Pet same = hatchedPet(4);
  EXPECT_TRUE(same.startExpedition(15, 1000, 99, 0, EXP_SITE_COAST));  // reward: tonic, bonus kind: tonic
  same.expeditionSteps = Pet::expeditionStepGoal(15);
  bonusItem = same.expeditionBonusItem;
  earned = same.expeditionWalkBonusEarned();
  for (uint8_t i = 0; i < EXP_ITEM_COUNT; i++) before[i] = same.itemCounts[i];
  reward = same.claimExpedition(1900);
  for (uint8_t i = 0; i < EXP_ITEM_COUNT; i++) after[i] = same.itemCounts[i];
  EXPECT_EQ(reward, EXP_ITEM_ENERGY);
  EXPECT_EQ(same.itemCounts[EXP_ITEM_ENERGY], 2);
  EXPECT_EQ(adventureBonusOutcome(earned, bonusItem, reward, before, after), ADV_BONUS_ITEM);

  EXPECT_EQ(adventureBonusOutcome(false, EXP_ITEM_ENERGY, EXP_ITEM_CARE, before, after), ADV_BONUS_NONE);
}

static void testRevealEntries() {
  AdvRevealEntry e[2];
  EXPECT_EQ(adventureRevealEntries(EXP_ITEM_CARE, ADV_BONUS_NONE, EXP_ITEM_NONE, e), 1);
  EXPECT_EQ(e[0].item, EXP_ITEM_CARE);
  EXPECT_TRUE(!e[0].bonus);
  EXPECT_EQ(adventureRevealEntries(EXP_ITEM_CARE, ADV_BONUS_ITEM, EXP_ITEM_TRAIN, e), 2);
  EXPECT_TRUE(e[1].bonus && e[1].kind == ADV_BONUS_ITEM && e[1].item == EXP_ITEM_TRAIN);
  EXPECT_EQ(adventureRevealEntries(EXP_ITEM_CARE, ADV_BONUS_ENERGY, EXP_ITEM_TRAIN, e), 2);
  EXPECT_TRUE(e[1].bonus && e[1].kind == ADV_BONUS_ENERGY && e[1].item == EXP_ITEM_ENERGY);
}

static void testRevealTimeline() {
  EXPECT_EQ(adventureRevealStage(0), ADV_REVEAL_CLOSED);
  EXPECT_EQ(adventureRevealStage(349), ADV_REVEAL_CLOSED);
  EXPECT_EQ(adventureRevealStage(350), ADV_REVEAL_OPENING);
  EXPECT_EQ(adventureRevealStage(800), ADV_REVEAL_POP);
  EXPECT_EQ(adventureRevealStage(1500), ADV_REVEAL_SETTLED);
  EXPECT_EQ(adventureRevealLid(0), 0);
  EXPECT_EQ(adventureRevealLid(350), 0);   // closed until the lid starts to move
  EXPECT_EQ(adventureRevealLid(800), ADV_REVEAL_LID_MAX);
  EXPECT_EQ(adventureRevealLid(5000), ADV_REVEAL_LID_MAX);
  uint8_t last = 0;
  bool monotonic = true;
  for (uint32_t t = 0; t <= 900; t += 10) {
    uint8_t lid = adventureRevealLid(t);
    if (lid < last) monotonic = false;
    last = lid;
  }
  EXPECT_TRUE(monotonic);
  EXPECT_EQ(adventureRevealPop(799), 0);   // nothing pops before the lid is open
  EXPECT_EQ(adventureRevealPop(1200), 1150);  // overshoot
  EXPECT_EQ(adventureRevealPop(1500), 1000);
  EXPECT_EQ(adventureRevealPop(9000), 1000);
  EXPECT_TRUE(!adventureRevealSkippable(100) && adventureRevealSkippable(150));
  EXPECT_TRUE(!adventureRevealDone(2199) && adventureRevealDone(2200));
  EXPECT_TRUE(ADV_REVEAL_POP_MS <= 1500);  // the animation itself stays near 1.5 s
}

static void testRevealLayoutFitsTheRoundPanel() {
  const AdvRect *R = ADV_RECTS_REVEAL;
  for (int i = 0; i < ADV_R_COUNT; i++) {
    EXPECT_TRUE(rectInside(R[i], 228));
    for (int j = i + 1; j < ADV_R_COUNT; j++) EXPECT_TRUE(!overlap(R[i], R[j]));
  }
  EXPECT_EQ(R[ADV_R_CHEST].w, 14 * ADV_REVEAL_CHEST_SCALE);
  EXPECT_EQ(R[ADV_R_CHEST].h, 12 * ADV_REVEAL_CHEST_SCALE);
  EXPECT_TRUE(R[ADV_R_TITLE].w - 12 >= 17 * 12);  // "WALK BONUS EARNED" fits at text size 2
}

static void testNavHit() {
  EXPECT_EQ(advNavHit(150, 410), -1);
  EXPECT_EQ(advNavHit(233, 410), 0);
  EXPECT_EQ(advNavHit(320, 410), 1);
  EXPECT_EQ(advNavHit(233, 300), 2);
  EXPECT_EQ(advFitSize(11, 148), 2);
  EXPECT_EQ(advFitSize(13, 148), 1);
}

int main() {
  testPagesFollowTheTripState();
  testOpenPageAndRemap();
  testTripVisibleWhileAwayOrReady();
  testDestinationsMatchTheRewardTables();
  testChipsAndGoReasons();
  testBadgeState();
  testTimeLeftText();
  testProgress();
  testBounceStaysSmall();
  testPageLayoutsFitTheRoundPanel();
  testTouchTargetsAreLargeEnough();
  testBadgeSitsClearOfTheOtherMainScreenElements();
  testNavHit();
  testSceneFollowsTheDestinationUntilClaimed();
  testAwayOnlyWhileTheTimerRuns();
  testExploreEmotesStayInRange();
  testPickupFloatsOnceNearTheEnd();
  testBonusOutcomeMatchesTheRealClaim();
  testRevealEntries();
  testRevealTimeline();
  testRevealLayoutFitsTheRoundPanel();
  if (failures) {
    std::cerr << failures << " adventure test(s) failed\n";
    return 1;
  }
  std::cout << "adventure tests passed\n";
  return 0;
}
