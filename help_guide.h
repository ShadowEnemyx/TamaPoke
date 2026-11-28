#pragma once
#include <stddef.h>
#include <stdint.h>
#include "i18n.h"

// Data of the in-game guide (Settings > About > Help). One row per topic, one page
// per row; the page count, the pager dots and the "n/m" label derive from the table.
//
// To add a topic (do this whenever a feature, gesture, setting or screen changes):
//   1. add an id to the HELP_TOPIC_* enum,
//   2. add a title and up to HELP_MAX_LINES line ids (S_HG_<TOPIC>_T, S_HG_<TOPIC>_1...)
//      at the end of StrId in i18n.h and their texts for ALL six languages at the end of
//      each language block in i18n.cpp (same order),
//   3. add the row to HELP_TOPICS below; unused line slots stay HELP_NO_LINE,
//   4. run `make test`: it checks that every topic has a title and non-empty ASCII
//      lines in every language that fit the page (HELP_LINE_MAX_CHARS per line).
//
// Icon list pages: a topic may give an icon id per line (`icons`, same slot order as `lines`;
// HELPICON_NONE = 0 means no icon, so text-only rows and old topics need nothing). A topic
// with at least one icon is drawn as rows: the icon (about 36 px) on the left and the text
// left-aligned next to it (HELP_ICON_TEXT_X), instead of centred text. To add an icon, add an
// id to the HELPICON_* enum, a case in drawHelpIcon() in TamaPoke.ino (reuse the existing
// drawing helpers, no image assets) and run `make test`: it checks the ids and that every row
// fits the round panel.
// Text rules: ASCII only, a line is at most HELP_LINE_MAX_CHARS characters (the bitmap
// font is 12 px wide at size 2 and the panel is round), the title at most
// HELP_TITLE_MAX_CHARS.

#define HELP_MAX_LINES 5
#define HELP_LINE_MAX_CHARS 24
#define HELP_TITLE_MAX_CHARS 16
#define HELP_NO_LINE ((StrId)0xFFFF)

// Icon ids of the icon list pages. The item ids follow ExpeditionItem order (snack, energy,
// care, train): HELPICON_ITEM_SNACK + item.
enum : uint8_t {
  HELPICON_NONE = 0, HELPICON_FOOD, HELPICON_PLAY, HELPICON_LIGHT, HELPICON_CLEAN,
  HELPICON_ITEM_SNACK, HELPICON_ITEM_ENERGY, HELPICON_ITEM_CARE, HELPICON_ITEM_TRAIN,
  HELPICON_COMPASS, HELPICON_RING, HELPICON_CHEST, HELPICON_COUNT
};
static_assert(HELPICON_ITEM_TRAIN - HELPICON_ITEM_SNACK == 3, "item icons follow the item order");

// Icon rows: icon centre x, text start x and the centre y of row i.
#define HELP_ICON_X 68
#define HELP_ICON_TEXT_X 92
#define HELP_ICON_ROW_Y0 120
#define HELP_ICON_ROW_STEP 38
inline int helpIconRowY(uint8_t row) { return HELP_ICON_ROW_Y0 + row * HELP_ICON_ROW_STEP; }

enum : uint8_t {
  HELP_TOPIC_MAIN, HELP_TOPIC_PET, HELP_TOPIC_CARE, HELP_TOPIC_FOOD, HELP_TOPIC_GROWTH,
  HELP_TOPIC_LIFE, HELP_TOPIC_WILD, HELP_TOPIC_TRAIN, HELP_TOPIC_CATCH, HELP_TOPIC_LUCK,
  HELP_TOPIC_DEX, HELP_TOPIC_GOALS, HELP_TOPIC_GAMES, HELP_TOPIC_STEPS, HELP_TOPIC_ADVENTURE,
  HELP_TOPIC_SETTINGS, HELP_TOPIC_BUTTONS, HELP_TOPIC_SUPPLIES, HELP_TOPIC_TRIP
};

struct HelpTopic {
  uint8_t id;                    // HELP_TOPIC_*, unique
  StrId title;
  StrId lines[HELP_MAX_LINES];   // HELP_NO_LINE marks unused slots (at the end)
  uint8_t icons[HELP_MAX_LINES] = {};  // HELPICON_* per line (optional; makes it an icon list page)
};

