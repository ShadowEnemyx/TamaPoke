#pragma once
#include <stdint.h>
#include "audio.h"

// Pure synthesizer data and sample generation of the sound effects (no hardware): the note
// tables of every Sfx id and the oscillator that renders a note. audio.cpp streams the samples
// to the codec; tests/sfx_tests.cpp checks the tables (duration, peak) natively.

#define SAMPLE_RATE 16000

// Silence streamed through I2S after the amplifier is enabled and before the first note of
// every sound. The amplifier and the codec need a moment with running clocks before they pass
// audio; without this lead-in the first ~100 ms of a short sound (a tap blip) was lost on the
// board while long sounds stayed audible.
#define SFX_LEAD_IN_MS 60

// ---- sintetizador pequeño: onda, volumen, slide y ruido ----
enum Wave : uint8_t { W_SQUARE = 0, W_TRI, W_SOFT, W_NOISE };
struct Note {
  uint16_t f, ms;
  int16_t slide;
  uint8_t vol;
  uint8_t wave;
  uint16_t vibDepth;
  uint8_t vibRate;
};

#define SQ(f, ms, vol)       {f, ms, 0, vol, W_SQUARE, 0, 0}
#define TRI(f, ms, vol)      {f, ms, 0, vol, W_TRI, 0, 0}
#define SOFT(f, ms, vol)     {f, ms, 0, vol, W_SOFT, 0, 0}
#define NS(ms, vol)          {0, ms, 0, vol, W_NOISE, 0, 0}
#define SL(f, ms, to, vol, w) {f, ms, (int16_t)((to) - (f)), vol, w, 0, 0}
#define SIL(ms)              {0, ms, 0, 0, W_SQUARE, 0, 0}
#define VB(f, ms, to, vol, w, depth, rate) {f, ms, (int16_t)((to) - (f)), vol, w, depth, rate}

