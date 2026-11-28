#include <iostream>

#include "settings_ui.h"
#include "nav_ui.h"

static int failures = 0;

#define EXPECT_TRUE(expr) do { \
  if (!(expr)) { \
    std::cerr << "FAIL: " << __FILE__ << ":" << __LINE__ << ": " << #expr << "\n"; \
    failures++; \
  } \
} while (0)

static void testPageStepClamps() {
  EXPECT_TRUE(settingsPageStep(SETPAGE_TIME, 1) == SETPAGE_VOLUME);
  EXPECT_TRUE(settingsPageStep(SETPAGE_TIME, -1) == SETPAGE_TIME);
  EXPECT_TRUE(settingsPageStep(SETPAGE_ABOUT, 1) == SETPAGE_ABOUT);
  EXPECT_TRUE(settingsPageStep(SETPAGE_LANG, -1) == SETPAGE_BRIGHT);
  EXPECT_TRUE(settingsPageStep(SETPAGE_VOLUME, 1) == SETPAGE_VOLUME_CATS);
}

static void testGalleryBackTarget() {
  EXPECT_TRUE(galleryBackTarget(false, false) == GALLERY_BACK_TO_MAIN);
  EXPECT_TRUE(galleryBackTarget(false, true) == GALLERY_BACK_TO_MAIN);
  EXPECT_TRUE(galleryBackTarget(true, false) == GALLERY_BACK_TO_GRID);
  EXPECT_TRUE(galleryBackTarget(true, true) == GALLERY_BACK_TO_CARD);
}

static void testSwipeHints() {
  EXPECT_TRUE(mainSwipeHints(false, false, false) == (SWIPE_UP | SWIPE_DOWN | SWIPE_LEFT | SWIPE_RIGHT));
  EXPECT_TRUE(mainSwipeHints(true, false, false) == (SWIPE_DOWN | SWIPE_LEFT | SWIPE_RIGHT));  // egg: no cards
  EXPECT_TRUE(mainSwipeHints(false, true, false) == 0);   // ceremony
  EXPECT_TRUE(mainSwipeHints(false, false, true) == 0);   // modal prompt on top
  EXPECT_TRUE(cardSwipeHints(0, 7) == (SWIPE_UP | SWIPE_LEFT));
  EXPECT_TRUE(cardSwipeHints(4, 7) == (SWIPE_UP | SWIPE_LEFT | SWIPE_RIGHT));
  EXPECT_TRUE(cardSwipeHints(6, 7) == (SWIPE_UP | SWIPE_RIGHT));
  EXPECT_TRUE(gallerySwipeHints(0, 25) == (SWIPE_RIGHT | SWIPE_LEFT));    // right from page 0 still leaves
  EXPECT_TRUE(gallerySwipeHints(12, 25) == (SWIPE_RIGHT | SWIPE_LEFT));
  EXPECT_TRUE(gallerySwipeHints(24, 25) == SWIPE_RIGHT);                  // last page: no left swipe
  EXPECT_TRUE(gallerySwipeHints(0, 1) == SWIPE_RIGHT);               // single page: only the leaving swipe
}

static void testSwipeChevronsPointOutward() {
  SwipeChevron t = swipeChevron(SWIPE_DOWN, 233), b = swipeChevron(SWIPE_UP, 233);
  SwipeChevron l = swipeChevron(SWIPE_RIGHT, 233), r = swipeChevron(SWIPE_LEFT, 233);
  EXPECT_TRUE(t.ty < t.w1y && t.ty < t.w2y && t.tx == 233);   // top: tip above the wings (points up)
  EXPECT_TRUE(b.ty > b.w1y && b.ty > b.w2y && b.tx == 233);   // bottom: tip below the wings (points down)
  EXPECT_TRUE(l.tx < l.w1x && l.tx < l.w2x);                  // left edge: points left
  EXPECT_TRUE(r.tx > r.w1x && r.tx > r.w2x);                  // right edge: points right
  EXPECT_TRUE(t.oy > 0 && b.oy < 0 && l.ox > 0 && r.ox < 0);  // second pass goes inward
}

