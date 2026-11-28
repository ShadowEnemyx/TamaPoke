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
// Text rules: ASCII only, a line is at most HELP_LINE_MAX_CHARS characters (the bitmap
// font is 12 px wide at size 2 and the panel is round), the title at most
// HELP_TITLE_MAX_CHARS.

#define HELP_MAX_LINES 5
#define HELP_LINE_MAX_CHARS 24
#define HELP_TITLE_MAX_CHARS 16
#define HELP_NO_LINE ((StrId)0xFFFF)

enum : uint8_t {
  HELP_TOPIC_MAIN = 0, HELP_TOPIC_PET, HELP_TOPIC_CARE, HELP_TOPIC_GROWTH, HELP_TOPIC_DEX,
  HELP_TOPIC_GAMES, HELP_TOPIC_EXPEDITION, HELP_TOPIC_SETTINGS, HELP_TOPIC_BUTTONS
};

struct HelpTopic {
  uint8_t id;                    // HELP_TOPIC_*, unique
  StrId title;
  StrId lines[HELP_MAX_LINES];   // HELP_NO_LINE marks unused slots (at the end)
};

static const HelpTopic HELP_TOPICS[] = {
  { HELP_TOPIC_MAIN, S_HG_MAIN_T, { S_HG_MAIN_1, S_HG_MAIN_2, S_HG_MAIN_3, S_HG_MAIN_4, S_HG_MAIN_5 } },
  { HELP_TOPIC_PET, S_HG_PET_T, { S_HG_PET_1, S_HG_PET_2, S_HG_PET_3, S_HG_PET_4, S_HG_PET_5 } },
  { HELP_TOPIC_CARE, S_HG_CARE_T, { S_HG_CARE_1, S_HG_CARE_2, S_HG_CARE_3, S_HG_CARE_4, S_HG_CARE_5 } },
  { HELP_TOPIC_GROWTH, S_HG_GROW_T, { S_HG_GROW_1, S_HG_GROW_2, S_HG_GROW_3, S_HG_GROW_4, S_HG_GROW_5 } },
  { HELP_TOPIC_DEX, S_HG_DEX_T, { S_HG_DEX_1, S_HG_DEX_2, S_HG_DEX_3, S_HG_DEX_4, S_HG_DEX_5 } },
  { HELP_TOPIC_GAMES, S_HG_GAMES_T, { S_HG_GAMES_1, S_HG_GAMES_2, S_HG_GAMES_3, S_HG_GAMES_4, S_HG_GAMES_5 } },
  { HELP_TOPIC_EXPEDITION, S_HG_EXP_T, { S_HG_EXP_1, S_HG_EXP_2, S_HG_EXP_3, S_HG_EXP_4, S_HG_EXP_5 } },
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
