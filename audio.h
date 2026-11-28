#pragma once
#include <stdint.h>

// Efectos de sonido del juego (cola, no bloqueante). El orden coincide con la
// tabla SFX de audio.cpp.
enum Sfx : uint8_t {
  SFX_TAP = 0,  // tocar / boton
  SFX_EAT,      // comer
  SFX_PLAY,     // punto del minijuego / golpe
  SFX_HEART,    // le gusta / mimo
  SFX_HATCH,    // eclosion
  SFX_EVOLVE,   // evolucion
  SFX_MEDAL,    // medalla / hito
  SFX_DENY,     // accion no permitida
  SFX_BYE,      // despedida
  SFX_LEVEL,    // sube de nivel
  SFX_BATTLE_WIN,
  SFX_BATTLE_LOSS,
  SFX_CATCH_OK,
  SFX_CATCH_FAIL,
  SFX_DAILY_GOAL,
  SFX_EVENT_SPARKLE,
  SFX_REST,
  SFX_COUNTER,
  SFX_MENU,
  SFX_GAME_START,
  SFX_BALL_BOUNCE,
  SFX_BALL_MISS,
  SFX_MEMO_STEP,
  SFX_MEMO_PAD_0,
  SFX_MEMO_PAD_1,
  SFX_MEMO_PAD_2,
  SFX_MEMO_PAD_3,
  SFX_ATTACK_QUICK,
  SFX_ATTACK_HEAVY,
  SFX_ENEMY_HIT,
  SFX_EFFECTIVE,
  SFX_WEAK_HIT,
  SFX_MINIGAME_OK,
  SFX_MINIGAME_BAD,
  SFX_LOW_HP,
  SFX_EXPEDITION_START,
  SFX_EXPEDITION_FOUND,
  SFX_EXPEDITION_CLAIM,
  SFX_ITEM_USE,
  SFX_PET_HAPPY,   // mood sound: happy
  SFX_PET_HUNGRY,  // mood sound: hungry
  SFX_PET_YAWN,    // mood sound: yawn when falling asleep / tired
  SFX_PET_SAD,     // mood sound: sad / lonely
  SFX_PET_PURR,    // mood sound: content after feeding / bathing
  SFX_COUNT
};

enum SoundMode : uint8_t {
  SOUND_OFF = 0,
  SOUND_LOW,
  SOUND_MED,
  SOUND_FULL,
};

void audioBegin();          // init ES8311 + I2S + amplificador + tarea de audio
void sfxPlay(uint8_t id);   // encola un efecto (no bloquea el loop)
void audioSetEnabled(bool on);
bool audioEnabled();
void audioSetMode(uint8_t mode);
uint8_t audioMode();
void audioSetVolume(uint8_t pct);  // loudness 0..100, RAM only (drag-friendly)
uint8_t audioVolume();
void audioSaveVolume();         // persists master + category loudness (NVS "vol", "vol_pet", "vol_ui", "vol_game", "vol_evt")
void audioSetCategoryVolume(uint8_t cat, uint8_t pct);  // cat = VOLCAT_* (settings_ui.h), RAM only
uint8_t audioCategoryVolume(uint8_t cat);
void sfxPlayTest(uint8_t id, bool masterOnly = false);  // settings test beep: ignores the sound-mode gate; masterOnly also ignores the category loudness
bool audioBusy();
void speciesChirpPlay(int16_t dex, bool force = false);  // eigener, synthetisierter Spezies-Chirp