static void testEvoChooserHit() {
  for (int i = 0; i < 3; i++) {
    int cy = EVOCH_ROW_Y0 + i * EVOCH_ROW_STEP + EVOCH_ROW_H / 2;
    EXPECT_TRUE(evoChooserHit(233, cy, 3) == i);                       // each row selects itself
    EXPECT_TRUE(evoChooserHit(EVOCH_ROW_X, cy, 3) == i);
    EXPECT_TRUE(evoChooserHit(EVOCH_ROW_X - 1, cy, 3) == EVOCH_NONE);   // outside the row
  }
  EXPECT_TRUE(evoChooserHit(233, EVOCH_ROW_Y0 + EVOCH_ROW_H + 2, 3) == EVOCH_NONE);  // gap between rows
  EXPECT_TRUE(evoChooserHit(233, EVOCH_ROW_Y0 + 3 * EVOCH_ROW_STEP + 5, 3) == EVOCH_NONE);  // no 4th option
  EXPECT_TRUE(evoChooserHit(233, EVOCH_ROW_Y0 + 3 * EVOCH_ROW_STEP + 5, 4) == 3);
  // the cancel button is reachable and never reports an option (the old y-shadowing bug)
  EXPECT_TRUE(evoChooserHit(233, EVOCH_CANCEL_Y + EVOCH_CANCEL_H / 2, 3) == EVOCH_CANCEL);
  EXPECT_TRUE(evoChooserHit(EVOCH_CANCEL_X, EVOCH_CANCEL_Y, 5) == EVOCH_CANCEL);
  EXPECT_TRUE(evoChooserHit(100, 20, 3) == EVOCH_NONE);
  EXPECT_TRUE(evoChooserHit(233, 233, 0) == EVOCH_NONE);
}

static void testBattleButtonsInsideCircle() {
  const int r = 228;  // 5 px margin inside the 233 px radius
  const int xs[3] = { BATTLE_BTN_X0, BATTLE_BTN_X1, BATTLE_BTN_X2 };
  for (int i = 0; i < 3; i++) EXPECT_TRUE(rectInsideCircle(xs[i], BATTLE_BTN_Y, BATTLE_BTN_W, BATTLE_BTN_H, r));
  EXPECT_TRUE(rectInsideCircle(BATTLE_CATCH_X, BATTLE_RES_Y, BATTLE_RES_HALF_W, BATTLE_RES_H, r));
  EXPECT_TRUE(rectInsideCircle(BATTLE_LEAVE_X, BATTLE_RES_Y, BATTLE_RES_HALF_W, BATTLE_RES_H, r));
  EXPECT_TRUE(rectInsideCircle(BATTLE_OK_X, BATTLE_RES_Y, BATTLE_OK_W, BATTLE_RES_H, r));
  EXPECT_TRUE(!rectInsideCircle(58, 358, 108, 58, r));   // the old attack button was clipped
  EXPECT_TRUE(!rectInsideCircle(118, 396, 230, 52, r));  // and the old OK button
  // the buttons do not overlap each other
  EXPECT_TRUE(BATTLE_BTN_X0 + BATTLE_BTN_W < BATTLE_BTN_X1 && BATTLE_BTN_X1 + BATTLE_BTN_W < BATTLE_BTN_X2);
  EXPECT_TRUE(BATTLE_CATCH_X + BATTLE_RES_HALF_W < BATTLE_LEAVE_X);
}

// Every result text line has its own row: no overlap with its neighbours or the buttons,
// and each stays inside the round panel (widest line: 24 characters at size 2).
#define CX_RES 233
static bool resultRowsAreSane(uint8_t extras) {
  BattleResultRows r = battleResultRows(extras);
  // title: under the HP bars and chips, above the sprites
  if (r.titleY <= BATTLE_RES_BARS_BOTTOM || r.titleY + BATTLE_RES_TITLE_H >= BATTLE_RES_SPRITES_TOP) return false;
  if (!rectInsideCircle(CX_RES - 144, r.titleY, 288, BATTLE_RES_TITLE_H, 228)) return false;
  // the other rows: below the sprites, fully above the horizon (none straddles the ground line)
  int16_t ys[4] = { r.roundsY, r.damageY, r.extraY[0], r.extraY[1] };
  int lines = 2 + extras;
  for (int i = 0; i < lines; i++) {
    int bottom = ys[i] + BATTLE_RES_LINE_H;
    if (ys[i] < BATTLE_RES_SPRITES_BOTTOM || bottom + 6 > BATTLE_HORIZON_Y) return false;
    if (!rectInsideCircle(CX_RES - 144, ys[i], 288, BATTLE_RES_LINE_H, 228)) return false;
    if (i + 1 < lines && bottom >= ys[i + 1]) return false;
  }
  return BATTLE_HORIZON_Y < BATTLE_RES_Y;  // and the buttons start below the horizon
}

