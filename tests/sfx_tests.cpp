#include <iostream>
#include <stdlib.h>
#include <vector>

#include "settings_ui.h"
#include "sfx_synth.h"

static int failures = 0;

#define EXPECT_TRUE(expr) do { \
  if (!(expr)) { \
    std::cerr << "FAIL: " << __FILE__ << ":" << __LINE__ << ": " << #expr << "\n"; \
    failures++; \
  } \
} while (0)

struct SfxStats {
  int ms;
  int peak;       // 0..32767 at master 100 and group 100
  int firstLoud;  // ms until a sample exceeds ~10 % of full scale
};

static SfxStats measure(uint8_t id) {
  const SfxDef &d = SFX[id];
  SfxStats s = { 0, 0, -1 };
  int total = 0;
  for (uint8_t k = 0; k < d.len; k++) {
    const Note &n = d.n[k];
    int count = sfxNoteSamples(n), phase = 0;
    std::vector<int16_t> out(count);
    sfxRenderNote(n, (int16_t)volumeCombine(sfxNoteAmp(n), 100, 100), 0, count, phase, out.data());
    for (int i = 0; i < count; i++) {
      int a = abs(out[i]);
      if (a > s.peak) s.peak = a;
      if (a > 3277 && s.firstLoud < 0) s.firstLoud = (total + i) * 1000 / SAMPLE_RATE;
    }
    total += count;
  }
  s.ms = total * 1000 / SAMPLE_RATE;
  return s;
}

// A sound shorter than ~80 ms or weaker than 10 % of full scale was inaudible on the board's
// small speaker; none may be louder than the loudest of the original set (about 31 %).
static void testEverySfxIsLongAndLoudEnough() {
  bool ok = true;
  for (uint8_t id = 0; id < SFX_COUNT; id++) {
    SfxStats s = measure(id);
    if (s.ms < 80 || s.peak < 3277 || s.peak > 10500 || s.firstLoud < 0 || s.firstLoud > 10) {
      std::cerr << "sfx " << (int)id << ": ms=" << s.ms << " peak=" << s.peak << " firstLoud=" << s.firstLoud << "\n";
      ok = false;
    }
  }
  EXPECT_TRUE(ok);
}

static void testUiAndGameSoundsAreNotJustABlip() {
  EXPECT_TRUE(measure(SFX_TAP).ms >= 80);
  EXPECT_TRUE(measure(SFX_MENU).ms >= 120);
  EXPECT_TRUE(measure(SFX_ATTACK_QUICK).ms >= 100);
  EXPECT_TRUE(measure(SFX_ATTACK_HEAVY).ms >= 180);
  EXPECT_TRUE(measure(SFX_ENEMY_HIT).ms >= 120);
}

static void testCategoryTestSoundsBelongToTheirSlider() {
  for (uint8_t cat = 0; cat < VOLCAT_COUNT; cat++) {
    uint8_t id = SFX_TEST_FOR_CAT[cat];
    EXPECT_TRUE(SFX_CATEGORY[id] == cat);
    EXPECT_TRUE(measure(id).ms >= 190);  // clearly audible, not a blip
  }
  EXPECT_TRUE(sizeof(SFX_TEST_FOR_CAT) == VOLCAT_COUNT);
}

static void testLeadInIsASensibleSilence() {
  EXPECT_TRUE(SFX_LEAD_IN_MS >= 40 && SFX_LEAD_IN_MS <= 120);
}

int main() {
  testEverySfxIsLongAndLoudEnough();
  testUiAndGameSoundsAreNotJustABlip();
  testCategoryTestSoundsBelongToTheirSlider();
  testLeadInIsASensibleSilence();
  if (failures) return 1;
  std::cout << "sfx tests passed\n";
  return 0;
}
