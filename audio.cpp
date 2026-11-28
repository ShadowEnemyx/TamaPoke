#include "audio.h"
#include "species_chirp.h"
#include "dex.h"
#include "settings_ui.h"
#include "sfx_synth.h"
#include "pin_config.h"
#include <Arduino.h>
#include <Wire.h>
#include <ESP_I2S.h>
#include <Preferences.h>

// ---------------------------------------------------------------------------
// Audio del TamaPoke: códec ES8311 (DAC -> amplificador PA -> altavoz) por I2S.
// Init del ES8311 portado del driver oficial de Espressif (esp-bsp), fijado a
// MCLK=4.096MHz (256*fs), 16kHz, 16-bit, esclavo I2S. Los efectos son tonos
// cuadrados (estilo Game Boy) sintetizados en una tarea aparte para no
// bloquear el loop de juego.
// ---------------------------------------------------------------------------

#define ES8311_ADDR 0x18

static I2SClass i2s;
static bool gReady = false;
static uint8_t gVol = 100;  // master loudness in percent (NVS "vol"); 0 mutes everything
static uint8_t gCatVol[VOLCAT_COUNT + 1] = { 100, 100, 100, 100, 100 };  // last = neutral slot for the master test; per-category loudness (NVS vol_pet/vol_ui/vol_game/vol_evt)
static const char *const CAT_KEYS[VOLCAT_COUNT] = { "vol_pet", "vol_ui", "vol_game", "vol_evt" };
static uint8_t gPlayCat = VOLCAT_UI;  // category of the sound the audio task is playing
static QueueHandle_t gQ = nullptr;
static volatile bool gBusy = false;
static uint32_t gLastChirpAt = 0;

enum AudioEventKind : uint8_t { AUDIO_EVENT_SFX = 0, AUDIO_EVENT_CHIRP, AUDIO_EVENT_SFX_TEST, AUDIO_EVENT_SFX_TEST_MASTER };
struct AudioEvent {
  uint8_t kind;
  uint16_t value;
};