static void testBattleResultRowsDoNotOverlap() {
  EXPECT_TRUE(resultRowsAreSane(0));
  EXPECT_TRUE(resultRowsAreSane(1));
  EXPECT_TRUE(resultRowsAreSane(2));  // reward line plus catch outcome
}

static void testPersonalityRowsDoNotOverlap() {
  PersonalityRows r = personalityRows();
  EXPECT_TRUE(r.ageY > PERS_BANNER_BOTTOM && r.ageY < r.bondY);          // age sits above the bars
  EXPECT_TRUE(r.ageY + 14 < r.bondY && r.bondY + 13 < r.joyY);
  EXPECT_TRUE(r.joyY + 13 < r.recLabelY && r.recLabelY + 14 < r.recRowY[0]);
  EXPECT_TRUE(r.recRowY[0] + PERS_REC_H < r.recRowY[1]);
  const int xs[3] = { 52, 178, 304 };
  for (int i = 0; i < 3; i++)
    for (int j = 0; j < 2; j++) EXPECT_TRUE(rectInsideCircle(xs[i], r.recRowY[j], PERS_REC_W, PERS_REC_H, 228));
  EXPECT_TRUE(rectInsideCircle(96, r.bondY, 270, 14, 228) && rectInsideCircle(96, r.joyY, 270, 14, 228));
  EXPECT_TRUE(rectInsideCircle(CX_RES - 144, r.ageY, 288, 14, 228));
}

static void testBoxAndProfileRows() {
  BoxHeaderRows b = boxHeaderRows();
  EXPECT_TRUE(b.titleY + 21 < b.caughtY && b.caughtY + 14 < b.infoY && b.infoY + 8 < b.chipY);
  EXPECT_TRUE(b.chipY + b.chipH < 122);                                   // list rows start at 122
  EXPECT_TRUE(rectInsideCircle(CX_RES - 27, b.titleY, 54, 21, 228));       // 3-char title at size 3
  EXPECT_TRUE(rectInsideCircle(CX_RES - 108, b.caughtY, 216, 14, 228));    // 18 chars at size 2
  EXPECT_TRUE(rectInsideCircle(100, b.infoY, 266, 8, 228));
  EXPECT_TRUE(rectInsideCircle(b.chipX, b.chipY, b.chipW, b.chipH, 228));
  ProfileRows p = profileRows();
  EXPECT_TRUE(p.infoY > 317 && p.infoY + 14 < p.collectionY);                         // clear of the frame
  EXPECT_TRUE(p.collectionY + 8 < p.rankY && p.rankY == p.knownY);                  // rank and known share a line
  EXPECT_TRUE(rectInsideCircle(CX_RES - 90, p.rankY, 180, 8, 228));    // 30 chars at size 1
  EXPECT_TRUE(p.rankY + 8 < PAGER_DOT_TOP);                                           // clear of the card pager dots
  EXPECT_TRUE(p.hintY > 94 + 4 && p.hintY + 8 < 113);                                  // inside the frame, above the sprite
  EXPECT_TRUE(PROFILE_FRAME_LABEL_Y >= PROFILE_FRAME_BTN_Y + PROFILE_FRAME_BTN_H && PROFILE_FRAME_LABEL_Y + 8 < p.infoY);  // label under the button
  EXPECT_TRUE(rectInsideCircle(PROFILE_FRAME_PREV_X + PROFILE_FRAME_BTN_W / 2 - 27, PROFILE_FRAME_LABEL_Y, 54, 8, 228));
  EXPECT_TRUE(rectInsideCircle(CX_RES - 132, p.infoY, 264, 14, 228));
  EXPECT_TRUE(medalTextSize(12) == 2 && medalTextSize(13) == 1);
}