static const HelpTopic HELP_TOPICS[] = {
  { HELP_TOPIC_MAIN, S_HG_MAIN_T, { S_HG_MAIN_1, S_HG_MAIN_2, S_HG_MAIN_3, S_HG_MAIN_4, S_HG_MAIN_5 } },
  { HELP_TOPIC_PET, S_HG_PET_T, { S_HG_PET_1, S_HG_PET_2, S_HG_PET_3, S_HG_PET_4, S_HG_PET_5 } },  // Hop depends on mood and sprite availability.
  { HELP_TOPIC_CARE, S_HG_CARE_T, { S_HG_CARE_1, S_HG_CARE_2, S_HG_CARE_3, S_HG_CARE_4, S_HG_CARE_5 },
    { HELPICON_FOOD, HELPICON_PLAY, HELPICON_LIGHT, HELPICON_CLEAN, HELPICON_NONE } },
  { HELP_TOPIC_FOOD, S_HG_FOOD_T, { S_HG_FOOD_1, S_HG_FOOD_2, S_HG_FOOD_3, S_HG_FOOD_4, S_HG_FOOD_5 } },
  { HELP_TOPIC_SUPPLIES, S_HG_SUP_T, { S_HG_SUP_1, S_HG_SUP_2, S_HG_SUP_3, S_HG_SUP_4, S_HG_SUP_5 },
    { HELPICON_ITEM_SNACK, HELPICON_ITEM_ENERGY, HELPICON_ITEM_CARE, HELPICON_ITEM_TRAIN, HELPICON_NONE } },
  { HELP_TOPIC_GROWTH, S_HG_GROW_T, { S_HG_GROW_1, S_HG_GROW_2, S_HG_GROW_3, S_HG_GROW_4, S_HG_GROW_5 } },
  { HELP_TOPIC_LIFE, S_HG_LIFE_T, { S_HG_LIFE_1, S_HG_LIFE_2, S_HG_LIFE_3, S_HG_LIFE_4, S_HG_LIFE_5 } },
  { HELP_TOPIC_WILD, S_HG_WILD_T, { S_HG_WILD_1, S_HG_WILD_2, S_HG_WILD_3, S_HG_WILD_4, S_HG_WILD_5 } },
  { HELP_TOPIC_TRAIN, S_HG_TRAIN_T, { S_HG_TRAIN_1, S_HG_TRAIN_2, S_HG_TRAIN_3, S_HG_TRAIN_4, S_HG_TRAIN_5 } },
  { HELP_TOPIC_CATCH, S_HG_CATCH_T, { S_HG_CATCH_1, S_HG_CATCH_2, S_HG_CATCH_3, S_HG_CATCH_4, S_HG_CATCH_5 } },
  { HELP_TOPIC_LUCK, S_HG_LUCK_T, { S_HG_LUCK_1, S_HG_LUCK_2, S_HG_LUCK_3, S_HG_LUCK_4, S_HG_LUCK_5 } },
  { HELP_TOPIC_DEX, S_HG_DEX_T, { S_HG_DEX_1, S_HG_DEX_2, S_HG_DEX_3, S_HG_DEX_4, S_HG_DEX_5 } },
  { HELP_TOPIC_GOALS, S_HG_GOALS_T, { S_HG_GOALS_1, S_HG_GOALS_2, S_HG_GOALS_3, S_HG_GOALS_4, S_HG_GOALS_5 } },
  { HELP_TOPIC_GAMES, S_HG_GAMES_T, { S_HG_GAMES_1, S_HG_GAMES_2, S_HG_GAMES_3, S_HG_GAMES_4, S_HG_GAMES_5 } },
  { HELP_TOPIC_STEPS, S_HG_STEPS_T, { S_HG_STEPS_1, S_HG_STEPS_2, S_HG_STEPS_3, S_HG_STEPS_4, S_HG_STEPS_5 } },
  { HELP_TOPIC_ADVENTURE, S_HG_ADV_T, { S_HG_ADV_1, S_HG_ADV_2, S_HG_ADV_3, S_HG_ADV_4, S_HG_ADV_5 },
    { HELPICON_COMPASS, HELPICON_RING, HELPICON_CHEST, HELPICON_NONE, HELPICON_NONE } },
  { HELP_TOPIC_TRIP, S_HG_TRIP_T, { S_HG_TRIP_1, S_HG_TRIP_2, S_HG_TRIP_3, S_HG_TRIP_4, S_HG_TRIP_5 } },
  { HELP_TOPIC_SETTINGS, S_HG_SET_T, { S_HG_SET_1, S_HG_SET_2, S_HG_SET_3, S_HG_SET_4, S_HG_SET_5 } },
  { HELP_TOPIC_BUTTONS, S_HG_BTN_T, { S_HG_BTN_1, S_HG_BTN_2, S_HG_BTN_3, S_HG_BTN_4, S_HG_BTN_5 } },
};
#define HELP_PAGE_COUNT ((uint8_t)(sizeof(HELP_TOPICS) / sizeof(HELP_TOPICS[0])))

// Number of used lines of a topic (slots before the first HELP_NO_LINE).
inline uint8_t helpTopicLineCount(const HelpTopic &t) {
  uint8_t n = 0;
  while (n < HELP_MAX_LINES && t.lines[n] != HELP_NO_LINE) n++;
  return n;
}

// True when the topic is an icon list page (any line has an icon).
inline bool helpTopicHasIcons(const HelpTopic &t) {
  for (uint8_t i = 0; i < HELP_MAX_LINES; i++)
    if (t.icons[i] != HELPICON_NONE) return true;
  return false;
}
