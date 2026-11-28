#include <iostream>

#include "pet.h"
#include "scene_residents.h"

uint32_t gMockMillis = 0;
SerialMock Serial;

static int failures = 0;

#define EXPECT_TRUE(expr) do { \
  if (!(expr)) { \
    std::cerr << "FAIL: " << __FILE__ << ":" << __LINE__ << ": " << #expr << "\n"; \
    failures++; \
  } \
} while (0)

static bool anyAvail(uint16_t) { return true; }
static bool noneAvail(uint16_t) { return false; }
static bool onlyNoctowl(uint16_t d) { return d == 164; }

static void testGhostAndDarkLiveInGraveyard() {
  EXPECT_TRUE(DEX_TBL[92].biome == 6);    // Gastly
  EXPECT_TRUE(DEX_TBL[353].biome == 6);   // Shuppet
  EXPECT_TRUE(DEX_TBL[198].biome == 6);   // Murkrow
  EXPECT_TRUE(DEX_TBL[25].biome == 0);    // Pikachu stays in the meadow
  EXPECT_TRUE(DEX_TBL[4].biome == 3);     // Charmander stays in the volcano
}

static bool allResidentsValid() {
  for (uint8_t b = 0; b <= 6; b++)
    for (int n = 0; n < 2; n++)
      for (uint32_t s = 0; s < 3; s++) {
        uint16_t d = residentPick(b, n, s, 0, anyAvail, nullptr);
        if (d < 1 || d > DEX_COUNT) return false;
      }
  return true;
}

static void testResidentPickRules() {
  EXPECT_TRUE(allResidentsValid());
  EXPECT_TRUE(residentPick(0, true, 1, 0, onlyNoctowl, nullptr) == 164);  // availability filter
  EXPECT_TRUE(residentPick(0, true, 0, 0, noneAvail, nullptr) == 0);      // missing packs: no resident
  EXPECT_TRUE(residentPick(0, true, 0, 163, anyAvail, nullptr) != 163);   // never the pet's own species
  EXPECT_TRUE(residentPick(2, false, 7, 0, anyAvail, nullptr) == residentPick(2, false, 7, 0, anyAvail, nullptr));
  bool fly = false;
  residentPick(6, false, 0, 0, anyAvail, &fly);
  EXPECT_TRUE(fly);  // ghosts hover
}

int main() {
  testGhostAndDarkLiveInGraveyard();
  testResidentPickRules();
  if (failures) {
    std::cerr << failures << " test failures\n";
    return 1;
  }
  std::cout << "All scene tests passed\n";
  return 0;
}
