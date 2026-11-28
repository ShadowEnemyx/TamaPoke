#include <iostream>
#include <set>
#include <string.h>

#include "help_guide.h"
#include "nav_ui.h"
#include "pet.h"

static int failures = 0;

#define EXPECT_TRUE(expr) do { \
  if (!(expr)) { \
    std::cerr << "FAIL: " << __FILE__ << ":" << __LINE__ << ": " << #expr << "\n"; \
    failures++; \
  } \
} while (0)

// The page counter sits at y 340; the last row must end above it.
static bool y_bottom_overlaps_page_label(int rowY) { return rowY + 19 > 332; }

static bool textFits(StrId id, size_t maxLen) {
  const char *t = T(id);
  if (!t || !t[0] || strlen(t) > maxLen) return false;
  for (const char *p = t; *p; p++)
    if ((unsigned char)*p < 32 || (unsigned char)*p > 126) return false;
  return true;
}

static bool topicIdsAreUnique() {
  std::set<uint8_t> ids;
  for (uint8_t i = 0; i < HELP_PAGE_COUNT; i++) ids.insert(HELP_TOPICS[i].id);
  return ids.size() == HELP_PAGE_COUNT;
}

// The used slots come first, at least one line, and nothing follows the first unused slot.
// Every string id belongs to exactly one page (a copy-paste slip would show the same text twice).
static bool stringIdsAreUnique() {
  std::set<uint16_t> ids;
  size_t used = 0;
  for (uint8_t i = 0; i < HELP_PAGE_COUNT; i++) {
    ids.insert(HELP_TOPICS[i].title);
    used++;
    for (uint8_t k = 0; k < helpTopicLineCount(HELP_TOPICS[i]); k++) {
      ids.insert(HELP_TOPICS[i].lines[k]);
      used++;
    }
  }
  return ids.size() == used;
}

static bool lineSlotsAreContiguous() {
  for (uint8_t i = 0; i < HELP_PAGE_COUNT; i++) {
    const HelpTopic &t = HELP_TOPICS[i];
    uint8_t n = helpTopicLineCount(t);
    if (n == 0) return false;
    for (uint8_t k = n; k < HELP_MAX_LINES; k++)
      if (t.lines[k] != HELP_NO_LINE) return false;
  }
  return true;
}

static bool everyLanguageHasShortAsciiText() {
  for (uint8_t l = 0; l < LANG_COUNT; l++) {
    setLang((Lang)l);
    for (uint8_t i = 0; i < HELP_PAGE_COUNT; i++) {
      const HelpTopic &t = HELP_TOPICS[i];
      if (!textFits(t.title, HELP_TITLE_MAX_CHARS)) return false;
      for (uint8_t k = 0; k < helpTopicLineCount(t); k++)
        if (!textFits(t.lines[k], HELP_LINE_MAX_CHARS)) return false;
    }
  }
  return true;
}

// Icon lists: ids are valid, only used lines carry an icon, and every row (icon and text at the
// longest allowed length) fits the round panel.
static void testIconListPages() {
  bool idsValid = true, onlyUsedLines = true, rowsFit = true;
  uint32_t seen = 0;
  for (uint8_t i = 0; i < HELP_PAGE_COUNT; i++) {
    const HelpTopic &t = HELP_TOPICS[i];
    uint8_t n = helpTopicLineCount(t);
    for (uint8_t k = 0; k < HELP_MAX_LINES; k++) {
      if (t.icons[k] >= HELPICON_COUNT) idsValid = false;
      if (k >= n && t.icons[k] != HELPICON_NONE) onlyUsedLines = false;
      if (t.icons[k] != HELPICON_NONE) seen |= 1u << t.icons[k];
    }
    if (!helpTopicHasIcons(t)) continue;
    for (uint8_t k = 0; k < n; k++) {
      int y = helpIconRowY(k);
      if (!rectInsideCircle(HELP_ICON_TEXT_X, y - 7, HELP_LINE_MAX_CHARS * 12, 14, 228)) rowsFit = false;
      if (!rectInsideCircle(HELP_ICON_X - 19, y - 19, 38, 38, 228)) rowsFit = false;
      if (k + 1 < n && helpIconRowY(k + 1) - y < 38) rowsFit = false;  // rows do not touch
    }
    if (y_bottom_overlaps_page_label(helpIconRowY(n - 1))) rowsFit = false;
  }
  EXPECT_TRUE(idsValid);
  EXPECT_TRUE(onlyUsedLines);
  EXPECT_TRUE(rowsFit);
  // every supply item and every main-screen care button has an icon row somewhere
  for (uint8_t item = 0; item < EXP_ITEM_COUNT; item++) EXPECT_TRUE(seen & (1u << (HELPICON_ITEM_SNACK + item)));
  for (uint8_t id = HELPICON_FOOD; id <= HELPICON_CLEAN; id++) EXPECT_TRUE(seen & (1u << id));
  EXPECT_TRUE(!helpTopicHasIcons(HELP_TOPICS[0]));  // old text-only topics are unchanged
}

static void testGuideTable() {
  EXPECT_TRUE(HELP_PAGE_COUNT >= 16 && HELP_PAGE_COUNT <= 24);
  EXPECT_TRUE(stringIdsAreUnique());
  EXPECT_TRUE(topicIdsAreUnique());
  EXPECT_TRUE(lineSlotsAreContiguous());
  EXPECT_TRUE(everyLanguageHasShortAsciiText());
}

static void testLineCountStopsAtTheFirstUnusedSlot() {
  HelpTopic t = { 0, S_HG_MAIN_T, { S_HG_MAIN_1, S_HG_MAIN_2, HELP_NO_LINE, HELP_NO_LINE, HELP_NO_LINE } };
  EXPECT_TRUE(helpTopicLineCount(t) == 2);
  HelpTopic full = HELP_TOPICS[0];
  EXPECT_TRUE(helpTopicLineCount(full) == HELP_MAX_LINES);
}

// Every medal label fits its chip (text starts 44 px in) at the size the card picks.
static void testMedalLabelsFitTheirChip() {
  bool ok = true;
  for (uint8_t l = 0; l < LANG_COUNT; l++) {
    setLang((Lang)l);
    for (int i = 0; i < MED_COUNT; i++) {
      const char *d = medalDesc(i);
      int n = (int)strlen(d);
      if (n * (medalTextSize(n) == 2 ? 12 : 6) > MEDAL_TEXT_W) ok = false;
    }
  }
  EXPECT_TRUE(ok);
}

int main() {
  testMedalLabelsFitTheirChip();
  testGuideTable();
  testIconListPages();
  testLineCountStopsAtTheFirstUnusedSlot();
  if (failures) return 1;
  std::cout << "help guide tests passed\n";
  return 0;
}
