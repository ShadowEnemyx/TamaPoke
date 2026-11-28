#pragma once
#include <Arduino.h>

// Idiomas soportados. La fuente del firmware no tiene acentos: ambos textos van
// sin tildes ni enes (igual que ya iba el espanol).
enum Lang : uint8_t { LANG_ES = 0, LANG_EN, LANG_FR, LANG_DE, LANG_IT, LANG_PT, LANG_COUNT };
#define LANG_DEFAULT LANG_EN  // idioma por defecto: ingles

extern Lang gLang;  // idioma activo (definido en i18n.cpp)

// IDs de cadena. El orden debe coincidir con la tabla STRINGS de i18n.cpp.
enum StrId : uint16_t {
  // estado del bicho (statusMsg)
  S_EVOLVING, S_EATING, S_LIKES, S_HUNGRY, S_NEEDS_BATH,
  S_EXHAUSTED, S_SAD, S_CHUBBY, S_IS_SHINY, S_HAPPY,
  // ceremonias de despedida
  S_FAREWELL, S_RUNAWAY, S_GOODBYE,
  // huevo
  S_EGG_HDR, S_EGG_LEGEND, S_EGG_RARE, S_EGG_TOUCH, S_EGG_MOVES, S_EGG_ALMOST,
  // formatos compartidos
  S_POKEDEX_FMT,   // "POKEDEX %u/%u"
  S_NAME_FMT,      // "%s%s Nv.%u"
  // dialogo soltar
  S_RELEASE_FMT, S_YES, S_NO,
  // minijuego y saco
  S_HITS_FMT, S_STR_GAIN_FMT, S_NEW_RECORD, S_RECORD_FMT, S_HIT_FAST,
  S_SCORE_FMT, S_GREAT_JOY, S_PLUS_JOY,
  // reloj / ajustes
  S_SET_TIME, S_HOUR, S_MIN, S_CLOCK_CANCEL, S_LANG_LABEL,
  // celebracion
  S_MEDAL_BANNER, S_GREAT, S_STREAK_DAYS_FMT,
  // ficha: perfil
  S_STREAK_FMT, S_VIN, S_BERRY_UNK, S_BERRY_RED, S_BERRY_BLUE, S_BERRY_GREEN,
  S_INFO_FMT, S_RENAME_HINT,
  // ficha: combate
  S_BATTLE, S_STAT_ATK, S_STAT_DEF, S_STAT_SPE, S_STAT_WGT, S_TRAIN_STR,
  // ficha: medallas
  S_MEDALS_FMT, S_BACK,
  // teclado y galeria
  S_NAME, S_DETAIL_BACK,
  // barras
  S_BAR_FOOD, S_BAR_JOY, S_BAR_ENE, S_BAR_HYG,
  // marcador en vivo del minijuego
  S_REC_FMT,
  // ficha: pagina de progreso
  S_PROGRESS, S_LVL_FMT, S_NEXT_LVL_FMT, S_EVO_LABEL, S_FINAL_FORM,
  S_EVO_READY, S_EVO_BLOCKED, S_EVO_IN_FMT, S_MISTAKES_FMT,
  // modo de sonido (ajustes)
  S_PSAVE_ON, S_PSAVE_OFF,
  S_EVO_TAP,        // texto del boton de evolucion
  S_FAREWELL_BTN,   // texto del boton de despedida (lleva el nombre: "%s ...")
  S_RUNAWAY_BTN,    // texto del boton de escapada por abandono (final triste)
  // dialogos de decision (evolucionar/mantener, despedirse/quedaros)
  S_EVO_Q, S_EVO_KEEP, S_FAR_Q, S_FAR_GO, S_FAR_STAY,
  S_CHOOSE_REGION, S_CHOOSE_STARTER,  // seleccion inicial: region y starter (mismo orden que las tablas)
  S_NO_SPRITES, S_LOAD_SPRITES,  // aviso cuando falta el sprite en la SD
  S_WILD_BATTLE, S_FIGHT, S_RUN_BATTLE, S_WIN, S_LOSS, S_ROUNDS_FMT, S_DAMAGE_FMT, S_OK,
  S_ATTACK, S_DODGE, S_REST, S_HIT_FMT, S_MISSED, S_DODGED, S_RESTED_FMT, S_RAN,
  S_WL_FMT, S_BSTREAK_FMT, S_BBEST_FMT, S_ATK_GAIN_FMT, S_DEF_GAIN_FMT, S_SPD_GAIN_FMT, S_HYG_GAIN_FMT,
  S_COUNTER_READY, S_NO_REST, S_WILD_Q, S_LATER,
  S_QUICK_ATTACK, S_HEAVY_ATTACK,
  S_ENEMY_DODGED, S_GUARD,
  S_GAME_BALL, S_GAME_CATCH, S_GAME_MEMO, S_GAME_CLEAN, S_GAME_TYPE, S_CATCH_TITLE, S_CLEAN_TITLE, S_TYPE_TITLE, S_ROUND_FMT,
  S_EVENT_FOUND, S_EVENT_PET, S_EVENT_LUCKY,
  S_PERSONALITY, S_PERS_BALANCED, S_PERS_PLAYFUL, S_PERS_BRAVE, S_PERS_CALM, S_PERS_LAZY,
  S_PERS_BALANCED_HINT, S_PERS_PLAYFUL_HINT, S_PERS_BRAVE_HINT, S_PERS_CALM_HINT, S_PERS_LAZY_HINT,
  S_RECORDS, S_AGE_DAYS_FMT,
  S_DAILY, S_DONE, S_REWARD, S_GOAL_CARE, S_GOAL_PLAY, S_GOAL_BATTLE, S_GOAL_CATCH, S_GOAL_MEMO,
  S_CATCH_WILD, S_LEAVE_WILD, S_CAUGHT_OK, S_ESCAPED, S_CAUGHT_MARK, S_RAISED_MARK,
  S_FILTER_ALL,
  S_EFFECTIVE, S_NOT_EFFECTIVE,
  S_BOX, S_NO_CATCHES, S_CAUGHT_COUNT_FMT,
  S_HAPPY_FB, S_BOND_GAIN, S_WAIT,
  S_MORNING, S_DAY, S_EVENING, S_NIGHT,
  S_DEX_GOAL_FMT, S_DEX_REWARD, S_KNOWN_FMT,
  S_SORT_DEX, S_SORT_TYPE, S_SORT_RAISED, S_PAGE_FMT,
  S_CLOSE_CHANCE,
  S_EXPEDITION, S_EXP_15, S_EXP_30, S_EXP_60, S_EXP_IN_FMT, S_EXP_READY, S_EXP_HUD_TOUR, S_EXP_HUD_BAG,
  S_EXP_CLAIM, S_INVENTORY, S_INV_FULL, S_NEED_ENE_FMT,
  S_ITEM_SNACK, S_ITEM_ENERGY, S_ITEM_CARE, S_ITEM_TRAIN, S_FOUND_ITEM_FMT,
  S_TRAIN_ATK, S_TRAIN_DEF, S_TRAIN_SPE, S_ITEM_MAXED,
  S_COLLECTION, S_FRAME_FMT, S_NEW_FRAME,
  S_RANK_TRAINER, S_RANK_SCOUT, S_RANK_COLLECTOR, S_RANK_RESEARCHER, S_RANK_MASTER,
  S_RANK_KANTO, S_RANK_JOHTO, S_RANK_JOHTO_MASTER, S_RANK_COMPLETE,
  S_RANK_HOENN, S_RANK_COMPLETE_ALL,
  S_MEMO_WATCH, S_MEMO_TURN_FMT, S_MEMO_WRONG,
  // kurze UI-Texte, die vorher als englische Literale im Sketch standen
  S_PLAY, S_LEVEL_SHORT_FMT, S_ROUND_SHORT_FMT, S_RAISED_CAUGHT_FMT,
  S_STATUS_NEW, S_STATUS_FLASH_NO,
  S_GOOD_MORNING,
  // Schrittzaehler und Trail-Belohnungen
  S_STEPS, S_STEPS_TODAY_FMT, S_STEPS_TOTAL_FMT, S_TRAIL_RANK_FMT,
  S_SHINY_LUCK_FMT, S_CATCH_BONUS_FMT, S_STEP_GOAL_FMT, S_STEP_REWARD,
  S_EXP_COAST, S_EXP_VOLCANO, S_EXP_FOREST, S_EXP_SEALS_FMT,
  S_EXP_WALK_PROGRESS, S_EXP_WALK_EARNED,
  S_EVO_NEED_BOND,
  S_SET_VOLUME, S_SET_BRIGHT, S_SET_LANG, S_SET_ABOUT, S_TEST, S_VOL_PET, S_VOL_UI, S_VOL_GAME, S_VOL_EVENT,  // settings pages
  // minigame picker texts and the lanes / fishing games
  S_GAME_LANES, S_GAME_FISH,
  S_GI_BALL_1, S_GI_BALL_2, S_GI_BALL_R, S_GI_CATCH_1, S_GI_CATCH_2, S_GI_CATCH_R, S_GI_MEMO_1, S_GI_MEMO_2, S_GI_MEMO_R,
  S_GI_CLEAN_1, S_GI_CLEAN_2, S_GI_CLEAN_R, S_GI_TYPE_1, S_GI_TYPE_2, S_GI_TYPE_R, S_GI_LANES_1, S_GI_LANES_2, S_GI_LANES_R,
  S_GI_FISH_1, S_GI_FISH_2, S_GI_FISH_R,
  S_LANE_PARRY, S_LANE_SHIELD, S_LANE_OUCH,
  S_FISH_CAST, S_FISH_WAIT, S_FISH_BITE, S_FISH_EARLY, S_FISH_AWAY, S_FISH_SMALL, S_FISH_MEDIUM, S_FISH_RARE, S_FISH_CAST_FMT,
  S_GAME_TILT, S_GAME_RHYTHM, S_GI_TILT_1, S_GI_TILT_2, S_GI_TILT_R, S_GI_RHYTHM_1, S_GI_RHYTHM_2, S_GI_RHYTHM_R, S_TILT_DRAG, S_TILT_HOLD, S_TILT_RECENTER, S_RHY_PERFECT, S_RHY_GOOD, S_RHY_MISS, S_RHY_COMBO_FMT,
  // in-game guide pages (help_guide.h): title + up to five lines per topic
  S_HG_MAIN_T, S_HG_MAIN_1, S_HG_MAIN_2, S_HG_MAIN_3, S_HG_MAIN_4, S_HG_MAIN_5,
  S_HG_PET_T, S_HG_PET_1, S_HG_PET_2, S_HG_PET_3, S_HG_PET_4, S_HG_PET_5,
  S_HG_CARE_T, S_HG_CARE_1, S_HG_CARE_2, S_HG_CARE_3, S_HG_CARE_4, S_HG_CARE_5,
  S_HG_GROW_T, S_HG_GROW_1, S_HG_GROW_2, S_HG_GROW_3, S_HG_GROW_4, S_HG_GROW_5,
  S_HG_DEX_T, S_HG_DEX_1, S_HG_DEX_2, S_HG_DEX_3, S_HG_DEX_4, S_HG_DEX_5,
  S_HG_GAMES_T, S_HG_GAMES_1, S_HG_GAMES_2, S_HG_GAMES_3, S_HG_GAMES_4, S_HG_GAMES_5,
  S_HG_EXP_T, S_HG_EXP_1, S_HG_EXP_2, S_HG_EXP_3, S_HG_EXP_4, S_HG_EXP_5,
  S_HG_SET_T, S_HG_SET_1, S_HG_SET_2, S_HG_SET_3, S_HG_SET_4, S_HG_SET_5,
  S_HG_BTN_T, S_HG_BTN_1, S_HG_BTN_2, S_HG_BTN_3, S_HG_BTN_4, S_HG_BTN_5,
  S_HG_FOOD_T, S_HG_FOOD_1, S_HG_FOOD_2, S_HG_FOOD_3, S_HG_FOOD_4, S_HG_FOOD_5,
  S_HG_LIFE_T, S_HG_LIFE_1, S_HG_LIFE_2, S_HG_LIFE_3, S_HG_LIFE_4, S_HG_LIFE_5,
  S_HG_WILD_T, S_HG_WILD_1, S_HG_WILD_2, S_HG_WILD_3, S_HG_WILD_4, S_HG_WILD_5,
  S_HG_TRAIN_T, S_HG_TRAIN_1, S_HG_TRAIN_2, S_HG_TRAIN_3, S_HG_TRAIN_4, S_HG_TRAIN_5,
  S_HG_CATCH_T, S_HG_CATCH_1, S_HG_CATCH_2, S_HG_CATCH_3, S_HG_CATCH_4, S_HG_CATCH_5,
  S_HG_LUCK_T, S_HG_LUCK_1, S_HG_LUCK_2, S_HG_LUCK_3, S_HG_LUCK_4, S_HG_LUCK_5,
  S_HG_GOALS_T, S_HG_GOALS_1, S_HG_GOALS_2, S_HG_GOALS_3, S_HG_GOALS_4, S_HG_GOALS_5,
  S_HG_STEPS_T, S_HG_STEPS_1, S_HG_STEPS_2, S_HG_STEPS_3, S_HG_STEPS_4, S_HG_STEPS_5,
  STR_COUNT
};

const char *T(StrId id);       // texto en el idioma activo
const char *dexName(int16_t dex); // nombre de Pokemon en el idioma activo
const char *medalName(int i);  // banner de medalla (MED_COUNT)
const char *medalLabel(int i); // etiqueta corta de medalla
const char *medalDesc(int i);  // descripcion larga de medalla

void loadLang();             // lee el idioma de NVS (llamar en setup)
void setLang(Lang l);        // cambia y persiste el idioma
