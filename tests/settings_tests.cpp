#include <iostream>

#include "settings_ui.h"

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

static void testSoundModeMigration() {
  EXPECT_TRUE(soundModeMigrated(SOUND_LOW) == SOUND_FULL);
  EXPECT_TRUE(soundModeMigrated(SOUND_MED) == SOUND_FULL);
  EXPECT_TRUE(soundModeMigrated(SOUND_FULL) == SOUND_FULL);
  EXPECT_TRUE(soundModeMigrated(SOUND_OFF) == SOUND_OFF);
  EXPECT_TRUE(soundModeMigrated(9) == SOUND_FULL);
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
  testSoundModeMigration();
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