static void testClockApplyButton() {
  // the Time page's own APPLY button: clear of the +/- row (ends 248), the HOUR/MIN labels, the cancel hint
  // (y 282..298) and the pager dots, inside the round panel, and not a pager tap
  EXPECT_TRUE(CLOCK_APPLY_Y >= 298 + 4 && CLOCK_APPLY_Y + CLOCK_APPLY_H < PAGER_DOT_TOP);
  EXPECT_TRUE(rectInsideCircle(CLOCK_APPLY_X, CLOCK_APPLY_Y, CLOCK_APPLY_W, CLOCK_APPLY_H, 228));
  EXPECT_TRUE(CLOCK_APPLY_X + CLOCK_APPLY_W / 2 == 233);                    // centred
  EXPECT_TRUE(pagerNavHit(233, CLOCK_APPLY_Y + CLOCK_APPLY_H / 2) == 2);   // taps on it never reach the X / close row
  EXPECT_TRUE(pagerNavHit(233, 410) == 0);                                  // X closes (cancels) instead of applying
  EXPECT_TRUE(THUMB_CELL_REF == 74 && galleryThumbScale(40, 40) == 1);      // starter/battle fallbacks keep their reference box
}

static void testPagerNavHit() {
  EXPECT_TRUE(pagerNavHit(150, 410) == -1);
  EXPECT_TRUE(pagerNavHit(233, 410) == 0);
  EXPECT_TRUE(pagerNavHit(320, 410) == 1);
  EXPECT_TRUE(pagerNavHit(189, 392) == -1);   // zone edges: previous / close / next
  EXPECT_TRUE(pagerNavHit(190, 392) == 0);
  EXPECT_TRUE(pagerNavHit(276, 392) == 1);
  EXPECT_TRUE(pagerNavHit(233, 387) == 2);    // above the row: not a pager tap
  EXPECT_TRUE(pagerNavHit(233, 388) == 0);
}

static void testPagedContentClearsThePager() {
  EXPECT_TRUE(BOX_PAGER_Y + BOX_PAGER_H < PAGER_DOT_TOP);
  EXPECT_TRUE(BOX_PAGER_Y > 122 + 4 * 42 + 34);                           // below the last of the 5 Box rows
  EXPECT_TRUE(STATS_WILD_Y + STATS_BTN_H < STATS_TRAIN_Y);
  EXPECT_TRUE(STATS_TRAIN_Y + STATS_BTN_H < PAGER_DOT_TOP);
  EXPECT_TRUE(GAL_Y + 4 * GAL_CELL < PAGER_DOT_TOP);
  for (int w = 1; w <= 40; w++)                                            // a thumbnail never leaves its cell
    EXPECT_TRUE(w * galleryThumbScale(w, w) <= GAL_CELL - 4);
  EXPECT_TRUE(GAL_Y > 106);                                               // below the filter chips
  EXPECT_TRUE(rectInsideCircle(GAL_X, GAL_Y, 4 * GAL_CELL, 4 * GAL_CELL, 228));
  EXPECT_TRUE(rectInsideCircle(PROFILE_FRAME_PREV_X, PROFILE_FRAME_BTN_Y, PROFILE_FRAME_BTN_W, PROFILE_FRAME_BTN_H, 228));
  EXPECT_TRUE(rectInsideCircle(PROFILE_FRAME_NEXT_X, PROFILE_FRAME_BTN_Y, PROFILE_FRAME_BTN_W, PROFILE_FRAME_BTN_H, 228));
  EXPECT_TRUE(PROFILE_FRAME_PREV_X + PROFILE_FRAME_BTN_W < 108 - 4);      // beside the portrait frame, not on it
  EXPECT_TRUE(PROFILE_FRAME_NEXT_X > 358 + 4);
  EXPECT_TRUE(rectInsideCircle(126, PAGER_NAV_Y, 214, 44, 233));          // the pager row fits the round panel
}

static void testBattleHitZones() {
  const int cy = BATTLE_BTN_Y + BATTLE_BTN_H / 2;
  EXPECT_TRUE(battleMainHit(BATTLE_BTN_X0 + 10, cy) == 0);
  EXPECT_TRUE(battleMainHit(BATTLE_BTN_X1 + 47, cy) == 1);
  EXPECT_TRUE(battleMainHit(BATTLE_BTN_X2 + 80, cy) == 2);
  EXPECT_TRUE(battleMainHit(233, 300) == -1);   // the attack menu / message area
  EXPECT_TRUE(battleMainHit(20, cy) == -1);
  const int ry = BATTLE_RES_Y + BATTLE_RES_H / 2;
  EXPECT_TRUE(battleResultHit(BATTLE_CATCH_X + 20, ry, true) == 0);
  EXPECT_TRUE(battleResultHit(BATTLE_LEAVE_X + 20, ry, true) == 1);
  EXPECT_TRUE(battleResultHit(233, ry, false) == 2);
  EXPECT_TRUE(battleResultHit(233, 330, false) == -1);
}