static const Note N_TAP[]    = {SQ(1047, 36, 84), SQ(1397, 44, 88)};  // two rising blips, ~80 ms: one 50 ms blip vanished on the board
static const Note N_EAT[]    = {SOFT(523, 42, 64), SIL(12), SOFT(659, 50, 70)};
static const Note N_PLAY[]   = {SL(760, 65, 1080, 92, W_TRI), SQ(1397, 55, 86)};
static const Note N_HEART[]  = {SOFT(1047, 70, 56), SIL(18), SOFT(1319, 105, 68)};
static const Note N_HATCH[]  = {TRI(523, 70, 60), TRI(659, 70, 64), TRI(784, 95, 68), SL(880, 190, 1320, 72, W_TRI)};
static const Note N_EVOLVE[] = {SL(392, 100, 560, 58, W_TRI), SL(523, 100, 740, 62, W_TRI), SL(659, 110, 960, 66, W_TRI), SL(880, 210, 1480, 76, W_SOFT)};
static const Note N_MEDAL[]  = {TRI(784, 60, 66), SIL(22), TRI(1047, 68, 72), SIL(20), SL(1175, 210, 1568, 78, W_TRI)};
static const Note N_DENY[]   = {SL(330, 120, 230, 70, W_SQUARE), SL(220, 150, 160, 64, W_SQUARE)};
static const Note N_BYE[]    = {SOFT(784, 130, 58), SOFT(659, 140, 55), SL(523, 260, 392, 54, W_SOFT)};
static const Note N_LEVEL[]  = {TRI(784, 65, 64), TRI(1047, 80, 70), SOFT(1319, 130, 70)};
static const Note N_BATTLE_WIN[]   = {TRI(659, 58, 66), TRI(784, 58, 68), TRI(988, 80, 72), SL(1175, 170, 1568, 76, W_TRI)};
static const Note N_BATTLE_LOSS[]  = {SL(392, 140, 330, 66, W_SOFT), SL(330, 140, 247, 62, W_SOFT), SOFT(196, 220, 56)};
static const Note N_CATCH_OK[]     = {TRI(784, 55, 68), TRI(988, 65, 72), SL(1175, 180, 1568, 78, W_TRI)};
static const Note N_CATCH_FAIL[]   = {NS(55, 50), SL(523, 80, 392, 64, W_SQUARE), SIL(16), SL(392, 180, 247, 62, W_SOFT)};
static const Note N_DAILY_GOAL[]   = {TRI(1175, 50, 68), SIL(22), TRI(1568, 70, 74), SOFT(1760, 95, 68)};
static const Note N_EVENT_SPARKLE[] = {NS(35, 36), TRI(1568, 42, 56), TRI(1976, 62, 60), SIL(18), TRI(1760, 56, 54)};
static const Note N_REST[]         = {SL(523, 125, 392, 48, W_SOFT), SOFT(330, 170, 42)};
static const Note N_COUNTER[]      = {SL(784, 75, 1175, 62, W_TRI), SIL(16), SQ(1568, 70, 74), NS(40, 42)};
static const Note N_MENU[]         = {TRI(988, 70, 84), SQ(1319, 82, 90)};
static const Note N_GAME_START[]   = {TRI(659, 58, 72), TRI(880, 64, 78), SQ(1175, 74, 82)};
static const Note N_BALL_BOUNCE[]  = {SL(820, 80, 520, 76, W_SQUARE)};
static const Note N_BALL_MISS[]    = {NS(55, 56), SL(360, 110, 210, 68, W_SOFT)};
static const Note N_MEMO_STEP[]    = {SQ(1047, 80, 72)};
static const Note N_MEMO_PAD_0[]   = {SOFT(349, 82, 76)};
static const Note N_MEMO_PAD_1[]   = {TRI(523, 82, 76)};
static const Note N_MEMO_PAD_2[]   = {TRI(784, 82, 76)};
static const Note N_MEMO_PAD_3[]   = {SQ(1047, 82, 76)};
static const Note N_ATTACK_QUICK[] = {SL(980, 58, 1320, 90, W_TRI), SQ(1760, 50, 84)};
static const Note N_ATTACK_HEAVY[] = {NS(40, 54), SL(330, 90, 700, 92, W_SQUARE), SQ(880, 70, 88)};
static const Note N_ENEMY_HIT[]    = {SL(300, 82, 160, 88, W_SQUARE), NS(56, 56)};
static const Note N_EFFECTIVE[]    = {TRI(988, 48, 82), TRI(1319, 54, 90), SQ(1760, 64, 86)};
static const Note N_WEAK_HIT[]     = {SOFT(420, 70, 58), SOFT(360, 90, 50)};
static const Note N_MINIGAME_OK[]  = {SL(1047, 46, 1568, 88, W_TRI), TRI(1760, 42, 78)};
static const Note N_MINIGAME_BAD[] = {NS(42, 52), SL(300, 95, 180, 70, W_SOFT)};
static const Note N_LOW_HP[]       = {SQ(740, 70, 74), SIL(38), SQ(740, 70, 74)};
static const Note N_EXPEDITION_START[] = {TRI(523, 52, 64), TRI(659, 62, 70), SL(784, 115, 1047, 72, W_TRI)};
static const Note N_EXPEDITION_FOUND[] = {TRI(784, 55, 70), TRI(1047, 58, 76), TRI(1319, 65, 78), SOFT(1568, 130, 72)};
static const Note N_EXPEDITION_CLAIM[] = {SOFT(988, 55, 66), TRI(1319, 70, 74), SL(1568, 115, 1976, 76, W_TRI)};
static const Note N_ITEM_USE[] = {SOFT(659, 48, 62), SL(784, 95, 1175, 70, W_TRI)};

// Pet mood sounds: own synthesis, not a species call.
static const Note N_PET_HAPPY[]  = {SL(880, 48, 1175, 62, W_TRI), SL(1047, 56, 1397, 66, W_TRI), SIL(14), VB(1175, 110, 1480, 64, W_SOFT, 30, 14)};
static const Note N_PET_HUNGRY[] = {VB(440, 150, 330, 58, W_SOFT, 26, 7), SIL(50), VB(392, 190, 280, 58, W_SOFT, 30, 7)};
static const Note N_PET_YAWN[]   = {SL(330, 150, 520, 52, W_SOFT), VB(520, 280, 190, 54, W_SOFT, 14, 6)};
static const Note N_PET_SAD[]    = {VB(520, 140, 430, 52, W_SOFT, 10, 8), SIL(30), VB(430, 240, 290, 50, W_SOFT, 14, 8)};
static const Note N_PET_PURR[]   = {VB(190, 170, 200, 48, W_SOFT, 22, 24), VB(210, 190, 170, 46, W_SOFT, 22, 24)};