// ---- I2C del códec ----
static bool esW(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(ES8311_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}
static uint8_t esR(uint8_t reg) {
  Wire.beginTransmission(ES8311_ADDR);
  Wire.write(reg);
  Wire.endTransmission(false);
  Wire.requestFrom(ES8311_ADDR, 1);
  return Wire.available() ? Wire.read() : 0;
}

// Secuencia de init VERIFICADA EN ESTA PLACA (proyecto PlaneRadar2.0, misma
// Waveshare 1.75). Clave: reloj DERIVADO DEL BCLK (reg01=0xBF, sin MCLK externo)
// y referencia interna que alimenta el DAC (reg44=0x58); sin esos dos el codec
// respondia por I2C pero no salia audio. 16kHz, 16-bit, esclavo I2S.
static bool es8311Init() {
  Wire.beginTransmission(ES8311_ADDR);
  if (Wire.endTransmission() != 0) return false;

  // open()
  esW(0x0D, 0xFA); esW(0x44, 0x08); esW(0x44, 0x08);  // power up + quirk de 1a escritura
  esW(0x01, 0x30); esW(0x02, 0x00); esW(0x03, 0x10); esW(0x16, 0x24);
  esW(0x04, 0x10); esW(0x05, 0x00); esW(0x0B, 0x00); esW(0x0C, 0x00);
  esW(0x10, 0x1F); esW(0x11, 0x7F);
  esW(0x00, 0x80); esW(0x00, 0x80);                   // reset clock, esclavo
  esW(0x01, 0xBF);                                    // clk src = BCLK (sin MCLK externo)
  { uint8_t r = esR(0x06); r &= ~0x20; esW(0x06, r); }  // SCLK no invertido
  esW(0x13, 0x10); esW(0x1B, 0x0A); esW(0x1C, 0x6A);
  esW(0x44, 0x58);                                    // referencia interna -> alimenta el DAC

  // config_sample(): BCLK*8 = DIG_MCLK
  esW(0x02, 0x18); esW(0x05, 0x00); esW(0x03, 0x10); esW(0x04, 0x20);
  { uint8_t r = esR(0x07); r &= 0xC0; esW(0x07, r); }
  esW(0x08, 0xFF);
  { uint8_t r = esR(0x06); r &= 0xE0; r |= 0x03; esW(0x06, r); }  // bclk_div=4

  // formato I2S 16-bit
  esW(0x09, 0x0C); esW(0x0A, 0x0C);

  // start() DAC esclavo
  esW(0x00, 0x80); esW(0x01, 0xBF); esW(0x09, 0x0C); esW(0x0A, 0x0C);
  esW(0x17, 0xBF); esW(0x0E, 0x02); esW(0x12, 0x00); esW(0x14, 0x1A);
  esW(0x0D, 0x01); esW(0x15, 0x40); esW(0x37, 0x08); esW(0x45, 0x00);

  // volumen + unmute
  esW(0x32, 0xBF);                                    // volumen DAC ~0 dB
  { uint8_t r = esR(0x31); r &= 0x9F; esW(0x31, r); }  // unmute
  return true;
}

static int16_t buf[256 * 2];  // estéreo intercalado (L=R)

// Streams zero samples (see SFX_LEAD_IN_MS).
static void playSilence(int ms) {
  memset(buf, 0, sizeof(buf));
  int total = SAMPLE_RATE * ms / 1000;
  while (total > 0) {
    int n = total > 256 ? 256 : total;
    i2s.write((uint8_t *)buf, n * 4);
    total -= n;
  }
}

// Streams one note to the codec (mono sample duplicated to L and R).
static void playTone(const Note &note) {
  int total = sfxNoteSamples(note);
  int done = 0;
  int phase = 0;
  const int16_t maxAmp = (int16_t)volumeCombine(sfxNoteAmp(note), gVol, gCatVol[gPlayCat]);
  int16_t mono[256];
  while (done < total) {
    int n = total - done; if (n > 256) n = 256;
    sfxRenderNote(note, maxAmp, done, n, phase, mono);
    for (int i = 0; i < n; i++) { buf[i * 2] = mono[i]; buf[i * 2 + 1] = mono[i]; }
    i2s.write((uint8_t *)buf, n * 4);
    done += n;
  }
}

static void playSpeciesChirp(uint16_t dex) {
  SpeciesChirpProfile profile{};
  if (!speciesChirpProfile(dex, &profile)) return;
  for (uint8_t i = 0; i < profile.count; i++) {
    const SpeciesChirpNote &src = profile.notes[i];
    uint8_t volume = src.volume;
    if (volume < 90) volume = (uint8_t)(volume + 10);
    Note note = { src.frequency, src.durationMs, src.slide, volume, src.wave, src.vibratoDepth, src.vibratoRate };
    playTone(note);
  }
}

static void audioTask(void *) {
  AudioEvent event;
  for (;;) {
    if (!xQueueReceive(gQ, &event, portMAX_DELAY) || !gReady) continue;
    bool isMasterTest = event.kind == AUDIO_EVENT_SFX_TEST_MASTER && event.value < SFX_COUNT;
    bool isTest = (event.kind == AUDIO_EVENT_SFX_TEST && event.value < SFX_COUNT) || isMasterTest;  // settings test: ignores the category loudness gate
    bool isSfx = (event.kind == AUDIO_EVENT_SFX && event.value < SFX_COUNT) || isTest;
    bool isChirp = event.kind == AUDIO_EVENT_CHIRP && event.value >= 1 && event.value <= DEX_COUNT;
    if (isSfx || isChirp) {
      gBusy = true;
      digitalWrite(PA, HIGH);  // enciende el amplificador
      delay(8);                // deja que arranque
      playSilence(SFX_LEAD_IN_MS);  // clocks run and the amp settles before audible data
      gPlayCat = isMasterTest ? (uint8_t)VOLCAT_COUNT : (isSfx ? SFX_CATEGORY[event.value] : (uint8_t)VOLCAT_PET);
      if (isSfx) {
        const SfxDef &d = SFX[event.value];
        for (uint8_t i = 0; i < d.len; i++) playTone(d.n[i]);
      } else {
        playSpeciesChirp(event.value);
      }
      delay(90);  // deja salir la cola del DMA antes de cortar
      digitalWrite(PA, LOW);                 // apaga el amp entre sonidos (evita siseo)
      gBusy = false;
    }
  }
}

void audioBegin() {
  // I2S primero: arranca el MCLK que necesita el códec para engancharse
  pinMode(PA, OUTPUT);
  digitalWrite(PA, LOW);   // amp apagado; la tarea lo enciende al reproducir

  i2s.setPins(I2S_BCK_IO, I2S_WS_IO, I2S_DO_IO, I2S_DI_IO, I2S_MCK_IO);
  if (!i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT,
                 I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
    Serial.println("I2S begin fallo");
    return;
  }
  if (!es8311Init()) { Serial.println("ES8311 no responde (audio off)"); return; }

  Preferences p;
  p.begin("tamapoke", true);
  gVol = p.getUChar("vol", 100);
  for (uint8_t c = 0; c < VOLCAT_COUNT; c++) {
    gCatVol[c] = p.getUChar(CAT_KEYS[c], 100);
    if (gCatVol[c] > 100) gCatVol[c] = 100;
  }
  p.end();
  if (gVol > 100) gVol = 100;

  gReady = true;
  gQ = xQueueCreate(32, sizeof(AudioEvent));
  xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 1, nullptr, 0);
  sfxPlay(SFX_HATCH);  // jingle de arranque (confirma que suena)
}