static void testGameCloseAndResultSkip() {
  EXPECT_TRUE(gameCloseHit(0) && gameCloseHit(71) && !gameCloseHit(72) && !gameCloseHit(300));
  EXPECT_TRUE(rectInsideCircle(GAME_CLOSE_CHIP_X, GAME_CLOSE_CHIP_Y, GAME_CLOSE_CHIP_W, GAME_CLOSE_CHIP_H, 228));
  EXPECT_TRUE(GAME_CLOSE_CHIP_Y + GAME_CLOSE_CHIP_H <= 26);  // clear of the score (drawn from y 26)
  // a 4 s result that ends at t=10000: protected for the first second, then a tap closes it
  const uint32_t until = 10000;
  EXPECT_TRUE(!gameResultSkippable(6000, until, GAME_RESULT_MS, GAME_RESULT_PROTECT_MS));   // result just started
  EXPECT_TRUE(!gameResultSkippable(6999, until, GAME_RESULT_MS, GAME_RESULT_PROTECT_MS));
  EXPECT_TRUE(gameResultSkippable(7000, until, GAME_RESULT_MS, GAME_RESULT_PROTECT_MS));
  EXPECT_TRUE(gameResultSkippable(9999, until, GAME_RESULT_MS, GAME_RESULT_PROTECT_MS));
  EXPECT_TRUE(!gameResultSkippable(10000, until, GAME_RESULT_MS, GAME_RESULT_PROTECT_MS));  // already over
  // millis() wrap: the result straddles 2^32
  const uint32_t wrapUntil = 2000;  // started at 2^32 - 2000
  EXPECT_TRUE(!gameResultSkippable(0xFFFFFFFFu - 1500u, wrapUntil, GAME_RESULT_MS, GAME_RESULT_PROTECT_MS));
  EXPECT_TRUE(gameResultSkippable(100, wrapUntil, GAME_RESULT_MS, GAME_RESULT_PROTECT_MS));
  EXPECT_TRUE(SACK_RESULT_MS > GAME_RESULT_PROTECT_MS && GAME_RESULT_MS > GAME_RESULT_PROTECT_MS);
}

static void testWindowedDots() {
  PageDots d = windowedDots(0, 5, 9);  // fits: plain dots
  EXPECT_TRUE(d.first == 0 && d.count == 5 && !d.moreBefore && !d.moreAfter);
  d = windowedDots(0, 25, 9);
  EXPECT_TRUE(d.first == 0 && d.count == 9 && !d.moreBefore && d.moreAfter);
  d = windowedDots(12, 25, 9);  // centered on the current page
  EXPECT_TRUE(d.first == 8 && d.count == 9 && d.moreBefore && d.moreAfter);
  d = windowedDots(24, 25, 9);
  EXPECT_TRUE(d.first == 16 && d.count == 9 && d.moreBefore && !d.moreAfter);
  for (int p = 0; p < 25; p++) {  // the current page is always inside the window
    d = windowedDots(p, 25, 9);
    EXPECT_TRUE(p >= d.first && p < d.first + d.count);
  }
  d = windowedDots(3, 0, 9);  // no pages: nothing to draw
  EXPECT_TRUE(d.count == 0);
  d = windowedDots(99, 3, 9);  // out of range page is clamped
  EXPECT_TRUE(d.count == 3);
}

static void testSliderMapsXAndClampsAtEnds() {
  EXPECT_TRUE(sliderValueFromX(83, 83, 300, 0, 100) == 0);
  EXPECT_TRUE(sliderValueFromX(383, 83, 300, 0, 100) == 100);
  EXPECT_TRUE(sliderValueFromX(233, 83, 300, 0, 100) == 50);
  EXPECT_TRUE(sliderValueFromX(-20, 83, 300, 1, 100) == 1);
  EXPECT_TRUE(sliderValueFromX(900, 83, 300, 1, 100) == 100);
}

static void testSliderThumbRoundTrips() {
  EXPECT_TRUE(sliderThumbX(0, 83, 300, 0, 100) == 83);
  EXPECT_TRUE(sliderThumbX(100, 83, 300, 0, 100) == 383);
  EXPECT_TRUE(sliderThumbX(250, 83, 300, 0, 100) == 383);
  EXPECT_TRUE(sliderValueFromX(sliderThumbX(37, 83, 300, 0, 100), 83, 300, 0, 100) == 37);
}