struct SfxDef { const Note *n; uint8_t len; };
#define SFXD(table) { table, (uint8_t)(sizeof(table) / sizeof(table[0])) }  // length from the table itself
static const SfxDef SFX[SFX_COUNT] = {
  SFXD(N_TAP), SFXD(N_EAT), SFXD(N_PLAY), SFXD(N_HEART), SFXD(N_HATCH),
  SFXD(N_EVOLVE), SFXD(N_MEDAL), SFXD(N_DENY), SFXD(N_BYE), SFXD(N_LEVEL),
  SFXD(N_BATTLE_WIN), SFXD(N_BATTLE_LOSS), SFXD(N_CATCH_OK), SFXD(N_CATCH_FAIL),
  SFXD(N_DAILY_GOAL), SFXD(N_EVENT_SPARKLE), SFXD(N_REST), SFXD(N_COUNTER),
  SFXD(N_MENU), SFXD(N_GAME_START), SFXD(N_BALL_BOUNCE), SFXD(N_BALL_MISS), SFXD(N_MEMO_STEP),
  SFXD(N_MEMO_PAD_0), SFXD(N_MEMO_PAD_1), SFXD(N_MEMO_PAD_2), SFXD(N_MEMO_PAD_3),
  SFXD(N_ATTACK_QUICK), SFXD(N_ATTACK_HEAVY), SFXD(N_ENEMY_HIT), SFXD(N_EFFECTIVE),
  SFXD(N_WEAK_HIT), SFXD(N_MINIGAME_OK), SFXD(N_MINIGAME_BAD), SFXD(N_LOW_HP),
  SFXD(N_EXPEDITION_START), SFXD(N_EXPEDITION_FOUND), SFXD(N_EXPEDITION_CLAIM), SFXD(N_ITEM_USE),
  SFXD(N_PET_HAPPY), SFXD(N_PET_HUNGRY), SFXD(N_PET_YAWN), SFXD(N_PET_SAD), SFXD(N_PET_PURR),
};


static uint16_t noiseState = 0xACE1;
static int16_t nextNoise() {
  noiseState = (uint16_t)((noiseState >> 1) ^ (-(noiseState & 1u) & 0xB400u));
  return (noiseState & 1) ? 1 : -1;
}

static int16_t oscSample(uint8_t wave, int phase, int period, int16_t amp) {
  if (wave == W_NOISE) return (int16_t)(nextNoise() * amp);
  if (period <= 1) return 0;
  int p = phase % period;
  if (wave == W_TRI) {
    int half = period / 2;
    int v = (p < half) ? (-amp + (2 * amp * p) / half) : (amp - (2 * amp * (p - half)) / (period - half));
    return (int16_t)v;
  }
  if (wave == W_SOFT) {
    int half = period / 2;
    int q = (p < half) ? p : period - p;
    int v = (2 * amp * q) / half - amp;
    return (int16_t)(v * 3 / 4);
  }
  return (p < period / 2) ? amp : -amp;
}

// Fixed output gain of every note (the former "full" sound mode).
#define SFX_GAIN_PCT 118

// Peak amplitude (16-bit full scale is 32767) of a note before the master and group loudness.
inline int16_t sfxNoteAmp(const Note &note) {
  return (int16_t)(9200L * note.vol * SFX_GAIN_PCT / 10000);
}

inline int sfxNoteSamples(const Note &note) { return SAMPLE_RATE * note.ms / 1000; }

// Renders samples [start, start + n) of a note with peak amplitude maxAmp into out (mono).
// phase carries the oscillator phase across calls (start it at 0 for a new note).
inline void sfxRenderNote(const Note &note, int16_t maxAmp, int start, int n, int &phase, int16_t *out) {
  int total = sfxNoteSamples(note);
  uint16_t f = note.f;
  for (int i = 0; i < n; i++) {
    int16_t s = 0;
    int idx = start + i;
    if (note.wave == W_NOISE || f) {
      uint16_t curF = f;
      if (note.slide && total > 1) {
        int32_t v = (int32_t)note.f + ((int32_t)note.slide * idx) / total;
        curF = (v < 20) ? 20 : (uint16_t)v;
      }
      if (note.vibDepth && note.vibRate && curF) {
        int cycle = SAMPLE_RATE / note.vibRate;
        int half = cycle / 2;
        int ph = idx % cycle;
        int tri = (ph < half) ? (ph * 512 / half - 256) : (256 - (ph - half) * 512 / half);
        int32_t v = (int32_t)curF + ((int32_t)note.vibDepth * tri) / 256;
        curF = (v < 20) ? 20 : (uint16_t)v;
      }
      int period = curF ? (SAMPLE_RATE / curF) : 0;
      if (period < 2) period = 2;
      s = oscSample(note.wave, phase, period, maxAmp);
      if (idx < 64) s = (int16_t)(s * idx / 64);                    // attack ramp (anti-click)
      else if (idx > total - 96) s = (int16_t)(s * (total - idx) / 96);  // release ramp
      phase++;
    }
    out[i] = s;
  }
}