void sfxPlay(uint8_t id) {
  if (!gReady || gVol == 0 || !gQ || id >= SFX_COUNT || gCatVol[SFX_CATEGORY[id]] == 0) return;

  AudioEvent event = { AUDIO_EVENT_SFX, id };
  xQueueSend(gQ, &event, pdMS_TO_TICKS(28));
}

void audioSetVolume(uint8_t pct) { gVol = pct > 100 ? 100 : pct; }

uint8_t audioVolume() { return gVol; }

void audioSetCategoryVolume(uint8_t cat, uint8_t pct) {
  if (cat < VOLCAT_COUNT) gCatVol[cat] = pct > 100 ? 100 : pct;
}

uint8_t audioCategoryVolume(uint8_t cat) { return cat < VOLCAT_COUNT ? gCatVol[cat] : 100; }

void sfxPlayTest(uint8_t id, bool masterOnly) {
  if (!gReady || gVol == 0 || !gQ || id >= SFX_COUNT) return;
  if (!masterOnly && gCatVol[SFX_CATEGORY[id]] == 0) return;
  AudioEvent event = { masterOnly ? AUDIO_EVENT_SFX_TEST_MASTER : AUDIO_EVENT_SFX_TEST, id };
  xQueueSend(gQ, &event, 0);
}

void audioSaveVolume() {
  Preferences p;
  p.begin("tamapoke", false);
  p.putUChar("vol", gVol);
  for (uint8_t c = 0; c < VOLCAT_COUNT; c++) p.putUChar(CAT_KEYS[c], gCatVol[c]);
  p.end();
}

bool audioBusy() {
  return gBusy || (gQ && uxQueueMessagesWaiting(gQ) > 0);
}

void speciesChirpPlay(int16_t dex, bool force) {
  if (!gReady || !gQ || gVol == 0 || gCatVol[VOLCAT_PET] == 0 || dex < 1 || dex > DEX_COUNT) return;
  uint32_t now = millis();
  uint32_t cooldown = force ? 220UL : 800UL;
  if (gLastChirpAt && now - gLastChirpAt < cooldown) return;
  gLastChirpAt = now;
  AudioEvent event = { AUDIO_EVENT_CHIRP, (uint16_t)dex };
  xQueueSend(gQ, &event, pdMS_TO_TICKS(28));
}