static void testVolumeScaleBounds() {
  EXPECT_TRUE(volumeScale(10856, 100) == 10856);
  EXPECT_TRUE(volumeScale(10856, 0) == 0);
  EXPECT_TRUE(volumeScale(10856, 50) == 5428);
  EXPECT_TRUE(volumeScale(10856, 255) == 10856);
  EXPECT_TRUE(volumeScale(32767, 100) <= 32767);
}

static void testEverySfxHasAValidCategory() {
  EXPECT_TRUE(sizeof(SFX_CATEGORY) == SFX_COUNT);
  bool valid = true;
  bool used[VOLCAT_COUNT] = { false, false, false, false };
  for (unsigned i = 0; i < sizeof(SFX_CATEGORY); i++) {
    if (SFX_CATEGORY[i] >= VOLCAT_COUNT) valid = false;
    else used[SFX_CATEGORY[i]] = true;
  }
  EXPECT_TRUE(valid);
  EXPECT_TRUE(used[VOLCAT_PET] && used[VOLCAT_UI] && used[VOLCAT_GAME] && used[VOLCAT_EVENT]);
  EXPECT_TRUE(SFX_CATEGORY[SFX_PET_PURR] == VOLCAT_PET);
  EXPECT_TRUE(SFX_CATEGORY[SFX_TAP] == VOLCAT_UI);
  EXPECT_TRUE(SFX_CATEGORY[SFX_BATTLE_WIN] == VOLCAT_GAME);
  EXPECT_TRUE(SFX_CATEGORY[SFX_HATCH] == VOLCAT_EVENT);
}

static void testCombinedGainBounds() {
  EXPECT_TRUE(volumeCombine(10856, 100, 100) == 10856);
  EXPECT_TRUE(volumeCombine(10856, 50, 50) == 2714);
  EXPECT_TRUE(volumeCombine(10856, 100, 0) == 0);
  EXPECT_TRUE(volumeCombine(10856, 0, 100) == 0);
  EXPECT_TRUE(volumeCombine(32767, 255, 255) == 32767);
}

static void testDefaultBrightnessKeepsOldValues() {
  EXPECT_TRUE(brightTarget(BRIGHT_PCT_DEFAULT, false, false, 0, false) == 145);
  EXPECT_TRUE(brightTarget(BRIGHT_PCT_DEFAULT, true, false, 0, false) == 180);
}

static void testBrightnessMinimumAndMonotonic() {
  EXPECT_TRUE(brightPanelValue(1, true) == PANEL_BRIGHT_MIN);
  EXPECT_TRUE(brightPanelValue(0, false) == PANEL_BRIGHT_MIN);
  EXPECT_TRUE(brightPanelValue(50, true) < brightPanelValue(51, true));
  EXPECT_TRUE(brightPanelValue(200, true) == 180);
}

static void testDimmingOnlyGoesBelowChosenValue() {
  EXPECT_TRUE(brightTarget(100, true, true, 0, false) == 25);
  EXPECT_TRUE(brightTarget(100, false, false, 1, false) == 60);
  EXPECT_TRUE(brightTarget(1, false, false, 1, false) == PANEL_BRIGHT_MIN);
  EXPECT_TRUE(brightTarget(100, false, false, 2, false) == 8);
  EXPECT_TRUE(brightTarget(100, true, false, 0, true) == 0);
}

int main() {
  testPageStepClamps();
  testGalleryBackTarget();
  testWindowedDots();
  testPagerNavHit();
  testClockApplyButton();
  testPagedContentClearsThePager();
  testGameCloseAndResultSkip();
  testBattleButtonsInsideCircle();
  testBattleHitZones();
  testBattleResultRowsDoNotOverlap();
  testPersonalityRowsDoNotOverlap();
  testBoxAndProfileRows();
  testEvoChooserHit();
  testSwipeHints();
  testSwipeChevronsPointOutward();
  testSliderMapsXAndClampsAtEnds();
  testSliderThumbRoundTrips();
  testVolumeScaleBounds();
  testEverySfxHasAValidCategory();
  testCombinedGainBounds();
  testDefaultBrightnessKeepsOldValues();
  testBrightnessMinimumAndMonotonic();
  testDimmingOnlyGoesBelowChosenValue();
  if (failures) return 1;
  std::cout << "settings tests passed\n";
  return 0;
}
