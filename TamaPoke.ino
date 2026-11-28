// TamaPoke - tamagotchi pixel art inspirado en la gen 1
// para Waveshare ESP32-S3-Touch-AMOLED-1.75
//
// Librerias (Library Manager o repo de Waveshare):
//   - "GFX Library for Arduino" (moononournation), con soporte CO5300 QSPI
//   - "SensorLib" (Lewis He), driver tactil CST9217
//
// Placa: ESP32S3 Dev Module | Flash 16MB | PSRAM: OPI PSRAM | USB CDC On Boot: Enabled
//
// Los sprites y la tabla de especies se generan con tools/sprites.py (emit).

#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include "Arduino_GFX_Library.h"
#include "TouchDrvCSTXXX.hpp"
#include "pin_config.h"
#include "species.h"
#include "dex.h"
#include "pet.h"
#include "sdmon.h"
#include "pmd_scale.h"
#include "rtcbat.h"
#include "i18n.h"
#include "audio.h"
#include "battle.h"
#include "time_utils.h"
#include "dayphase.h"
#include "idlepick.h"
#include "scene_residents.h"
#include "settings_ui.h"
#include "nav_ui.h"
#include "adventure_ui.h"
#include "games_ui.h"
#include "help_guide.h"
#include "lanes.h"
#include "fishing.h"
#include "tilt.h"
#include "rhythm.h"
#include "imu.h"

// Fork SemVer (see AGENTS.md, Versioning). The settings screen shows FW_VERSION
// only; serial boot and SAVEINFO also show FW_BASE_UPSTREAM.
#define FW_BASE_UPSTREAM "1.36.2"
#if defined(TAMAPOKE_LOCAL_TEST) && defined(TAMAPOKE_GEN3_RELEASE)
#error "TAMAPOKE_LOCAL_TEST and TAMAPOKE_GEN3_RELEASE are mutually exclusive"
#endif
#if DEX_COUNT > 251 && !defined(TAMAPOKE_LOCAL_TEST) && !defined(TAMAPOKE_GEN3_RELEASE)
#error "Gen-3 source requires an explicit local-test or release build profile"
#endif
#ifdef TAMAPOKE_LOCAL_TEST
#define FW_VERSION "1.0.1-local"
#elif defined(TAMAPOKE_GEN3_RELEASE)
#define FW_VERSION "1.0.1"
#else
#define FW_VERSION "1.35.3-soft-step"
#endif

Arduino_DataBus *bus = new Arduino_ESP32QSPI(
  LCD_CS, LCD_SCLK, LCD_SDIO0, LCD_SDIO1, LCD_SDIO2, LCD_SDIO3);
Arduino_CO5300 *panel = new Arduino_CO5300(
  bus, LCD_RESET, 0 /*rotation*/, LCD_WIDTH, LCD_HEIGHT, 6, 0, 0, 0);
// Framebuffer completo en PSRAM: dibujamos todo y hacemos flush() (sin parpadeo)
Arduino_Canvas *gfx = new Arduino_Canvas(LCD_WIDTH, LCD_HEIGHT, panel);

TouchDrvCST92xx touch;
Pet pet;

// sprite animado de la SD para la especie actual (si existe el archivo)
SdMon mon;          // sprite B/N (respaldo y minijuego si no hay PMD)
PmdMon pmd;         // sprite PMD multi-accion (pantalla principal)
PmdMon evoPmd;      // forma anterior, solo durante el parpadeo de evolucion
PmdMon wildPmd;     // rival salvaje en la pantalla de combate
int16_t monFor = -2;
bool monShinyFor = false;

// comportamiento del bicho en pantalla
struct {
  uint8_t mode = 0;     // 0 idle, 1 paseo, 2 gesto one-shot
  uint8_t act = PMD_IDLE;
  uint32_t t0 = 0;      // inicio de la animacion en curso
  uint32_t until = 0;   // fin del estado actual
  float x = 233, targetX = 233;
  float speed = 3;      // px per frame while walking
} beh;
#define PET_GROUND 304  // linea de suelo de la mascota
static_assert(IDLEACT_POSE == PMD_POSE && IDLEACT_HOP == PMD_HOP && IDLEACT_NOD == PMD_NOD &&
              IDLEACT_BREATH == PMD_BREATH && IDLEACT_SIT == PMD_SIT, "idlepick.h ids");

#if SCENE_RESIDENTS
PmdMon resPmd;          // background resident (one species, loaded only while its biome is shown)
static int32_t resKey = -1;  // biome/day-night/pet slot the resident was picked for
static bool resFly = false;
#endif

// mood bubble above the pet (the kind equals the PetVoice value)
static uint8_t emoteKind = VOICE_NONE;
static uint32_t emoteUntil = 0, nextEmoteAt = 0;
void triggerEmote(PetVoice v) {
  if (v == VOICE_NONE) return;
  emoteKind = v;
  emoteUntil = millis() + 2600;
  nextEmoteAt = millis() + 20000 + random(20000);
}
PmdMon galleryPmd;  // sprite grande de la vista detalle de la galeria (PMD/TPK2, legal)

// galeria pokedex
bool galleryOpen = false;
bool galleryDirty = false;
bool galleryFromBox = false;  // the detail view was opened from the Box card: back returns there
int galleryPage = 0;        // 10 paginas de 16
int16_t galleryDetail = 0;  // dex en vista detalle, 0 = rejilla
uint8_t galleryFilter = 0;  // 0 todos, 1 criados, 2 capturados
uint8_t galleryRegion = 0;  // 0 all, 1 Kanto, 2 Johto, 3 Hoenn

bool screenOff = false;       // pulsacion corta del boton PWR
bool cardOpen = false;        // ficha del bicho (deslizar vertical)
bool kbOpen = false;          // teclado para renombrar al bicho
char nameBuf[12] = "";
uint8_t nameLen = 0;
#define CARD_COUNT 7
uint8_t cardPage = 0;         // 0 perfil ... 6 progreso (expedition and steps live in the Adventure hub)
uint8_t boxPage = 0;
uint8_t boxSort = 0;          // 0 dex, 1 tipo, 2 criados primero
bool expeditionTrainChoiceOpen = false;
bool adventureOpen = false;   // Adventure hub (full-screen pager opened from the badge)
bool adventureDirty = true;
uint8_t adventurePage = 0;    // index into the page list of the hub (adventure_ui.h)
uint8_t adventureLastPage = ADV_PAGE_NONE;  // page the hub was left on
uint8_t adventureChip = 0;    // selected trip length chip
bool adventureTripWas = false;  // TRIP page existed at the last sync
bool adventureRevealOn = false;  // chest reveal after a claim (drawn instead of the hub page)
uint32_t adventureRevealT0 = 0;
uint8_t adventureRevealCount = 0, adventureRevealIdx = 0, adventureRevealBiome = 0, adventureRevealSite = 0;
bool adventureRevealPopped = false;  // the pop sound of the current opening has played
AdvRevealEntry adventureRevealEntry[2];
void adventureTick(uint32_t now);  // used by loop() before its definition
uint8_t mainSceneBiome();          // used by residentsTick() before its definition
void drawHelpIcon(uint8_t id, int cx, int cy);  // used by renderHelp() before its definition
bool clockOpen = false;       // pantalla de ajuste de hora (deslizar abajo)
int clockH = 12, clockM = 0;  // hora en edicion
uint8_t clockPage = SETPAGE_TIME;  // settings page shown while clockOpen
uint8_t brightPct = BRIGHT_PCT_DEFAULT;  // user brightness in percent (NVS "bright")
uint8_t sliderDrag = 0;       // 0 none, 1 volume, 2 brightness: slider being dragged
uint32_t sliderDrawAt = 0;    // last throttled redraw while dragging
bool powerSave = false;       // ahorro opcional: off por defecto
bool helpOpen = false;
uint8_t helpPage = 0;
bool uiDirty = true;
bool cardDirty = true;
bool clockDirty = true;
bool helpDirty = true;
bool keyboardDirty = true;
bool gameMenuDirty = true;
bool battleDirty = true;
bool starterDirty = true;

// escena de bano: espuma sobre el bicho y limpieza al reventar
uint32_t bathUntil = 0;
bool bathPending = false;
struct { int16_t x, y; uint8_t r, ph; } bubbles[14];
uint32_t feedMenuUntil = 0;   // selector de comida abierto hasta este millis
uint32_t nextAmbientSoundAt = 0;
uint32_t nextMoodCueAt = 0;       // spacing between spontaneous mood sounds
uint32_t pendingCueAt = 0;        // delayed sound (e.g. purr after feeding)
uint8_t pendingCueSfx = 0xFF;

// minijuego "toques": mantener la pokeball en el aire
bool gameOpen = false;
bool gameMenuOpen = false;
uint8_t gameMode = 0;  // 0 ball, 1 catch, 2 memo, 3 clean, 4 type, 5 lanes, 6 fishing
uint8_t gamePickPage = 0;     // page of the minigame picker (index into GAME_INFO)
LanesState lanes;             // lanes minigame (lanes.h)
FishState fish;               // fishing minigame (fishing.h)
uint32_t gameTickAt = 0;      // last logic tick of lanes / fishing
uint32_t laneFxAt = 0;        // when the last lanes event happened (for the on-screen popup)
uint8_t laneFx = 0;           // LANE_EV_* of that event
TiltState tilt;               // tilt minigame (tilt.h)
TiltCalib tiltCal;            // rest-pose calibration of the tilt game
bool tiltUseImu = false;      // the accelerometer delivered a fresh sample this frame
bool tiltTouchOn = false;     // finger down on the tilt plate (drag fallback when there is no IMU)
int16_t tiltTouchX = 0, tiltTouchY = 0;
uint32_t tiltFxAt = 0;        // last goal / hole event
uint8_t tiltFx = 0;
RhythmState rhythm;           // rhythm minigame (rhythm.h)
uint32_t rhythmStartMs = 0;   // millis() at round start (time 0 of the pattern)
uint32_t gameOverUntil = 0;
float ballX, ballY, ballVX, ballVY, gamePetX;
uint8_t gameScore, gameMisses;
float hitX, hitY;             // ultimo golpe (anillo de impacto)
uint32_t hitTime = 0;
uint32_t ballLastHitAt = 0;
bool gameNewHi = false;
uint8_t gameGain = 0;
uint32_t catchUntil = 0, catchTargetUntil = 0;
int16_t catchX = 0, catchY = 0;
uint8_t catchIcon = 0;
uint8_t memoSeq[14] = { 0 };
uint8_t memoLen = 0, memoShow = 0, memoInput = 0, memoRounds = 0;
uint32_t memoNextAt = 0;
bool memoShowing = false;
int8_t memoActivePad = -1, memoFlashPad = -1, memoHintPad = -1;
bool memoFlashGood = false;
uint32_t memoFlashUntil = 0, memoFailUntil = 0, memoTurnUntil = 0;
int16_t cleanX[4] = { 0 }, cleanY[4] = { 0 };
bool cleanAlive[4] = { false };
uint32_t cleanUntil = 0, cleanSpawnAt = 0;
uint8_t cleanActive = 0;
uint8_t typeEnemy = TYPE_GRASS;
uint8_t typeChoice[3] = { TYPE_FIRE, TYPE_WATER, TYPE_GRASS };
uint8_t typeCorrect = 0;
uint32_t typeUntil = 0;

// saco de entrenamiento (entrena la fuerza)
bool sackOpen = false;
uint32_t sackUntil = 0, sackOverUntil = 0;
uint16_t sackHits = 0;
float sackShake = 0;
uint8_t sackGain = 0;
bool sackNewHi = false;

bool battleOpen = false;
bool battleResolved = false;
int16_t battleDex = 0;
uint8_t battleLevel = 1;
BattleStats battlePlayer = {};
BattleStats battleEnemy = {};
BattleResult battleResult = {};
BattleRuntime battleRun = {};
BattleTurnResult battleTurn = {};
BattleAction battleLastAction = BATTLE_ATTACK;
BattleReward battleReward = {};
char battleMsg[28] = "";
uint32_t battleAttackMenuUntil = 0;
bool battleCatchOffered = false;
bool battleCatchTried = false;
bool battleCatchDone = false;
bool battleCatchSuccess = false;
bool battleRespectCatch = false;
uint8_t battleCatchChance = 0;
bool battleLowHpWarned = false;

#define WILD_COOLDOWN_MS (20UL * 60UL * 1000UL)
#define WILD_PROMPT_MS 20000UL
#define WILD_CHECK_MS 60000UL
uint32_t wildPromptUntil = 0;
uint32_t nextWildEligible = 0;
uint32_t lastWildCheck = 0;
int16_t wildPromptDex = 0;
uint8_t wildPromptLevel = 1;
bool wildPromptShiny = false;
bool battleShiny = false;

#define PET_EVENT_COOLDOWN_MS (15UL * 60UL * 1000UL)
#define PET_EVENT_PROMPT_MS 18000UL
#define PET_EVENT_CHECK_MS 60000UL
uint32_t petEventUntil = 0;
uint32_t nextPetEventEligible = 0;
uint32_t lastPetEventCheck = 0;
uint8_t petEventType = PET_EVENT_BERRY;
uint32_t petEventFeedbackUntil = 0;
char petEventMsg[18] = "";
uint32_t morningUntil = 0;
uint32_t eggWiggleUntil = 0;

int sceneHour();
uint8_t currentDayPhase();
bool mainScreenReadyForShake();
void maybeOfferMorning(uint32_t now);
uint32_t pmdActTotalMs(const PmdAct &a);
void flushStampedFrame();
void drawGameScene();
void startBattleWith(int16_t forcedDex, uint8_t forcedLevel, int8_t forcedShiny = -1);
void startBattle();

// las 9 especies con sprite propio en flash (respaldo sin SD): dex -> indice
int flashIdxForDex(int16_t dex) {
  static const int8_t IDX[10] = { -1, 3, 4, 5, 0, 1, 2, 6, 7, 8 };
  return (dex >= 1 && dex <= 9) ? IDX[dex] : -1;
}

#define CX 233  // centro de la pantalla redonda
#define CY 233
#define PET_CY 202  // centro vertical del sprite

static const uint16_t INK_K = 0x18C4;  // spriteColor('k')

void loadPowerSave() {
  Preferences p;
  p.begin("tamapoke", true);
  powerSave = p.getBool("psave", false);
  brightPct = brightClampPct(p.getUChar("bright", BRIGHT_PCT_DEFAULT));
  p.end();
}

void saveBrightPct() {
  Preferences p;
  p.begin("tamapoke", false);
  p.putUChar("bright", brightPct);
  p.end();
}

void setPowerSave(bool on) {
  powerSave = on;
  Preferences p;
  p.begin("tamapoke", false);
  p.putBool("psave", powerSave);
  p.end();
}

// botones de icono siguiendo el arco inferior de la pantalla redonda
// (los exteriores van mas altos para no salirse del circulo)
struct Btn {
  int16_t cx, cy;
  const char *const *icon;
};
Btn buttons[4] = {
  { 140, 390, SPR_ICON_FOOD },   // comer
  { 202, 404, SPR_ICON_PLAY },   // jugar
  { 264, 404, SPR_ICON_LIGHT },  // luz
  { 326, 390, SPR_ICON_CLEAN },  // bano
};
#define BTN_HALF 26  // boton de 52x52
#define BTN_HIT 36   // radio tactil (un poco mas generoso)

// grietas del huevo (pixeles 'k' sobre el sprite)
static const uint8_t CRACK1[][2] = { {15,8},{16,9},{15,10} };
static const uint8_t CRACK2[][2] = { {11,13},{12,14},{11,15},{20,12},{19,13},{20,14} };
// estrellas del modo noche
static const uint16_t STARS[][2] = { {120,140},{330,120},{370,210},{95,230},{280,90},{160,95} };

bool wasPressed = false;
// eleccion de inicial (primera partida): primero region, despues 3 starters.
static const int16_t STARTER_DEX[3][3] = {
  { 1, 4, 7 },       // Kanto
  { 152, 155, 158 }, // Johto
  { 252, 255, 258 }, // Hoenn
};
static const StrId STARTER_REGION_LABELS[3] = {
  S_RANK_KANTO, S_RANK_JOHTO, S_RANK_HOENN
};
uint8_t starterRegion = 0xFF;  // se elige en cada arranque si el starter sigue pendiente
#define STARTER_ROW_Y 110
#define STARTER_ROW_H 70
#define STARTER_ROW_GAP 8
#define STARTER_BACK_X 177          // back chip on the starter list (drawn 112x32); rows end at y 336
#define STARTER_BACK_Y 362
#define STARTER_BACK_W 112
#define STARTER_BACK_H 32
#define STARTER_BACK_HIT_X 143      // touch area 180 px wide, from y 348 down
#define STARTER_BACK_HIT_Y 348
#define STARTER_BACK_HIT_W 180
// boton-CTA de evolucion (centrado, mitad de pantalla)
#define EVO_BTN_W 256
#define EVO_BTN_H 64
#define EVO_BTN_X (CX - EVO_BTN_W / 2)
#define EVO_BTN_Y 172
// boton-CTA de despedida (mas ancho: lleva el nombre + frase)
#define FAR_BTN_W 408
#define FAR_BTN_H 58
#define FAR_BTN_X (CX - FAR_BTN_W / 2)
#define FAR_BTN_Y 176
// el CST9217 avisa por el pin INT cuando hay datos tactiles; lo usamos para no
// leer el bus I2C mientras el chip esta dormido (esa lectura se colgaba ~1s)
volatile bool gTouchIrq = false;
void IRAM_ATTR touchIsr() { gTouchIrq = true; }
uint32_t lastRender = 0;
uint32_t lastLoopStart = 0;
uint32_t perfRenderLastMs = 0, perfRenderMaxMs = 0;
uint32_t perfLoopLastMs = 0, perfLoopMaxMs = 0;
uint32_t perfRenderCount = 0, perfRenderSkipCount = 0;
// proteccion del AMOLED: atenuado por inactividad
uint32_t lastInteract = 0;
uint8_t dimStage = 0;        // 0 despierto, 1 atenuado (90s), 2 casi apagado (5min)
bool swallowGesture = false; // el toque que despierta no acciona nada
uint32_t ignoreTouchUntil = 0;
uint32_t holdStart = 0;     // pulsacion larga sobre el bicho
uint32_t confirmUntil = 0;  // dialogo "soltar?" activo hasta este millis
uint8_t choiceKind = 0;     // 0 ninguno, 1 evolucion, 2 despedida, 3 objetivo de evolucion
uint32_t choiceUntil = 0;   // se cierra solo a este millis
int16_t tX0, tY0, tXl, tYl; // gesto en curso (inicio y ultima posicion)
uint32_t tStart = 0;
bool holdFired = false;

void markUiDirty() {
  uiDirty = true;
  starterDirty = true;
  cardDirty = true;
  clockDirty = true;
  adventureDirty = true;
  helpDirty = true;
  keyboardDirty = true;
  gameMenuDirty = true;
  battleDirty = true;
  galleryDirty = true;
}

void lockTouchBrief(uint16_t ms = 160) {
  uint32_t until = millis() + ms;
  if (until > ignoreTouchUntil) ignoreTouchUntil = until;
  wasPressed = false;
  swallowGesture = true;
}

const char *screenName() {
  if (pet.awaitingStarter()) return "starter";
  if (galleryOpen) return galleryDetail ? "gallery-detail" : "gallery-grid";
  if (gameOpen) return "game";
  if (sackOpen) return "sack";
  if (battleOpen) return battleResolved ? "battle-result" : "battle";
  if (kbOpen) return "keyboard";
  if (helpOpen) return "help";
  if (clockOpen) return "settings";
  if (adventureOpen) return "adventure";
  if (cardOpen) return "card";
  if (gameMenuOpen) return "game-menu";
  return screenOff ? "screen-off" : "main";
}

bool staticScreenClean() {
  if (pet.awaitingStarter()) return !starterDirty;
  if (galleryOpen && !galleryDetail) return !galleryDirty;
  if (battleOpen && battleResolved) return !battleDirty;
  if (kbOpen) return !keyboardDirty;
  if (helpOpen) return !helpDirty;
  if (clockOpen) return !clockDirty;
  if (adventureOpen) return !adventureDirty && !adventureRevealOn;  // the reveal animates every frame
  if (cardOpen) return !cardDirty;
  if (gameMenuOpen) return !gameMenuDirty;
  return false;
}

void setup() {
  Serial.setRxBufferSize(8192);  // la transferencia a SD llega en bloques de 2 KB
  Serial.begin(115200);
  // CRITICO: sin esto, Serial.print BLOQUEA el juego cuando no hay un
  // monitor serie abierto en el host (el bufer TX del USB CDC se llena
  // y nadie lo vacia) -> con timeout 0 los mensajes se descartan
  Serial.setTxTimeoutMs(0);
  Serial.printf("TamaPoke fw v%s (upstream %s)\n", FW_VERSION, FW_BASE_UPSTREAM);
  Wire.begin(IIC_SDA, IIC_SCL);
  // CST9217 (tactil), AXP2101 (PMU) y PCF85063 (RTC) comparten este bus I2C.
  // Red de seguridad para PMU/RTC (SensorLib NO respeta este timeout en el
  // tactil; el cuelgue del tactil dormido se resuelve gateando por INT, ver
  // handleTouch).
  Wire.setTimeOut(50);

  // CRITICO: encender la alimentacion del panel (BLDO1=OLED VDD 3.3V) ANTES de
  // inicializar el display. Si el PMU se reseteo (drenaje total), este rail
  // queda OFF y la pantalla se ve negra aunque el resto de la placa funcione.
  pmuEnablePanel();

  // QSPI a 80MHz (por defecto 40): el flush del framebuffer es el cuello de
  // botella del fps (~56ms a 40MHz). Si el panel mostrara basura, bajar a 40M.
  if (!gfx->begin(80000000)) Serial.println("gfx->begin() fallo");
  panel->setBrightness(180);

  touch.setPins(TP_RESET, TP_INT);
  bool touchOk = false;
  for (int i = 0; i < 3 && !touchOk; i++) {  // a veces falla al primer intento
    touchOk = touch.begin(Wire, 0x5A, IIC_SDA, IIC_SCL);
    if (!touchOk) delay(150);
  }
  if (!touchOk) Serial.println("CST9217 no detectado");
  // begin() deja el chip en modo comando (lee la identidad y no sale);
  // hace falta un reset por hardware para que vuelva a reportar toques
  touch.reset();
  touch.setMaxCoordinates(LCD_WIDTH, LCD_HEIGHT);
  touch.setMirrorXY(true, true);  // el panel esta montado girado 180 grados
  // INT activo-bajo: salta cuando hay datos. Gatea las lecturas I2C (ver loop)
  pinMode(TP_INT, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(TP_INT), touchIsr, FALLING);

  pet.begin();  // may clear the NVS namespace on a save format mismatch, so settings load after it
  loadLang();   // saved language (English by default)
  Serial.printf("SAVE %s spec=%d lv=%u wins=%u losses=%u streak=%u\n",
                pet.saveLoadedFromNvs ? "loaded" : "created",
                pet.speciesId, pet.level(), pet.battleWins, pet.battleLosses, pet.battleStreak);
  sdBegin();
  thumbs.load();

  // reloj real: aplica el tiempo que estuvo apagado
  rtcBegin();
  batBegin();
  pwrSetup();
  uint32_t e = rtcEpoch();
  if (e == 0) {
    rtcSetEpoch(1767225600UL);  // RTC virgen: semilla (la hora absoluta da igual,
    e = rtcEpoch();             // solo importan las diferencias)
    Serial.println("RTC sin hora: sembrado, sin progresion offline esta vez");
  }
  pet.syncClock(e);
  loadPowerSave();
  imuBegin();

  audioBegin();  // ES8311 + I2S + amplificador (suena un jingle de arranque)

  lastInteract = millis();
}

// carga/descarga el sprite de SD cuando cambia la especie
void ensureMon() {
  if (pet.speciesId == monFor && monShinyFor == pet.shiny && !sdDirty) return;
  sdDirty = false;
#if SCENE_RESIDENTS
  resKey = -1;  // new files may have arrived: re-pick the resident
#endif
  monFor = pet.speciesId;
  monShinyFor = pet.shiny;
  mon.unload();
  pmd.unload();
  beh.x = beh.targetX = 233;
  beh.mode = 0;
  beh.until = 0;
  if (pet.speciesId >= 1 && pet.speciesId <= DEX_COUNT) {
    pmd.load(pet.speciesId, pet.shiny);          // principal: PMD
    if (!pmd.loaded) mon.load(pet.speciesId, pet.shiny);  // respaldo: B/N
  }
}

bool mainScreenReadyForAmbientSound() {
  if (screenOff || dimStage > 0) return false;
  if (pet.awaitingStarter() || pet.isEgg() || pet.sleeping || pet.ceremony) return false;
  if (battleOpen || gameOpen || gameMenuOpen || sackOpen || cardOpen || galleryOpen || kbOpen || clockOpen || helpOpen || adventureOpen) return false;
  if (feedMenuUntil || confirmUntil || choiceKind || bathUntil || wildPromptUntil || petEventUntil) return false;
  if (pet.evolving() || pet.wantEvolveButton() || pet.canRunawayNow() || pet.wantFarewellButton()) return false;
  return true;
}

uint8_t voiceSfx(PetVoice v) {
  switch (v) {
    case VOICE_HAPPY: return SFX_PET_HAPPY;
    case VOICE_HUNGRY: return SFX_PET_HUNGRY;
    case VOICE_SLEEPY: return SFX_PET_YAWN;
    case VOICE_SAD: return SFX_PET_SAD;
    default: return 0xFF;
  }
}

void scheduleMoodCue(uint8_t sfx, uint32_t delayMs) {
  if (pendingCueSfx != 0xFF) return;
  pendingCueSfx = sfx;
  pendingCueAt = millis() + delayMs;
}

void maybePlayAmbientSound(uint32_t now) {
  if (pendingCueSfx != 0xFF && !deadlineActive(now, pendingCueAt)) {
    if (mainScreenReadyForAmbientSound()) sfxPlay(pendingCueSfx);
    pendingCueSfx = 0xFF;
  }
  if (!mainScreenReadyForAmbientSound()) {
    nextAmbientSoundAt = now + 9000;
    return;
  }
  if (nextAmbientSoundAt == 0) nextAmbientSoundAt = now + 8000 + random(8000);
  if (deadlineActive(now, nextAmbientSoundAt)) return;
  nextAmbientSoundAt = now + 8000 + random(8000);
  if (nextMoodCueAt == 0) nextMoodCueAt = now + 20000;
  uint8_t cue = voiceSfx(pet.voiceCue());
  if (cue != 0xFF && !deadlineActive(now, nextMoodCueAt)) {
    sfxPlay(cue);
    triggerEmote(pet.voiceCue());
    nextMoodCueAt = now + 40000 + random(30000);
    return;
  }
  uint8_t r = (uint8_t)random(3);
  sfxPlay(r == 0 ? SFX_HEART : (r == 1 ? SFX_EVENT_SPARKLE : SFX_MENU));
}

uint16_t renderIntervalMs() {
  if (screenOff) return 5000;
  if (battleOpen) return battleResolved ? 320 : 190;
  if (gameOpen) return (gameMode == 5 || gameMode == 7 || gameMode == 8) ? 85 : 115;
  if (sackOpen) return 115;
  if (sliderDrag) return 70;
  if (adventureOpen && adventureRevealOn) return 60;
  if (galleryOpen || cardOpen || kbOpen || clockOpen || helpOpen || gameMenuOpen || adventureOpen) return powerSave ? 650 : 320;
  if (!powerSave) return 100;
  if (dimStage >= 2) return 650;
  if (dimStage >= 1) return 350;
  return 180;
}

bool lightSleepAllowed(uint32_t now) {
  if (!powerSave || usbPresent() || audioBusy() || Serial.available()) return false;
  if (!screenOff && dimStage == 0) return false;
  if (!screenOff && now - lastInteract < 1500UL) return false;
  if (wasPressed || gTouchIrq || deadlineActive(now, ignoreTouchUntil)) return false;
  if (gameOpen || sackOpen || battleOpen || bathUntil) return false;
  if (pet.awaitingStarter() || feedMenuUntil || confirmUntil || choiceKind || wildPromptUntil || petEventUntil) return false;
  if (pet.evolving() || pet.ceremony || pet.eating() || pet.showHeart()) return false;
  if (galleryOpen || cardOpen || kbOpen || clockOpen || helpOpen || gameMenuOpen || adventureOpen) return false;
  return true;
}

uint16_t lightSleepMs(uint32_t now) {
  if (!lightSleepAllowed(now)) return 0;
  uint16_t maxMs = screenOff ? 750 : (dimStage >= 2 ? 300 : 180);
  // Die Software-Schritterkennung braucht auch bei dunklem Display regelmaessige
  // Rohwerte. Kurze Light-Sleep-Intervalle erhalten sie ohne Dauer-Rendering.
  if (imuOk() && maxMs > 70) maxMs = 70;
  uint16_t ri = renderIntervalMs();
  uint32_t sinceRender = now - lastRender;
  if (sinceRender < ri) {
    uint32_t untilRender = ri - sinceRender;
    if (untilRender < maxMs) maxMs = untilRender;
  }
  if (maxMs < 40) return 0;
  return maxMs;
}

void maybeLightSleep(uint32_t now) {
  uint16_t ms = lightSleepMs(now);
  if (!ms) return;

  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  esp_sleep_enable_timer_wakeup((uint64_t)ms * 1000ULL);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)TP_INT, 0);
  esp_light_sleep_start();

  if (digitalRead(TP_INT) == LOW || esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
    gTouchIrq = true;
  }
}

void loop() {
  uint32_t now = millis();
  uint32_t loopStart = now;
  bool petChanged = pet.update(now);
  if (petChanged && cardOpen) cardDirty = true;
  if (petChanged && adventureOpen) adventureDirty = true;

  // avisa con un sonido cuando el bicho pasa a estar listo para evolucionar
  // (incluye el caso de cumplir al despertar). canEvolveNow es false durmiendo.
  static bool wasEvoReady = false;
  bool evoReady = pet.wantEvolveButton();
  if (evoReady && !wasEvoReady) sfxPlay(SFX_MEDAL);
  wasEvoReady = evoReady;
  // aviso sombrio cuando el bicho esta a punto de escaparse por abandono
  static bool wasRunReady = false;
  bool runReady = pet.canRunawayNow();
  if (runReady && !wasRunReady) sfxPlay(SFX_DENY);
  wasRunReady = runReady;
  // yawn when falling asleep (main screen only, not in menus/games)
  static bool wasSleeping = pet.sleeping;
  if (pet.sleeping && !wasSleeping && !pet.isEgg() && !screenOff &&
      !battleOpen && !gameOpen && !gameMenuOpen && !kbOpen && !clockOpen && !adventureOpen)
    sfxPlay(SFX_PET_YAWN);
  wasSleeping = pet.sleeping;

  handleTouch();
  handleSerial();
  ensureMon();
#if SCENE_RESIDENTS
  residentsTick();
#endif
  setPowerCacheInterval(powerSave ? 10000UL : 2000UL);
  pet.ensureDailyGoals();
  maybeOfferWildEncounter(now);
  maybeOfferPetEvent(now);
  maybeOfferMorning(now);
  maybePlayAmbientSound(now);

  uint16_t imuMs = screenOff ? 70 : (dimStage ? 60 : 40);
  if (gameOpen && gameMode == 7) imuMs = 25;  // tilt minigame: freshest accelerometer samples
  imuPoll(now, imuMs);
  uint32_t stepsBefore = pet.stepsToday;
  uint32_t stepDayBefore = pet.stepDay;
  uint16_t walked = imuTakeSteps();
  // Die Erkennung filtert bereits Einzelstoesse und verlangt Geh-Rhythmus.
  // Deshalb auch direkt nach dem Abziehen von USB zaehlen: Der gecachte
  // VBUS-Status kann sonst bis zu zehn Sekunden echte Schritte verwerfen.
  if (walked) {
    pet.applyWalk(walked, rtcEpoch());
    if (adventureOpen) adventureDirty = true;
  }
  if (adventureOpen && (pet.stepsToday != stepsBefore || pet.stepDay != stepDayBefore)) adventureDirty = true;
  if (imuShakeEdge() && !screenOff) {
    if (pet.isEgg()) {
      eggWiggleUntil = now + 450;
      sfxPlay(SFX_TAP);
    } else if (mainScreenReadyForShake()) {
      lastInteract = now;
      if (pmd.has(PMD_POSE)) {
        beh.mode = 2;
        beh.act = PMD_POSE;
        beh.t0 = now;
        beh.until = now + pmdActTotalMs(pmd.acts[PMD_POSE]);
      }
      if (pet.applyShake()) {
        speciesChirpPlay(pet.speciesId, true);
        snprintf(petEventMsg, sizeof(petEventMsg), "%s", T(S_HAPPY_FB));
        petEventFeedbackUntil = now + 1600;
      } else {
        sfxPlay(SFX_TAP);
      }
    }
  }

  // pulsacion corta del PWR: pantalla on/off
  static uint32_t lastPwr = 0;
  if (now - lastPwr > 250) {
    lastPwr = now;
    if (pwrShortPressed()) {
      bool wasOff = screenOff;
      screenOff = !screenOff;
      if (!screenOff) {
        lastInteract = now;
        if (wasOff) {
          ignoreTouchUntil = now + 900;
          swallowGesture = true;
          wasPressed = false;
        }
      }
    }
  }

  updateBrightness(now);

  // vuelca el autoguardado periodico SOLO con la pantalla atenuada/apagada o
  // durmiendo: la escritura a NVS congela ~1s ambos cores (caché de flash off),
  // y aqui no hay animacion que se corte ni dedo esperando respuesta. Con 90s
  // de inactividad la pantalla ya atenua, asi que se vuelca enseguida; el uso
  // activo persiste igual por los guardados de cada accion (comer/jugar/...).
  if (pet.savePending() && (screenOff || dimStage >= 1 || pet.sleeping)) {
    pet.flushSave();
  }

  // anota la hora real cada 30 s (se persiste en cada save del juego)
  static uint32_t lastClock = 0;
  uint32_t clockPollMs = powerSave ? 60000UL : 30000UL;
  if (now - lastClock > clockPollMs) {
    lastClock = now;
    uint32_t e = rtcEpoch();
    if (e) pet.lastSeenEpoch = e;
  }

  static bool expeditionWasActive = false;
  bool expeditionActiveNow = pet.expeditionActive(pet.lastSeenEpoch);
  if (expeditionWasActive && !expeditionActiveNow && pet.expeditionEndEpoch) {
    sfxPlay(SFX_EXPEDITION_FOUND);
    adventureDirty = true;
  }
  expeditionWasActive = expeditionActiveNow;
  adventureTick(now);

  // latido de salud cada 5 min (para el soak test; se descarta si no hay monitor)
  static uint32_t lastHealth = 0;
  uint32_t healthMs = powerSave ? 600000UL : 300000UL;
  if (now - lastHealth > healthMs) {
    lastHealth = now;
    Serial.printf("HEALTH up=%lus heap=%u min=%u rMax=%lums lMax=%lums screen=%s\n",
                  (unsigned long)(now / 1000), ESP.getFreeHeap(), ESP.getMinFreeHeap(),
                  (unsigned long)perfRenderMaxMs, (unsigned long)perfLoopMaxMs, screenName());
    perfRenderMaxMs = 0;
    perfLoopMaxMs = 0;
  }

  // Juego/combate usan intervalos conservadores para que el redibujado no pise
  // el envio DMA del frame anterior; las pantallas estaticas se saltan si no
  // estan "dirty".
  if (now - lastRender >= renderIntervalMs()) {
    lastRender = now;
    uint32_t rt0 = millis();
    render();
    perfRenderLastMs = millis() - rt0;
    if (perfRenderLastMs > perfRenderMaxMs) perfRenderMaxMs = perfRenderLastMs;
    perfRenderCount++;
  }

  maybeLightSleep(millis());
  perfLoopLastMs = millis() - loopStart;
  if (perfLoopLastMs > perfLoopMaxMs) perfLoopMaxMs = perfLoopLastMs;
  lastLoopStart = loopStart;
}

// brillo segun sueno + inactividad (proteccion del AMOLED)
void updateBrightness(uint32_t now) {
  // los eventos visibles despiertan la pantalla solos
  if (pet.evolving() || pet.ceremony || pet.eating() || pet.showHeart()) {
    lastInteract = now;
  }
  uint32_t idle = now - lastInteract;
  dimStage = (idle > 300000) ? 2 : (idle > 90000) ? 1 : 0;
  uint8_t target = brightTarget(brightPct, usbPresent(), pet.sleeping, dimStage, screenOff);
  static uint8_t current = 255;
  if (target != current) {
    current = target;
    panel->setBrightness(target);
  }
}

// ---------- consola serie (provision de SD + depuracion) ----------

void handleSerial() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  if (line.length() == 0) return;
  if (sdSerialCommand(line)) return;

  // Browser save backup protocol: SAVEGET -> "SAVE <bytes>" + hex data + DONE;
  // SAVEPUT <bytes> -> OK + raw data -> DONE and reboot. The Pet checksum
  // rejects altered or incomplete snapshots before NVS is changed.
  if (line == "SAVEGET") {
    uint8_t backup[Pet::BACKUP_MAX_BYTES];
    size_t size = pet.exportBackup(backup, sizeof(backup));
    if (!size) { Serial.println("ERR"); return; }
    // Normal game logs must never block when no terminal is open, hence setup
    // uses a zero TX timeout. A backup is requested by a connected browser,
    // so temporarily wait for its complete (hex) response instead of dropping it.
    Serial.setTxTimeoutMs(1500);
    Serial.printf("SAVE %u\n", (unsigned)size);
    Serial.print("SAVEHEX ");
    static const char HEX_CHARS[] = "0123456789ABCDEF";
    for (size_t i = 0; i < size; ++i) { Serial.print(HEX_CHARS[backup[i] >> 4]); Serial.print(HEX_CHARS[backup[i] & 15]); }
    Serial.println();
    Serial.println("DONE");
    Serial.flush();
    Serial.setTxTimeoutMs(0);
    return;
  }
  if (line.startsWith("SAVEPUT ")) {
    uint32_t size = (uint32_t)line.substring(8).toInt();
    if (size == 0 || size > Pet::BACKUP_MAX_BYTES) { Serial.println("ERR"); return; }
    uint8_t backup[Pet::BACKUP_MAX_BYTES];
    Serial.println("OK");
    Serial.setTimeout(6000);
    size_t got = Serial.readBytes(backup, size);
    Serial.setTimeout(1000);
    if (got != size || !pet.importBackup(backup, size)) { Serial.println("ERR"); return; }
    Serial.println("DONE");
    delay(150);
    ESP.restart();
    return;
  }

  if (line == "PERF") {
    Serial.printf("screen=%s render=%lums max=%lums count=%lu skip=%lu loop=%lums loopMax=%lums interval=%u dirty ui=%d card=%d clock=%d help=%d kb=%d menu=%d battle=%d gallery=%d\n",
                  screenName(),
                  (unsigned long)perfRenderLastMs, (unsigned long)perfRenderMaxMs,
                  (unsigned long)perfRenderCount, (unsigned long)perfRenderSkipCount,
                  (unsigned long)perfLoopLastMs, (unsigned long)perfLoopMaxMs,
                  renderIntervalMs(), uiDirty, cardDirty, clockDirty, helpDirty,
                  keyboardDirty, gameMenuDirty, battleDirty, galleryDirty);
    perfRenderMaxMs = 0;
    perfLoopMaxMs = 0;
    Serial.println("DONE");
  } else if (line == "HATCH") {
    pet.eggTap(); pet.eggTap(); pet.eggTap();
    Serial.println("DONE");
  } else if (line.startsWith("SPEC ")) {
    int n = line.substring(5).toInt();
    if (n >= 1 && n <= DEX_COUNT) {
      pet.prevSpeciesId = pet.speciesId;
      pet.speciesId = n;
      Serial.printf("especie #%d %s\n", n, DEX_TBL[n].name);
    }
    Serial.println("DONE");
  } else if (line.startsWith("LVL ")) {
    pet.ageMinutes = (uint32_t)line.substring(4).toInt() * MINUTES_PER_LEVEL;
    Serial.println("DONE");
  } else if (line.startsWith("TIME ")) {
    uint32_t e = (uint32_t)line.substring(5).toInt();
    rtcSetEpoch(e);
    pet.setClock(e);
    Serial.printf("rtc=%u\n", rtcEpoch());
    Serial.println("DONE");
  } else if (line.startsWith("RTCSET ")) {  // solo RTC (simular apagados en pruebas)
    rtcSetEpoch((uint32_t)line.substring(7).toInt());
    Serial.printf("rtc=%u\n", rtcEpoch());
    Serial.println("DONE");
  } else if (line == "TIME") {
    Serial.printf("rtc=%u\n", rtcEpoch());
    Serial.println("DONE");
  } else if (line == "GAL") {
    galleryOpen = !galleryOpen;
    galleryFromBox = false;
    galleryDetail = 0;
    galleryDirty = true;
    if (!galleryOpen) galleryPmd.unload();
    Serial.println("DONE");
  } else if (line == "EGGS") {
    // simula 20 tiradas de huevo (no cambia el estado del juego)
    for (int i = 0; i < 20; i++) {
      int16_t d = pet.pickEggSpecies();
      Serial.printf("%d:%s(r%u) ", d, DEX_TBL[d].name, DEX_TBL[d].rarity);
    }
    Serial.println();
    Serial.println("DONE");
  } else if (line == "SHINY") {  // alterna shiny del actual (pruebas)
    pet.shiny = !pet.shiny;
    Serial.printf("shiny=%d\n", pet.shiny);
    Serial.println("DONE");
  } else if (line.startsWith("NICK ")) {
    pet.rename(line.substring(5).c_str());
    Serial.printf("nick=%s\n", pet.nick);
    Serial.println("DONE");
  } else if (line == "CAREDAY") {  // simula un dia nuevo cuidado (pruebas)
    pet.setClock(pet.lastSeenEpoch + 86400);
    pet.caress();
    Serial.printf("streak=%u bond=%u medals=0x%X\n", pet.streak, pet.bond, pet.medals);
    Serial.println("DONE");
  } else if (line == "BYE") {
    pet.startFarewell();
    Serial.println("DONE");
  } else if (line == "RUN") {
    pet.startRunaway();
    Serial.println("DONE");
  } else if (line == "BEEP") {
    sfxPlay(SFX_HATCH);  // prueba de audio
    Serial.println("DONE");
  } else if (line == "ABANDON") {
    pet.dbgRunawayReady();  // fuerza el estado "lista para escaparse" (test del boton)
    Serial.println("DONE");
  } else if (line == "WIPE") {
    pet.factoryReset();     // borra NVS y reinicia -> partida nueva (eleccion de inicial)
    Serial.println("DONE");
    delay(100);
    ESP.restart();
  } else if (line == "REG") {
    Serial.printf("pokedex %u/%u:", pet.registeredCount(), DEX_COUNT);
    for (int i = 1; i <= DEX_COUNT; i++)
      if (pet.isRegistered(i)) Serial.printf(" %d", i);
    Serial.println();
    Serial.println("DONE");
#ifdef TAMAPOKE_LOCAL_TEST
  } else if (line.startsWith("TILT ")) {  // fake the accelerometer: TILT <ax> <ay> in g, TILT off
    if (line.substring(5) == "off") {
      imuClearInjectedAccel();
    } else {
      int sp = line.indexOf(' ', 5);
      imuInjectAccel(line.substring(5).toFloat(), sp > 0 ? line.substring(sp + 1).toFloat() : 0.0f);
    }
    Serial.println("DONE");
  } else if (line.startsWith("TESTMON ")) {
    int split = line.indexOf(' ', 8);
    int n = line.substring(8, split < 0 ? line.length() : split).toInt();
    int shinyFlag = split < 0 ? 0 : line.substring(split + 1).toInt();
    if (n >= 1 && n <= DEX_COUNT) {
      pet.prevSpeciesId = pet.speciesId;
      pet.speciesId = n;
      pet.shiny = shinyFlag != 0;
      pet.sleeping = false;
      pet.ceremony = CER_NONE;
      markUiDirty();
      Serial.printf("testmon #%d %s shiny=%d\n", n, DEX_TBL[n].name, pet.shiny);
    }
    Serial.println("DONE");
  } else if (line.startsWith("TESTEVO ")) {
    int split = line.indexOf(' ', 8);
    int source = line.substring(8, split < 0 ? line.length() : split).toInt();
    int target = split < 0 ? 0 : line.substring(split + 1).toInt();
    if (source >= 1 && source <= DEX_COUNT) {
      pet.speciesId = source;
      pet.prevSpeciesId = -1;
      pet.sleeping = false;
      pet.ceremony = CER_NONE;
      pet.resetEvolutionDeferral();
      pet.careMistakes = 0;
      uint8_t requiredLevel = pet.evolutionRequiredLevelFor(target);
      pet.ageMinutes = (uint32_t)(requiredLevel > 0 ? requiredLevel - 1 : 0) * MINUTES_PER_LEVEL;
      pet.fullness = pet.joy = pet.energy = pet.hygiene = 80;
      pet.bond = 60;
      pet.trAtk = pet.trDef = pet.trSpe = 0;
      uint32_t testEpoch = 1767225600UL + 12UL * 3600UL;
      if (target == 197) testEpoch += 9UL * 3600UL;
      pet.setClock(testEpoch);
      if (source == 236) {
        if (target == 106) pet.trAtk = 80;
        else if (target == 107) pet.trDef = 80;
        else pet.trAtk = pet.trDef = 40;
      }
      markUiDirty();
      Serial.printf("testevo #%d -> #%d level=%u bond=%u\n", source, target,
                    pet.level(), pet.bond);
    }
    Serial.println("DONE");
  } else if (line == "CAUGHT") {
    Serial.printf("caught %u/%u:", pet.caughtCount(), DEX_COUNT);
    for (int i = 1; i <= DEX_COUNT; i++)
      if (pet.isCaught(i)) Serial.printf(" %d", i);
    Serial.println();
    Serial.println("DONE");
  } else if (line.startsWith("CAUGHT ")) {
    int n = line.substring(7).toInt();
    if (n < 1 || n > DEX_COUNT) n = pet.speciesId;
    if (n >= 1 && n <= DEX_COUNT) {
      pet.registerCaught((int16_t)n);
      Serial.printf("caught #%d %s\n", n, DEX_TBL[n].name);
    }
    Serial.println("DONE");
  } else if (line.startsWith("BATTLE ")) {
    int split = line.indexOf(' ', 7);
    int n = line.substring(7, split < 0 ? line.length() : split).toInt();
    int8_t shinyOverride = -1;
    if (split >= 0) shinyOverride = line.substring(split + 1).toInt() ? 1 : 0;
    startBattleWith((int16_t)n, pet.level(), shinyOverride);
    Serial.printf("battle #%d %s shiny=%d caught=%d\n", battleDex,
                  (battleDex >= 1 && battleDex <= DEX_COUNT) ? DEX_TBL[battleDex].name : "?",
                  battleShiny, pet.isCaught(battleDex));
    Serial.println("DONE");
  } else if (line == "BATTLE") {
    startBattle();
    Serial.printf("battle #%d %s caught=%d\n", battleDex,
                  (battleDex >= 1 && battleDex <= DEX_COUNT) ? DEX_TBL[battleDex].name : "?",
                  pet.isCaught(battleDex));
    Serial.println("DONE");
#endif
  } else if (line == "SAVEINFO") {
    Serial.printf("fw=%s upstream=%s save=%s createdBoot=%d spec=%d level=%u egg=%d starter=%d age=%lu\n",
                  FW_VERSION, FW_BASE_UPSTREAM, pet.saveLoadedFromNvs ? "loaded" : "created",
                  pet.saveCreatedThisBoot, pet.speciesId, pet.level(), pet.isEgg(),
                  pet.awaitingStarter(), (unsigned long)pet.ageMinutes);
    Serial.printf("battle wins=%u losses=%u streak=%u best=%u nick=%s\n",
                  pet.battleWins, pet.battleLosses, pet.battleStreak,
                  pet.bestBattleStreak, pet.nick);
    Serial.printf("records ball=%u catch=%u memo=%u sack=%u\n",
                  pet.gameHi, pet.catchHi, pet.memoHi, pet.strHi);
    Serial.println("DONE");
  } else if (line == "HEALTH") {
    Serial.printf("up=%lus heap=%u min=%u sd=%d mon=%d\n",
                  (unsigned long)(millis() / 1000), ESP.getFreeHeap(),
                  ESP.getMinFreeHeap(), sdReady, pmd.loaded || mon.loaded);
    Serial.println("DONE");
  } else if (line == "STATS") {
    Serial.printf("spec=%d nv=%u com=%u fel=%u ene=%u lim=%u desc=%u sd=%d mon=%d bat=%d usb=%d rtc=%u\n",
                  pet.speciesId, pet.level(), pet.fullness, pet.joy, pet.energy,
                  pet.hygiene, pet.careMistakes, sdReady, mon.loaded,
                  batPercent(), usbPresent(), rtcEpoch());
    Serial.printf("peso=%u fue=%u def=%u vel=%u genes=%u/%u/%u tr=%u/%u/%u baya=%d\n",
                  pet.weight, pet.atkStat(), pet.defStat(), pet.speStat(),
                  pet.geneAtk, pet.geneDef, pet.geneSpe,
                  pet.trAtk, pet.trDef, pet.trSpe, pet.berryKnown);
    Serial.printf("shiny=%d streak=%u/%u bond=%u medals=0x%X(%u) nick=%s\n",
                  pet.shiny, pet.streak, pet.bestStreak, pet.bond, pet.medals,
                  pet.totalMedals, pet.nick);
    Serial.printf("steps=%lu/%lu trail=%u shinyLuck=%u/4096 catchBonus=%u\n",
                  (unsigned long)pet.stepsToday, (unsigned long)pet.stepsTotal,
                  pet.stepTrailRank(), pet.stepShinyChancePer4096(), pet.stepCatchBonus());
    Serial.println("DONE");
  } else if (line == "IMU") {
    Serial.printf("imu=%d addr=0x%02X mag=%.2f gyro=%.0f rawPed=%lu softPed=%lu phase=%u hour=%d\n",
                  imuOk(), imuAddr(), imuLastMagG(), imuLastGyroDps(),
                  (unsigned long)imuPedometer(), (unsigned long)imuSoftwarePedometer(),
                  currentDayPhase(), sceneHour());
    Serial.println("DONE");
  } else if (line == "SHAKE") {
    bool okShake = pet.applyShake();
    Serial.printf("shake=%d joy=%u\n", okShake, pet.joy);
    Serial.println("DONE");
  } else if (line.startsWith("WALK ")) {
    uint16_t n = (uint16_t)line.substring(5).toInt();
    uint8_t gained = pet.applyWalk(n, rtcEpoch());
    Serial.printf("walk=%u today=%lu total=%lu joy=%u bond=%u\n", gained,
                  (unsigned long)pet.stepsToday, (unsigned long)pet.stepsTotal,
                  pet.joy, pet.bond);
    Serial.println("DONE");
  } else if (line == "STEPS") {
    Serial.printf("steps today=%lu total=%lu rank=%u shiny=%u/4096 catch+%u usb=%d imu=%d raw=%lu soft=%lu\n",
                  (unsigned long)pet.stepsToday, (unsigned long)pet.stepsTotal,
                  pet.stepTrailRank(), pet.stepShinyChancePer4096(), pet.stepCatchBonus(),
                  usbPresent(), imuOk(), (unsigned long)imuPedometer(),
                  (unsigned long)imuSoftwarePedometer());
    Serial.println("DONE");
  }
}

// ---------- entrada tactil ----------

bool inPetZone(int16_t x, int16_t y) {
  return x > 110 && x < 356 && y > 95 && y < 310;
}

bool inProfilePetPortrait(int16_t x, int16_t y) {
  int dx = x - CX, dy = y - 206;
  return dx * dx + dy * dy <= 76 * 76;
}

// el toque se resuelve al LEVANTAR el dedo para distinguir tap de deslizar
void handleTouch() {
  static uint32_t lastPoll = 0;
  uint32_t now = millis();
  if (deadlineActive(now, ignoreTouchUntil)) {
    gTouchIrq = false;
    wasPressed = false;
    return;
  }
  if (now - lastPoll < (powerSave && screenOff ? 80UL : 20UL)) return;  // 50 Hz activo; menos si pantalla apagada
  lastPoll = millis();
  // solo tocamos el bus si el chip aviso por INT o si el dedo sigue abajo (hay
  // que detectar el levantamiento). Leer el CST9217 dormido se colgaba ~1s y
  // congelaba el loop entero; SensorLib no respeta el timeout de Wire.
  if (!gTouchIrq && !wasPressed) return;
  gTouchIrq = false;
  int16_t x, y;
  bool pressed = touch.getPoint(&x, &y, 1) > 0;

  // Pantalla apagada por PWR: no despertar por cualquier roce accidental.
  // PWR corto sigue despertando al instante; touch requiere mantener pulsado.
  if (screenOff) {
    if (pressed && !wasPressed) {
      tX0 = tXl = x;
      tY0 = tYl = y;
      tStart = now;
      holdFired = false;
      wasPressed = true;
    } else if (pressed) {
      tXl = x;
      tYl = y;
      if (!holdFired && now - tStart >= 700UL &&
          abs(tXl - tX0) < 42 && abs(tYl - tY0) < 42) {
        screenOff = false;
        dimStage = 0;
        lastInteract = now;
        holdFired = true;
        swallowGesture = true;
        markUiDirty();
        lockTouchBrief(320);
        sfxPlay(SFX_TAP);
      }
    } else {
      wasPressed = false;
      holdFired = false;
    }
    return;
  }

  // saco de entrenamiento: cada toque cuenta al instante (aporrear rapido)
  if (sackOpen) {
    if (pressed && !wasPressed) {
      lastInteract = millis();
      if (gameCloseHit(y)) sackOpen = false;  // tap the top strip (chip) = leave
      else if (sackOverUntil) {  // result screen: a tap ends it after the short protection
        if (gameResultSkippable(millis(), sackOverUntil, SACK_RESULT_MS, GAME_RESULT_PROTECT_MS)) sackOverUntil = millis();
      } else sackTap();
    }
    wasPressed = pressed;
    return;
  }

  if (clockOpen && settingsSliderTouch(pressed, x, y)) {
    wasPressed = pressed;
    return;
  }

  if (pressed && !wasPressed) {  // empieza el gesto
    tX0 = tXl = x;
    tY0 = tYl = y;
    tStart = millis();
    holdFired = false;
    swallowGesture = (dimStage > 0) || screenOff;  // si estaba a oscuras, solo despierta
    screenOff = false;
    lastInteract = millis();
    if (!swallowGesture && gameOpen && gameMode == 0) {
      gameTap(x, y);         // ball: cuenta al tocar, no al soltar
      swallowGesture = true; // evita doble tap al levantar el dedo
    } else if (!swallowGesture && gameOpen && gameMode == 1) {
      gameTap(x, y);         // catch (reflex): counts on touch, not release; gameTap handles result skipping
      swallowGesture = true; // evita doble tap al levantar el dedo
    } else if (!swallowGesture && gameOpen && (gameMode == 6 || gameMode == 8)) {
      gameTap(x, y);         // fishing / rhythm: the timing counts from the touch, not the release
      swallowGesture = true;
    } else if (!swallowGesture && gameOpen && gameMode == 7 && !gameCloseHit(y)) {
      tiltTouchOn = true;    // tilt: a finger on the plate steers when there is no IMU
      tiltTouchX = x;
      tiltTouchY = y;
      swallowGesture = true;
    }
  } else if (pressed) {  // sigue apoyado
    tXl = x;
    tYl = y;
    if (tiltTouchOn) {
      tiltTouchX = x;
      tiltTouchY = y;
    }
    if (gameOpen && gameMode == 5 && !swallowGesture && abs(tXl - tX0) > 50 && abs(tYl - tY0) < 70) {
      lanesSwipeStep(tXl - tX0);  // lanes: a sideways drag changes lane at once
      swallowGesture = true;
    }
    // pulsacion larga sin moverse sobre el bicho -> dialogo de soltar
    if (!holdFired && !swallowGesture && !galleryOpen && !cardOpen && !kbOpen && !clockOpen && !helpOpen && !adventureOpen && millis() - tStart > 3000 &&
        !gameOpen && !battleOpen && !gameMenuOpen && !sackOpen && !feedMenuUntil && !choiceKind && !wildPromptUntil &&
        !pet.awaitingStarter() &&
        abs(tXl - tX0) < 30 && abs(tYl - tY0) < 30 && inPetZone(tX0, tY0) &&
        !pet.isEgg() && !confirmUntil && !pet.ceremony) {
      confirmUntil = millis() + 10000;
      holdFired = true;
    }
  } else if (wasPressed) {  // levanta el dedo: resolver gesto
    if (tiltTouchOn && gameOpen && gameMode == 7 && !gameOverUntil && tiltUseImu && !tiltCal.active) {
      tiltCalibBegin(tiltCal, TILT_CALIB_RECENTER_MS);  // tap on the plate: new zero at the current pose
      tilt.vx = tilt.vy = tilt.fx = tilt.fy = 0;
    }
    tiltTouchOn = false;
    lastInteract = millis();
    int dx = tXl - tX0, dy = tYl - tY0;
    uint32_t dt = millis() - tStart;
    if (!holdFired && !swallowGesture) {
      if (abs(dx) > 80 && abs(dy) < 70 && dt < 800) onSwipe(dx > 0 ? 1 : -1);
      else if (abs(dy) > 80 && abs(dx) < 70 && dt < 800) onSwipeV(dy > 0 ? 1 : -1);
      else if (dt < 1500 && abs(dx) < 40 && abs(dy) < 40) onTap(tX0, tY0);
    }
  }
  wasPressed = pressed;
}

// deslizar vertical: abre/cierra la ficha del bicho
void openClock();  // prototipo
int16_t boxDexAt(uint16_t index);
uint8_t boxPageCount();
int sceneHour();
uint8_t currentDayPhase();
StrId dayPhaseTextId(uint8_t phase);
bool mainScreenReadyForShake();
void maybeOfferMorning(uint32_t now);
uint32_t pmdActTotalMs(const PmdAct &a);
void startCleanGame();
void startTypeGame();
void cleanTap(int16_t x, int16_t y);
void typeTap(int16_t x, int16_t y);
uint32_t expeditionNowEpoch();
bool inAdventureBadgeHit(int16_t x, int16_t y);
void openAdventure();
void closeAdventure();
void adventureGoPage(int dir);
void adventureTap(int16_t x, int16_t y);
void renderAdventure();
void drawAdventureBadge();

void galleryBackStep();  // prototype

// A prompt on the main screen (feed menu, release dialog, evolve/farewell dialogs) owns the touch:
// the global swipes (settings, cards, Pokedex) must not open anything underneath it.
bool mainModalOpen() {
  return feedMenuUntil || confirmUntil || choiceKind;
}

void onSwipeV(int dir) {
  if (helpOpen) { helpOpen = false; clockOpen = true; clockDirty = true; lockTouchBrief(); sfxPlay(SFX_TAP); return; }
  if (pet.awaitingStarter()) return;  // bloqueado durante la eleccion de inicial
  if (wildPromptUntil && deadlineActive(millis(), wildPromptUntil)) return;
  if (wildPromptUntil) wildPromptUntil = 0;
  if (gameMenuOpen) return;
  if (galleryOpen) { galleryBackStep(); return; }  // vertical swipe: one level back
  if (gameOpen || kbOpen || sackOpen || battleOpen || pet.ceremony) return;
  if (clockOpen) { clockOpen = false; markUiDirty(); lockTouchBrief(); sfxPlay(SFX_TAP); return; }
  if (adventureOpen) { if (dir < 0) closeAdventure(); return; }  // up leaves the hub
  if (cardOpen) {
    if (dir < 0) { cardOpen = false; markUiDirty(); lockTouchBrief(); sfxPlay(SFX_TAP); }  // arriba cierra la ficha
    return;
  }
  if (dir > 0) {                    // deslizar abajo: ajustar hora
    if (!mainModalOpen()) openClock();
  } else if (!pet.isEgg() && !mainModalOpen()) {
    cardOpen = true;                // deslizar arriba: ficha
    cardPage = 0;
    cardDirty = true;
    lockTouchBrief();
    sfxPlay(SFX_MENU);
  }
}

// deslizar: dir +1 = hacia la derecha
void onSwipe(int dir) {
  if (helpOpen) {
    if (dir < 0 && helpPage + 1 < HELP_PAGE_COUNT) { helpPage++; helpDirty = true; }
    else if (dir > 0 && helpPage > 0) { helpPage--; helpDirty = true; }
    sfxPlay(SFX_MENU);
    return;
  }
  if (pet.awaitingStarter()) return;  // bloqueado durante la eleccion de inicial
  if (wildPromptUntil && deadlineActive(millis(), wildPromptUntil)) return;
  if (wildPromptUntil) wildPromptUntil = 0;
  if (gameMenuOpen) { pickerGoPage(dir > 0 ? -1 : 1); return; }
  if (clockOpen) { settingsGoPage(dir > 0 ? -1 : 1); return; }
  if (adventureOpen) { adventureGoPage(dir > 0 ? -1 : 1); return; }
  if (gameOpen || kbOpen || clockOpen || battleOpen) return;
  if (cardOpen) {  // dentro de la ficha: cambiar paginas
    cardGoPage(dir > 0 ? -1 : 1);  // left advances
    return;
  }
  if (!galleryOpen) {
    if (!pet.ceremony && !mainModalOpen()) {
      galleryOpen = true;
      galleryFromBox = false;
      galleryPage = 0;
      galleryDetail = 0;
      galleryDirty = true;
      lockTouchBrief();
      sfxPlay(SFX_MENU);
    }
    return;
  }
  if (galleryDetail) {  // in the detail view: back one level
    galleryBackStep();
    lockTouchBrief();
    return;
  }
  if (dir > 0 && galleryPage == 0) {  // swipe right from the first page = leave (as before)
    galleryOpen = false;
    galleryPmd.unload();
    markUiDirty();
    lockTouchBrief();
    sfxPlay(SFX_TAP);
    return;
  }
  galleryGoPage(dir > 0 ? -1 : 1);  // left advances; stops at the last page
}

// ---------- minigame picker: one game per page, same navigation as the settings ----------
static bool inRect(int16_t x, int16_t y, int rx, int ry, int rw, int rh);  // defined with the settings pages
#define PICK_PLAY_X 153
#define PICK_PLAY_Y 300
#define PICK_PLAY_W 160
#define PICK_PLAY_H 56

void startGameByMode(uint8_t mode) {
  switch (mode) {
    case 0: startGame(); break;
    case 1: startCatchGame(); break;
    case 2: startMemoGame(); break;
    case 3: startCleanGame(); break;
    case 4: startTypeGame(); break;
    case 5: startLanesGame(); break;
    case 6: startFishGame(); break;
    case 7: startTiltGame(); break;
    case 8: startRhythmGame(); break;
  }
}

void pickerGoPage(int dir) {
  uint8_t np = pagerStep(gamePickPage, dir, GAME_COUNT);
  if (np == gamePickPage) return;
  gamePickPage = np;
  gameMenuDirty = true;
  sfxPlay(SFX_MENU);
}

void closePicker() {
  gameMenuOpen = false;
  markUiDirty();
  lockTouchBrief();
  sfxPlay(SFX_TAP);
}

void pickerTap(int16_t x, int16_t y) {
  if (y >= 388) {  // bottom row (same as the settings nav): previous / close / next
    if (x < 190) pickerGoPage(-1);
    else if (x >= 276) pickerGoPage(1);
    else closePicker();
    return;
  }
  if (inRect(x, y, PICK_PLAY_X, PICK_PLAY_Y, PICK_PLAY_W, PICK_PLAY_H)) {
    lockTouchBrief(140);
    startGameByMode(GAME_INFO[gamePickPage].mode);
  }
}

void onTap(int16_t x, int16_t y) {
  // Serial.printf("TOUCH %d %d\n", x, y);  // diagnostico (silenciado: satura el log)
  if (pet.awaitingStarter()) {  // primera partida: region y despues inicial
    if (starterRegion == 0xFF) {
      for (uint8_t i = 0; i < 3; i++) {
        int ry = STARTER_ROW_Y + i * (STARTER_ROW_H + STARTER_ROW_GAP);
        if (x >= 70 && x <= 396 && y >= ry && y <= ry + STARTER_ROW_H) {
          starterRegion = i;
          starterDirty = true;
          lockTouchBrief();
          sfxPlay(SFX_TAP);
          break;
        }
      }
      return;
    }
    if (x >= STARTER_BACK_HIT_X && x < STARTER_BACK_HIT_X + STARTER_BACK_HIT_W && y >= STARTER_BACK_HIT_Y) {
      starterRegion = 0xFF;  // back to the region choice
      starterDirty = true;
      lockTouchBrief();
      sfxPlay(SFX_TAP);
      return;
    }
    for (int i = 0; i < 3; i++) {
      int ry = STARTER_ROW_Y + i * (STARTER_ROW_H + STARTER_ROW_GAP);
      if (x >= 70 && x <= 396 && y >= ry && y <= ry + STARTER_ROW_H) {
        pet.chooseStarter(STARTER_DEX[starterRegion][i]);
        starterRegion = 0xFF;
        markUiDirty();
        lockTouchBrief();
        sfxPlay(SFX_TAP);
        break;
      }
    }
    return;
  }
  if (galleryOpen) {
    galleryTap(x, y);
    return;
  }
  if (kbOpen) {
    keyboardTap(x, y);
    return;
  }
  if (helpOpen) {
    helpTap(x, y);
    return;
  }
  if (clockOpen) {
    clockTap(x, y);
    return;
  }
  if (adventureOpen) {
    adventureTap(x, y);
    return;
  }
  if (pet.ceremony) return;  // durante la despedida no hay botones
  if (cardOpen) {
    int nav = pagerNavHit(x, y);
    if (nav != 2) {  // bottom row: previous / close / next
      if (nav == 0) closeCards();
      else cardGoPage(nav);
      return;
    }
    if (cardPage == 0 && inProfilePetPortrait(x, y)) {
      speciesChirpPlay(pet.speciesId, true);
    }
    else if (cardPage == 0 && y < 84) openKeyboard();  // tocar el nombre = renombrar
    else if (cardPage == 0 && y >= PROFILE_FRAME_BTN_Y - 8 && y < PROFILE_FRAME_BTN_Y + PROFILE_FRAME_BTN_H + 8) {
      uint8_t count = pet.unlockedCollectionFrameCount();
      uint8_t next = pet.collectionFrame;
      if (x < PROFILE_FRAME_PREV_X + PROFILE_FRAME_BTN_W + 12) next = pet.collectionFrame == 0 ? count - 1 : pet.collectionFrame - 1;
      else if (x >= PROFILE_FRAME_NEXT_X - 12) next = (uint8_t)((pet.collectionFrame + 1) % count);
      else return;
      if (pet.setCollectionFrame(next)) {
        cardDirty = true;
        sfxPlay(SFX_MENU);
        lockTouchBrief();
      }
    }
    else if (cardPage == 3) {
      if (x >= 170 && x <= 296 && y >= 84 && y <= 120) {
        boxSort = (boxSort + 1) % 3;
        boxPage = 0;
        cardDirty = true;
        sfxPlay(SFX_TAP);
      } else if (x >= 76 && x <= 170 && y >= BOX_PAGER_Y - 4 && y < BOX_PAGER_Y + BOX_PAGER_H + 4) {
        if (boxPage > 0) { boxPage--; cardDirty = true; }
        sfxPlay(SFX_TAP);
      } else if (x >= 296 && x <= 390 && y >= BOX_PAGER_Y - 4 && y < BOX_PAGER_Y + BOX_PAGER_H + 4) {
        uint8_t pages = boxPageCount();
        if (boxPage + 1 < pages) { boxPage++; cardDirty = true; }
        sfxPlay(SFX_TAP);
      } else {
        int row = (y - 122) / 42;
        if (row >= 0 && row < 5 && x >= 58 && x <= 408 && y >= 122 + row * 42 && y <= 156 + row * 42) {
          int16_t dex = boxDexAt((uint16_t)boxPage * 5 + row);
          if (dex > 0) {
            cardOpen = false;
            galleryOpen = true;
            galleryFromBox = true;
            galleryDetail = dex;
            galleryDirty = true;
            lockTouchBrief();
            galleryPmd.load(dex, pet.isShinyRegistered(dex));
            sfxPlay(SFX_TAP);
            speciesChirpPlay(dex);
          }
        }
      }
    } else if (cardPage == 4 && y >= STATS_WILD_Y - 4 && y < STATS_WILD_Y + STATS_BTN_H + 3 && x >= 82 && x <= 384) {
      cardOpen = false;
      markUiDirty();
      lockTouchBrief();
      startBattle();
    } else if (cardPage == 4 && y >= STATS_TRAIN_Y - 3 && y < STATS_TRAIN_Y + STATS_BTN_H + 4 && x >= 82 && x <= 384) {
      cardOpen = false;            // boton ENTRENAR FUERZA
      markUiDirty();
      lockTouchBrief();
      startSack();
    }
    return;
  }
  if (gameOpen) {
    gameTap(x, y);
    return;
  }
  if (battleOpen) {
    battleTap(x, y);
    return;
  }
  if (petEventUntil && deadlineActive(millis(), petEventUntil) && inPetEventHit(x, y)) {
    acceptPetEvent();
    return;
  }
  if (gameMenuOpen) {
    pickerTap(x, y);
    return;
  }
  if (wildPromptUntil) {
    if (deadlineActive(millis(), wildPromptUntil)) {
      bool fight = (x >= 93 && x <= 373 && y >= 226 && y <= 270);
      bool later = (x >= 93 && x <= 373 && y >= 278 && y <= 322);
      if (fight) {
        startBattleWith(wildPromptDex, wildPromptLevel, wildPromptShiny ? 1 : 0);
      } else if (later) {
        wildPromptUntil = 0;
        scheduleNextWild(millis());
        sfxPlay(SFX_TAP);
      }
    } else {
      wildPromptUntil = 0;
    }
    return;
  }
  if (inAdventureBadgeHit(x, y)) {
    openAdventure();
    return;
  }
  if (choiceKind) {          // dialogo de decision o selector de objetivo evolutivo
    if (choiceKind == 3) {
      int hit = evoChooserHit(x, y, pet.evolutionOptionCount());
      if (hit == EVOCH_CANCEL) {
        choiceKind = 0;
      } else if (hit >= 0) {
        int16_t target = pet.evolutionOption((uint8_t)hit);
        int16_t old = pet.speciesId;
        pet.evolveTo(target);
        evoPmd.load(old, pet.shiny);
        choiceKind = 0;
      }
      return;
    }
    bool b1 = (x >= 93 && x <= 373 && y >= 206 && y <= 258);  // accion
    bool b2 = (x >= 93 && x <= 373 && y >= 268 && y <= 320);  // mantener / quedaros
    if (choiceKind == 1) {                 // evolucion
      if (b1) {
        if (pet.evolutionOptionCount() > 1) {
          choiceKind = 3;
          choiceUntil = millis() + 12000;
          return;
        }
        int16_t old = pet.speciesId;
        pet.evolveTo(pet.evolutionOption(0));
        evoPmd.load(old, pet.shiny);
      }
      else if (b2) pet.declineEvolve();
    } else if (choiceKind == 2) {          // despedida
      if (b1) pet.startFarewell();
      else if (b2) pet.declineFarewell();
    }
    choiceKind = 0;
    return;
  }
  if (confirmUntil) {        // dialogo "soltar?": SI / NO
    if (deadlineActive(millis(), confirmUntil) && x >= 118 && x <= 218 && y >= 252 && y <= 304) {
      pet.release();
    }
    confirmUntil = 0;
    return;
  }
  if (feedMenuUntil) {       // selector de comida
    if (deadlineActive(millis(), feedMenuUntil) && y >= 288 && y <= 352 && x >= 101 && x <= 365) {
      int item = (x - 101) / 66;
      if (item == 3) pet.feedCandy();
      else pet.feedBerry(item);
      sfxPlay(SFX_EAT);
      if (pet.eating()) scheduleMoodCue(SFX_PET_PURR, 450);
    }
    feedMenuUntil = 0;
    return;
  }
  if (pet.isEgg()) {
    pet.eggTap();
    sfxPlay(SFX_TAP);
    return;
  }
  // boton de evolucion: abre el dialogo evolucionar/mantener
  if (pet.wantEvolveButton() && x >= EVO_BTN_X && x <= EVO_BTN_X + EVO_BTN_W &&
      y >= EVO_BTN_Y && y <= EVO_BTN_Y + EVO_BTN_H) {
    if (pet.canEvolveNow()) {
      choiceKind = 1; choiceUntil = millis() + 12000;
    } else {
      StrId blocked = pet.evolutionNeedsMoreBond() ? S_EVO_NEED_BOND : S_EVO_BLOCKED;
      snprintf(petEventMsg, sizeof(petEventMsg), "%s", T(blocked));
      petEventFeedbackUntil = millis() + 1800;
      sfxPlay(SFX_DENY);
    }
    return;
  }
  // botones de final (mismo recuadro): escapada directa; despedida abre dialogo
  if (x >= FAR_BTN_X && x <= FAR_BTN_X + FAR_BTN_W &&
      y >= FAR_BTN_Y && y <= FAR_BTN_Y + FAR_BTN_H) {
    if (pet.canRunawayNow()) { pet.startRunaway(); return; }
    if (pet.wantFarewellButton()) { choiceKind = 2; choiceUntil = millis() + 12000; return; }
  }
  for (int i = 0; i < 4; i++) {
    int dx = x - buttons[i].cx, dy = y - buttons[i].cy;
    if (dx * dx + dy * dy <= BTN_HIT * BTN_HIT) {
      Serial.printf("BTN %d\n", i);
      sfxPlay(SFX_TAP);
      if (i == 0) {
        if (!pet.sleeping) {
          feedMenuUntil = millis() + 6000;
          sfxPlay(SFX_MENU);
        }
      } else if (i == 1) {
        if (!pet.sleeping) {
          gameMenuOpen = true;
          if (gamePickPage >= GAME_COUNT) gamePickPage = 0;
          gameMenuDirty = true;
          lockTouchBrief();
          sfxPlay(SFX_MENU);
        }
      } else if (i == 2) {
        pet.toggleLight();
      } else {
        startBath();
      }
      return;
    }
  }
  // tocar al bicho = caricia
  if (inPetZone(x, y)) {
    Serial.println("PET");
    if (pet.mood() == MOOD_HAPPY && !pet.isEgg() && beh.mode != 2) {
      uint8_t ra = (pet.joy >= 70 && pmd.has(PMD_HOP)) ? PMD_HOP : PMD_NOD;
      if (!pmd.has(ra)) ra = (ra == PMD_HOP) ? PMD_NOD : PMD_HOP;
      if (pmd.has(ra)) {
        beh.mode = 2;
        beh.act = ra;
        beh.t0 = millis();
        beh.until = beh.t0 + pmdActTotalMs(pmd.acts[ra]);
      }
    }
    uint8_t r = pet.interactPet(currentDayPhase() == 2);
    // Der Spezies-Chirp ist direkte Rueckmeldung fuer jeden Pet-Tap. Er darf
    // nicht von der zehnminuetigen Pflege-Belohnung abhaengen.
    if (!pet.sleeping) speciesChirpPlay(pet.speciesId, true);
    if (r == PET_INTERACT_NONE) return;
    if (!pet.sleeping && (r & PET_INTERACT_BOND)) sfxPlay(SFX_PET_HAPPY);
    StrId msg = S_WAIT;
    if (r & PET_INTERACT_BOND) msg = S_BOND_GAIN;
    else if (r & PET_INTERACT_JOY) msg = S_HAPPY_FB;
    snprintf(petEventMsg, sizeof(petEventMsg), "%s", T(msg));
    petEventFeedbackUntil = millis() + 1600;
  }
}

// ---------- render ----------

bool gNight = false;  // noche real (por hora) o durmiendo: lo fija render()
uint16_t inkColor() { return gNight ? UI_INK_NIGHT : UI_INK; }

// ---------- escena de fondo: bioma del tipo + hora real del RTC ----------

#define C565(r, g, b) ((uint16_t)((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3)))
#define HORIZON 232  // linea donde el cielo se encuentra con el suelo

uint16_t lerp565(uint16_t a, uint16_t b, int i, int n) {
  if (n <= 0) return a;
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  return (uint16_t)((((ar + (br - ar) * i / n) << 11)) |
                    (((ag + (bg - ag) * i / n) << 5)) | (ab + (bb - ab) * i / n));
}

void flushStampedFrame() {
  gfx->flush();
}

// Small, subtle close chip at the top centre of the minigames and the sack; the tap area is
// the whole top strip (gameCloseHit, nav_ui.h), the chip only shows where it is.
void drawGameCloseChip() {
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t col = lerp565(night ? UI_INK_NIGHT : UI_INK, night ? UI_BG_NIGHT : UI_BG_DAY, 7, 16);
  gfx->drawRoundRect(GAME_CLOSE_CHIP_X, GAME_CLOSE_CHIP_Y, GAME_CLOSE_CHIP_W, GAME_CLOSE_CHIP_H, 6, col);
  int cx = GAME_CLOSE_CHIP_X + GAME_CLOSE_CHIP_W / 2, cy = GAME_CLOSE_CHIP_Y + GAME_CLOSE_CHIP_H / 2;
  gfx->drawLine(cx - 5, cy - 4, cx + 5, cy + 4, col);
  gfx->drawLine(cx - 5, cy + 4, cx + 5, cy - 4, col);
  gfx->drawLine(cx - 4, cy - 4, cx + 6, cy + 4, col);
  gfx->drawLine(cx - 4, cy + 4, cx + 6, cy - 4, col);
}

// Thin, low-contrast chevrons that show where a swipe works (see nav_ui.h). Static, drawn
// last in a render function right before the flush. Colour: the ink blended toward the
// background so the hint works on day and night scenes.
void drawSwipeHints(uint8_t mask, bool night) {
  if (!mask) return;
  uint16_t col = lerp565(night ? UI_INK_NIGHT : UI_INK, night ? UI_BG_NIGHT : UI_BG_DAY, 9, 16);
  // chevrons point toward the edge where the other content is (see nav_ui.h)
  SwipeChevron c[4]; int n = 0;
  if (mask & SWIPE_DOWN)  c[n++] = swipeChevron(SWIPE_DOWN, CX);
  if (mask & SWIPE_UP)    c[n++] = swipeChevron(SWIPE_UP, CX);
  if (mask & SWIPE_RIGHT) c[n++] = swipeChevron(SWIPE_RIGHT, CX);
  if (mask & SWIPE_LEFT)  c[n++] = swipeChevron(SWIPE_LEFT, CX);
  for (int i = 0; i < n; i++) {
    gfx->drawLine(c[i].w1x, c[i].w1y, c[i].tx, c[i].ty, col);
    gfx->drawLine(c[i].tx, c[i].ty, c[i].w2x, c[i].w2y, col);
    gfx->drawLine(c[i].w1x + c[i].ox, c[i].w1y + c[i].oy, c[i].tx + c[i].ox, c[i].ty + c[i].oy, col);
    gfx->drawLine(c[i].tx + c[i].ox, c[i].ty + c[i].oy, c[i].w2x + c[i].ox, c[i].w2y + c[i].oy, col);
  }
}

int sceneHour() {
  return sceneHourFromEpoch(pet.lastSeenEpoch);
}

uint8_t currentDayPhase() {
  return dayPhaseFromHour(sceneHour());
}

StrId dayPhaseTextId(uint8_t phase) {
  switch (phase) {
    case 0: return S_MORNING;
    case 2: return S_EVENING;
    case 3: return S_NIGHT;
    default: return S_DAY;
  }
}

// suelo de cada bioma de dia (de noche se mezcla hacia el azul nocturno)
static const uint16_t BIOME_SOIL[7] = {
  C565(0x7e, 0xc0, 0x7f),  // 0 pradera
  C565(0xdc, 0xca, 0x94),  // 1 playa (arena)
  C565(0x4f, 0x8a, 0x55),  // 2 bosque
  C565(0x8a, 0x55, 0x44),  // 3 volcan
  C565(0xa8, 0x90, 0x6a),  // 4 montana
  C565(0xe6, 0xee, 0xf5),  // 5 nieve
  C565(0x4c, 0x56, 0x52),  // 6 graveyard
};

// integer sine: period in ms, amplitude in px (stateless, depends on now only)
static int sway(uint32_t now, uint32_t period, int amp, uint32_t off = 0) {
  return (int)(sinf((float)((now + off) % period) * (6.2831853f / (float)period)) * (float)amp);
}

// three layers: far clouds are smaller, paler and slower (ms per pixel)
void drawClouds(uint32_t now, uint16_t col) {
  static const int16_t CL[6][4] = {  // y, radius, ms/px, offset
    { 48, 9, 130, 130 }, { 118, 10, 100, 380 }, { 86, 13, 70, 200 },
    { 70, 16, 50, 0 }, { 104, 16, 38, 250 }, { 60, 12, 85, 420 },
  };
  uint16_t pale = lerp565(col, C565(0xb4, 0xd6, 0xec), 1, 4);
  for (int k = 0; k < 6; k++) {
    int r = CL[k][1];
    int cx = (int)((now / CL[k][2] + CL[k][3]) % 560) - 40, cy = CL[k][0];
    uint16_t c = r < 12 ? pale : col;
    gfx->fillCircle(cx, cy, r, c);
    gfx->fillCircle(cx + r * 9 / 8, cy + r / 5, r * 4 / 5, c);
    gfx->fillCircle(cx - r * 9 / 10, cy + r / 4, r * 3 / 4, c);
  }
}

// stars twinkle one by one; a few get a cross sparkle
static const uint16_t STARS2[][2] = { {40,160},{72,196},{204,128},{252,186},{432,168},{444,122} };
void drawStars(uint32_t now) {
  for (int i = 0; i < 6; i++) {
    int ph = (int)((now + i * 523) % 2600);
    int tri = ph < 1300 ? ph : 2600 - ph;  // 0..1300
    uint16_t c = lerp565(C565(0x6c, 0x78, 0xa0), UI_WHITE, tri, 1300);
    gfx->fillRect(STARS[i][0], STARS[i][1], 4, 4, c);
    if (i % 3 == 0 && tri > 1000) {
      gfx->fillRect(STARS[i][0] - 4, STARS[i][1] + 1, 12, 2, c);
      gfx->fillRect(STARS[i][0] + 1, STARS[i][1] - 4, 2, 12, c);
    }
  }
  for (int i = 0; i < 6; i++) {
    int ph = (int)((now + i * 811) % 3100);
    if (ph < 1500)
      gfx->fillRect(STARS2[i][0], STARS2[i][1], 2, 2, lerp565(C565(0x6c, 0x78, 0xa0), UI_WHITE, ph < 750 ? ph : 1500 - ph, 750));
  }
}

// slowly turning rays and a breathing halo around the sun
void drawSunRays(int cx, int cy, uint32_t now, uint16_t sky, uint16_t sun) {
  int pulse = sway(now, 3600, 3);
  gfx->fillCircle(cx, cy, 38 + pulse, lerp565(sky, sun, 1, 4));
  float a0 = (float)(now % 24000) * (6.2831853f / 24000.0f);
  uint16_t rc = lerp565(sky, sun, 5, 8);
  for (int i = 0; i < 8; i++) {
    float a = a0 + i * 0.7854f, c = cosf(a), sn = sinf(a);
    float tip = (float)(48 + pulse);
    gfx->fillTriangle(cx + (int)(c * 30 - sn * 5), cy + (int)(sn * 30 + c * 5),
                      cx + (int)(c * 30 + sn * 5), cy + (int)(sn * 30 - c * 5),
                      cx + (int)(c * tip), cy + (int)(sn * tip), rc);
  }
}

// specks falling diagonally (petals, leaves) over x 200..440, away from the poop corner
static void drawDrifters(uint32_t now, int n, uint16_t c1, uint16_t c2) {
  for (int i = 0; i < n; i++) {
    int p = (int)((now / 30 + i * 300 / n) % 300);
    int x = 200 + p * 3 / 4 + sway(now, 1600, 6, i * 400);
    int y = 100 + p / 2;
    gfx->fillRect(x, y, 4, 3, i & 1 ? c1 : c2);
  }
}

void drawFireflies(uint32_t now, uint16_t sky) {
  for (int i = 0; i < 5; i++) {
    int x = 40 + i * 85 + sway(now, 4000 + i * 700, 22, i * 900);
    int y = 150 + (i % 3) * 25 + sway(now, 3000 + i * 500, 10, i * 300);
    bool on = ((now / 450) + i * 3) % 6 < 4;
    gfx->fillCircle(x, y, 6, lerp565(sky, C565(0xf4, 0xf0, 0x7a), on ? 1 : 0, 4));
    gfx->fillRect(x - 1, y - 1, 3, 3, on ? C565(0xf4, 0xf0, 0x7a) : C565(0x7c, 0x84, 0x58));
  }
}

// graveyard: tombstones, a dead tree, drifting mist, floating wisps and (night) bats.
// Stones stay above y=242 on the left so the poop corner stays clear.
void drawGraveyard(uint32_t now, bool night, uint16_t dk, uint16_t top, uint16_t bot) {
  uint16_t stone = night ? C565(0x68, 0x72, 0x8c) : C565(0xa4, 0xa8, 0xb8);
  uint16_t shade = lerp565(stone, dk, 1, 2);
  static const int16_t ST[5][4] = { { 64, HORIZON - 14, 22, 26 }, { 126, HORIZON - 10, 20, 22 },
                                    { 268, HORIZON + 6, 22, 30 }, { 336, HORIZON - 4, 26, 26 },
                                    { 410, HORIZON + 8, 22, 28 } };
  for (int i = 0; i < 5; i++) {
    gfx->fillRoundRect(ST[i][0], ST[i][1], ST[i][2], ST[i][3], 8, stone);
    gfx->fillRect(ST[i][0] + ST[i][2] / 2 - 1, ST[i][1] + 7, 3, 10, shade);  // engraved cross
    gfx->fillRect(ST[i][0] + ST[i][2] / 2 - 4, ST[i][1] + 10, 9, 3, shade);
  }
  // dead tree
  gfx->fillRect(212, HORIZON - 54, 8, 62, dk);
  gfx->fillTriangle(214, HORIZON - 30, 214, HORIZON - 24, 184, HORIZON - 62, dk);
  gfx->fillTriangle(218, HORIZON - 40, 218, HORIZON - 34, 246, HORIZON - 70, dk);
  gfx->fillTriangle(213, HORIZON - 54, 220, HORIZON - 54, 208, HORIZON - 84, dk);
  gfx->fillTriangle(217, HORIZON - 58, 220, HORIZON - 52, 232, HORIZON - 88, dk);
  // mist bands
  uint16_t mist = lerp565(lerp565(top, bot, HORIZON, HORIZON), UI_WHITE, night ? 2 : 4, 16);
  for (int i = 0; i < 3; i++)
    gfx->fillRoundRect((int)((now / (90 + i * 50) + i * 190) % 640) - 170, HORIZON - 10 + i * 9, 160 - i * 20, 9, 4, mist);
  // wisps
  uint16_t sky = lerp565(top, bot, 150, HORIZON);
  for (int i = 0; i < 3; i++) {
    int x = 70 + i * 135 + sway(now, 9000 + i * 1300, 34, i * 2000);
    int y = 150 + i * 18 + sway(now, 5200 + i * 900, 14, i * 700);
    gfx->fillCircle(x, y, 9, lerp565(sky, C565(0x7a, 0xf0, 0xc8), night ? 3 : 2, 12));
    gfx->fillCircle(x, y, 3, lerp565(C565(0xa8, 0xff, 0xe0), UI_WHITE, 2 + sway(now, 1800, 2, i * 400), 4));
  }
  if (night)
    for (int i = 0; i < 2; i++) {  // bats
      int x = (int)((now / 18 + i * 330) % 580) - 60;
      int y = 126 + i * 26 + sway(now, 2300, 12, i * 600);
      int w = ((now / 130) + i) & 1 ? -7 : 5;
      uint16_t bc = C565(0x10, 0x10, 0x1c);
      gfx->fillTriangle(x, y, x - 13, y + w, x - 5, y + 4, bc);
      gfx->fillTriangle(x, y, x + 13, y + w, x + 5, y + 4, bc);
      gfx->fillRect(x - 2, y - 2, 5, 7, bc);
    }
}

#if SCENE_RESIDENTS
// Picks and loads the background resident. Runs from loop() next to ensureMon(), so the
// (single, ~90-160 KB) SD read happens at the same moments as a pet sprite load: when the
// biome or day/night slot changes or the main screen comes back. Missing pack: no resident.
void residentsTick() {
  bool want = !screenOff && !pet.awaitingStarter() && !pet.isEgg() && !pet.ceremony &&
              !battleOpen && !galleryOpen && sdReady;
  if (!want) {  // free the PSRAM for battle/gallery/screen-off
    if (resPmd.loaded || resKey != -1) { resPmd.unload(); resKey = -1; }
    return;
  }
  uint8_t biome = mainSceneBiome();  // follows the Adventure destination while away
  bool night = isVisualNight(sceneHour(), false);
  int32_t key = ((int32_t)pet.speciesId << 4) | (biome << 1) | (night ? 1 : 0);
  if (key == resKey) return;
  resKey = key;
  resPmd.unload();
  uint32_t seed = (uint32_t)random(0x3fffffff);
  for (int i = 0; i < 3; i++) {  // first candidate whose pack loads
    uint16_t d = residentPick(biome, night, seed + i, pet.speciesId, nullptr, &resFly);
    if (d && resPmd.load(d, false)) return;
  }
}

// Draws the resident at a quarter of the pixel count: every 2nd sample, blocks of
// 2-5 px, horizontal runs merged, so it costs roughly 100-250 fillRects, not 1500.
void drawResident(uint32_t now) {
  if (!resPmd.loaded || pet.sleeping) return;
  bool walk = resPmd.has(PMD_WALKL) && resPmd.has(PMD_WALKR);
  uint32_t t = now % 36000;
  int x = 320;
  uint8_t act = PMD_IDLE;
  if (walk) {  // 12 s right, 6 s rest, 12 s left, 6 s rest (x stays right of the poop corner)
    if (t < 12000) { x = 215 + (int)(200UL * t / 12000); act = PMD_WALKR; }
    else if (t < 18000) x = 415;
    else if (t < 30000) { x = 415 - (int)(200UL * (t - 18000) / 12000); act = PMD_WALKL; }
    else x = 215;
  }
  if (!resPmd.has(act)) act = PMD_IDLE;
  const PmdAct &a = resPmd.acts[act];
  if (!a.frames) return;
  int blk = 176 / a.h;
  if (blk < 2) blk = 2;
  if (blk > 5) blk = 5;
  int gy = resFly ? 244 + sway(now, 2600, 6) : 262;  // feet line, behind the pet (feet at 304)
  int x0 = x - (a.w / 2) * blk / 2, y0 = gy - ((a.base ? a.base : a.h) / 2) * blk;
  const uint8_t *fr = a.data + (uint32_t)pmdFrameAt(a, now, true) * a.w * a.h;
  for (int r = 0; r < a.h; r += 2) {
    const uint8_t *row = fr + r * a.w;
    int y = y0 + (r / 2) * blk;
    int runStart = 0, runLen = 0;
    uint8_t runIdx = 0xFF;
    for (int c = 0; c <= a.w; c += 2) {
      uint8_t idx = 0xFF;
      if (c < a.w) {
        idx = row[c];
        if (idx == 0xFF && c + 1 < a.w) idx = row[c + 1];
      }
      if (idx == runIdx && runLen) { runLen++; continue; }
      if (runLen && runIdx != 0xFF)
        gfx->fillRect(x0 + (runStart / 2) * blk, y, runLen * blk, blk, resPmd.pal[runIdx]);
      runIdx = idx;
      runStart = c;
      runLen = 1;
    }
  }
}
#endif

void drawScene(uint8_t biome, uint32_t now, bool night) {
  int h = sceneHour();
  uint16_t top, bot;
  if (night)            { top = C565(0x0c, 0x12, 0x24); bot = C565(0x1e, 0x26, 0x46); }
  else if (h < 8)       { top = C565(0xd1, 0x6a, 0x86); bot = C565(0xf3, 0xb8, 0x7c); }  // amanecer
  else if (h < 18)      { top = C565(0x8f, 0xc8, 0xea); bot = C565(0xdc, 0xee, 0xe6); }  // dia
  else                  { top = C565(0xc7, 0x5a, 0x4a); bot = C565(0xf0, 0xae, 0x64); }  // atardecer

  if (biome == 6 && !night) {  // graveyard stays murky even by day
    top = lerp565(top, C565(0x4a, 0x46, 0x68), 5, 8);
    bot = lerp565(bot, C565(0x80, 0x74, 0x98), 5, 8);
  }

  // cielo en bandas
  for (int y = 0; y < HORIZON; y += 8)
    gfx->fillRect(0, y, 466, 8, lerp565(top, bot, y, HORIZON));

  // sol o luna
  if (night) {
    drawStars(now);
    uint16_t halo = lerp565(lerp565(top, bot, 78, HORIZON), C565(0xe8, 0xee, 0xf5), 2 + sway(now, 5000, 1), 16);
    gfx->fillCircle(360, 78, 38, halo);
    gfx->fillCircle(360, 78, 24, C565(0xe8, 0xee, 0xf5));
    gfx->fillCircle(370, 72, 22, halo);  // crescent cut-out
  } else if (h < 18 && biome == 6) {  // pale moon behind dim clouds instead of the sun
    uint16_t halo = lerp565(lerp565(top, bot, 84, HORIZON), C565(0xe8, 0xee, 0xf5), 3 + sway(now, 5000, 1), 16);
    gfx->fillCircle(360, 84, 38, halo);
    gfx->fillCircle(360, 84, 24, C565(0xd8, 0xdc, 0xea));
    drawClouds(now, C565(0x74, 0x6e, 0x90));
  } else if (h < 18) {
    uint16_t sun = h < 8 ? C565(0xff, 0xd9, 0x8a) : C565(0xff, 0xe7, 0x9f);
    drawSunRays(360, 84, now, lerp565(top, bot, 84, HORIZON), sun);
    gfx->fillCircle(360, 84, 26, sun);
    drawClouds(now, C565(0xff, 0xff, 0xff));
  } else {
    int pulse = sway(now, 4200, 2);
    gfx->fillCircle(233, HORIZON - 6, 42 + pulse, lerp565(lerp565(top, bot, HORIZON - 6, HORIZON), C565(0xff, 0xf1, 0xc8), 1, 4));
    gfx->fillCircle(233, HORIZON - 6, 34, C565(0xff, 0xf1, 0xc8));  // sol poniente
  }

  // mar de la playa: una franja de agua sobre la arena
  uint16_t soil = BIOME_SOIL[biome < 7 ? biome : 0];
  if (night) soil = lerp565(soil, C565(0x16, 0x1c, 0x30), 9, 16);
  if (biome == 1) {
    uint16_t sea = night ? C565(0x1c, 0x34, 0x52) : C565(0x4f, 0x96, 0xc4);
    gfx->fillRect(0, HORIZON - 26, 466, 26, sea);
    for (int i = 0; i < 3; i++) {
      int wy = HORIZON - 22 + i * 7;
      uint16_t fc = night ? C565(0x3a, 0x58, 0x78) : C565(0xbf, 0xe6, 0xf5);
      gfx->fillRect(60 + ((now / 60 + i * 30) % 60), wy, 26, 2, fc);
      gfx->fillRect(300 - ((now / 60 + i * 20) % 60), wy, 26, 2, fc);
    }
    uint16_t fc = night ? C565(0x3a, 0x58, 0x78) : C565(0xe8, 0xf6, 0xfb);
    for (int j = 0; j < 7; j++)  // edge foam
      gfx->fillRect(j * 70 - 10 + sway(now, 3000, 10, j * 400), HORIZON - 17, 36, 3, fc);
    uint16_t sp = night ? C565(0x9f, 0xb8, 0xd8) : UI_WHITE;
    for (int j = 0; j < 4; j++) {  // sparkles on the water
      if (((now / 350) + j * 5) % 9 > 1) continue;
      int sx = 100 + j * 95, sy = HORIZON - 23 + (j & 1) * 6;
      gfx->fillRect(sx - 3, sy, 7, 1, sp);
      gfx->fillRect(sx, sy - 3, 1, 7, sp);
    }
    uint32_t gp = now % 26000;  // one gull crosses every 26 s, by day only
    if (!night && gp < 12000) {
      int gx = (int)(gp / 25) - 20, gy = 132 + sway(now, 3000, 8);
      uint16_t gc = C565(0x55, 0x5f, 0x70);
      int w = ((now / 220) & 1) ? -6 : 4;
      gfx->fillTriangle(gx, gy, gx - 11, gy + w, gx - 9, gy + w + 3, gc);
      gfx->fillTriangle(gx, gy, gx + 11, gy + w, gx + 9, gy + w + 3, gc);
      gfx->fillRect(gx - 2, gy - 1, 4, 3, gc);
    }
  }

  // suelo
  gfx->fillRect(0, HORIZON, 466, 466 - HORIZON, soil);
  uint16_t hill = lerp565(soil, night ? C565(0x0c, 0x12, 0x24) : C565(0xff, 0xff, 0xff), 3, 16);
  gfx->fillRoundRect(-60, HORIZON - 14, 586, 60, 30, hill);

  // detalles del bioma
  uint16_t dk = lerp565(soil, C565(0x10, 0x18, 0x20), night ? 11 : 7, 16);
  uint16_t skyH = lerp565(top, bot, HORIZON - 20, HORIZON);
  if (night && (biome == 0 || biome == 2)) drawFireflies(now, skyH);
  if (biome == 6) {
    drawGraveyard(now, night, dk, top, bot);
  } else if (biome == 2) {  // forest: conifer silhouettes that sway
    for (int tx : { 60, 150, 360, 416 }) {
      int sw = sway(now, 3200 + tx * 6, 3, tx * 50);
      gfx->fillTriangle(tx + sw, HORIZON - 46, tx - 16, HORIZON, tx + 16, HORIZON, dk);
      gfx->fillTriangle(tx + sw * 3 / 2, HORIZON - 60, tx - 12 + sw / 2, HORIZON - 28, tx + 12 + sw / 2, HORIZON - 28, dk);
    }
    if (!night) drawDrifters(now, 4, C565(0xd9, 0x8a, 0x2a), C565(0x8f, 0xbf, 0x4a));
  } else if (biome == 3) {  // volcano: cone with a pulsing crater, smoke and embers
    uint16_t sky = lerp565(top, bot, HORIZON - 60, HORIZON);
    int pul = 2 + sway(now, 2000, 2);  // 0..4
    uint16_t lava = lerp565(C565(0xff, 0x6a, 0x20), C565(0xff, 0xc0, 0x40), pul, 4);
    int ty = HORIZON - 58;
    gfx->fillCircle(360, ty, 24 + pul, lerp565(sky, C565(0xff, 0x7a, 0x30), 2 + pul, 20));
    gfx->fillTriangle(340, ty, 380, ty, 424, HORIZON, dk);
    gfx->fillTriangle(340, ty, 296, HORIZON, 424, HORIZON, dk);
    gfx->fillRect(340, ty - 3, 40, 5, lava);
    for (int i = 0; i < 3; i++) {  // smoke: rises, widens and fades
      int p = (int)((now / 45 + i * 60) % 180);
      gfx->fillCircle(360 + sway(now, 4000, 10, i * 700) + p / 6, ty - 6 - p * 35 / 100, 5 + p / 20,
                      lerp565(sky, night ? C565(0x50, 0x50, 0x60) : C565(0x78, 0x78, 0x80), (night ? 5 : 10) * (180 - p) / 180 + 1, 20));
    }
    gfx->fillTriangle(70, HORIZON, 40, HORIZON + 30, 100, HORIZON + 30, dk);
    gfx->fillTriangle(400, HORIZON + 4, 372, HORIZON + 30, 430, HORIZON + 30, dk);
    for (int e = 0; e < 4; e++)
      gfx->fillRect(120 + e * 70, HORIZON + 8 + (e % 2) * 6, 4, 4, night ? lava : lerp565(C565(0xff, 0x9b, 0x3a), lava, 1, 2));
    for (int i = 0; i < 5; i++) {  // rising embers (kept right of x=220, away from the poop corner)
      int p = (int)((now / 18 + i * 47) % 120);
      gfx->fillRect(220 + i * 52 + sway(now, 1500, 6, i * 300), HORIZON + 26 - p, p < 80 ? 3 : 2, p < 80 ? 3 : 2,
                    lerp565(C565(0xff, 0xb0, 0x40), C565(0xc0, 0x30, 0x20), p, 120));
    }
  } else if (biome == 4) {  // mountain: snowy peaks, waterfall and fog
    gfx->fillTriangle(140, HORIZON - 50, 60, HORIZON, 220, HORIZON, dk);
    gfx->fillTriangle(330, HORIZON - 38, 250, HORIZON, 410, HORIZON, dk);
    uint16_t cap = lerp565(dk, UI_WHITE, 3, 4);
    gfx->fillTriangle(140, HORIZON - 50, 118, HORIZON - 36, 162, HORIZON - 36, cap);
    gfx->fillTriangle(330, HORIZON - 38, 305, HORIZON - 26, 355, HORIZON - 26, cap);
    uint16_t wc = night ? C565(0x3a, 0x58, 0x78) : C565(0x6f, 0xb0, 0xe0);
    uint16_t wh = night ? C565(0x7a, 0x9c, 0xc0) : C565(0xcf, 0xe8, 0xf8);
    gfx->fillRect(342, HORIZON - 26, 7, 26, wc);
    for (int i = 0; i < 3; i++)
      gfx->fillRect(344, HORIZON - 26 + (int)((now / 30 + i * 9) % 26), 3, 5, wh);
    gfx->fillRect(338 + ((now / 150) & 1) * 3, HORIZON - 3, 16, 3, wh);
    uint16_t fog = lerp565(lerp565(top, bot, HORIZON - 20, HORIZON), UI_WHITE, night ? 2 : 4, 16);
    static const int16_t FG[3][4] = { { 8, 170, 12, 90 }, { 22, 130, 10, 60 }, { 38, 110, 8, 120 } };  // height, width, thickness, ms/px
    for (int i = 0; i < 3; i++)
      gfx->fillRoundRect((int)((now / FG[i][3] + i * 200) % 640) - 170, HORIZON - FG[i][0], FG[i][1], FG[i][2], 6, fog);
  } else if (biome == 5 && !night) {  // snow: flakes with wind drift and sparkles
    for (int f = 0; f < 12; f++) {
      int fx = (f * 53 + now / 40 + sway(now, 5000, 14, f * 300)) % 466;
      int fy = (f * 90 + now / 18) % HORIZON;
      int sz = f & 1 ? 3 : 2;
      gfx->fillRect(fx, fy, sz, sz, UI_WHITE);
    }
    for (int j = 0; j < 4; j++) {
      if (((now / 400) + j * 5) % 9 > 1) continue;
      int sx = 230 + j * 60, sy = 256 + (j & 1) * 22;
      gfx->fillRect(sx - 3, sy, 7, 1, C565(0xa0, 0xc8, 0xf0));
      gfx->fillRect(sx, sy - 3, 1, 7, C565(0xa0, 0xc8, 0xf0));
    }
  } else if (biome == 0) {  // meadow: swaying grass tufts, butterflies and petals
    for (int gx : { 80, 175, 300, 395 })
      for (int b = -1; b <= 1; b++) {
        int bx = gx + b * 5, hgt = 8 + (b == 0 ? 4 : 0);
        gfx->fillTriangle(bx - 1, HORIZON + 6 + hgt, bx + 2, HORIZON + 6 + hgt,
                          bx + 1 + sway(now, 2400, 3, gx * 7 + b * 200), HORIZON + 6, dk);
      }
    if (!night) {
      drawDrifters(now, 4, C565(0xf6, 0xb3, 0xc8), C565(0xff, 0xff, 0xff));
      for (int k = 0; k < 2; k++) {
        int x = (k ? 395 : 70) + sway(now, 5200 + k * 1700, 38);
        int y = (k ? 178 : 165) + sway(now, 3100 + k * 900, 14, 700);
        static const uint8_t WW[4] = { 1, 3, 5, 3 };
        int w = WW[((now / 100) + k * 2) % 4];
        uint16_t wc = k ? C565(0xff, 0x8f, 0xb8) : C565(0xff, 0xd0, 0x4a);
        gfx->fillTriangle(x, y, x - w * 2, y - 5, x - w * 2, y + 3, wc);
        gfx->fillTriangle(x, y, x + w * 2, y - 5, x + w * 2, y + 3, wc);
        gfx->fillRect(x - 1, y - 3, 2, 7, dk);
      }
    }
  }
}

// primera partida: elige inicial entre Bulbasaur / Charmander / Squirtle
void renderStarterRegionSelect() {
  if (!starterDirty) { perfRenderSkipCount++; return; }
  starterDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  const char *t = T(S_CHOOSE_REGION);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(t) * 6, 68);
  gfx->print(t);
  for (uint8_t i = 0; i < 3; i++) {
    int ry = STARTER_ROW_Y + i * (STARTER_ROW_H + STARTER_ROW_GAP);
    gfx->fillRoundRect(70, ry, 326, STARTER_ROW_H, 14, lerp565(UI_BAR_OK, UI_WHITE, 6, 8));
    gfx->drawRoundRect(70, ry, 326, STARTER_ROW_H, 14, UI_BAR_OK);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(3);
    const char *label = T(STARTER_REGION_LABELS[i]);
    gfx->setCursor(CX - strlen(label) * 9, ry + 24);
    gfx->print(label);
  }
  flushStampedFrame();
}

void renderStarterSelect() {
  if (!starterDirty) { perfRenderSkipCount++; return; }
  starterDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  const char *t = T(S_CHOOSE_STARTER);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(t) * 6, 68);
  gfx->print(t);
  for (int i = 0; i < 3; i++) {
    int16_t d = STARTER_DEX[starterRegion][i];
    const DexEntry &de = DEX_TBL[d];
    int ry = STARTER_ROW_Y + i * (STARTER_ROW_H + STARTER_ROW_GAP);
    gfx->fillRoundRect(70, ry, 326, STARTER_ROW_H, 14, lerp565(de.accent, UI_WHITE, 6, 8));
    gfx->drawRoundRect(70, ry, 326, STARTER_ROW_H, 14, de.accent);
    const uint8_t *th = thumbs.get(d);     // miniatura del inicial (si la SD esta lista)
    if (th) drawThumb(th, 76, ry - 5, 3, false, THUMB_CELL_REF);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(3);
    gfx->setCursor(178, ry + 24);
    gfx->print(dexName(d));
  }
  drawSettingsCell(STARTER_BACK_X, STARTER_BACK_Y, STARTER_BACK_W, STARTER_BACK_H, UI_WHITE);
  drawSettingsLabel(STARTER_BACK_X, STARTER_BACK_Y, STARTER_BACK_W, STARTER_BACK_H, "<", 2, UI_INK);
  flushStampedFrame();
}

void render() {
  if (staticScreenClean()) { perfRenderSkipCount++; return; }
  if (pet.awaitingStarter()) {  // primera partida: region y starter (prioridad total)
    if (starterRegion == 0xFF) renderStarterRegionSelect();
    else renderStarterSelect();
    return;
  }
  if (galleryOpen) {
    renderGallery();
    return;
  }
  if (gameOpen) {
    renderGame();
    return;
  }
  if (sackOpen) {
    renderSack();
    return;
  }
  if (battleOpen) {
    renderBattle();
    return;
  }
  if (kbOpen) {
    renderKeyboard();
    return;
  }
  if (helpOpen) {
    renderHelp();
    return;
  }
  if (clockOpen) {
    renderClock();
    return;
  }
  if (adventureOpen) {
    renderAdventure();
    return;
  }
  if (gameMenuOpen) {
    renderGamePicker();
    return;
  }
  if (cardOpen) {
    renderCard();
    return;
  }
  int h = sceneHour();
  gNight = isVisualNight(h, pet.sleeping);
  // drawScene cubre los 466x466 completos: sin fillScreen(NEGRO) previo para
  // que un flush DMA solapado nunca capture negro a medias (anti-parpadeo)
  drawScene(mainSceneBiome(), millis(), gNight);
#if SCENE_RESIDENTS
  drawResident(millis());
#endif

  if (pet.ceremony) {
    const DexEntry &d = DEX_TBL[pet.speciesId];
    const char *msg = (pet.ceremony == CER_FAREWELL) ? T(S_FAREWELL)
                      : (pet.ceremony == CER_RUNAWAY) ? T(S_RUNAWAY)
                                                      : T(S_GOODBYE);
    drawHeader(dexName(pet.speciesId), d.accent, msg);
    drawCeremony();
    flushStampedFrame();
    return;
  }

  if (pet.isEgg()) {
    drawHeader(T(S_EGG_HDR), inkColor(), eggMsg());
    int s = 5, x = CX - 16 * s, y = PET_CY - 16 * s;
    if (deadlineActive(millis(), eggWiggleUntil))
      x += ((millis() / 40) % 2) ? 6 : -6;
    drawMap(SPR_EGG, SPRITE_H, x, y, s, false);
    if (pet.eggCracks() >= 1)
      for (auto &c : CRACK1) gfx->fillRect(x + c[0] * s, y + c[1] * s, s, s, INK_K);
    if (pet.eggCracks() >= 2)
      for (auto &c : CRACK2) gfx->fillRect(x + c[0] * s, y + c[1] * s, s, s, INK_K);
    if (pet.eggRarity() >= R_RARO) {
      const char *rar = (pet.eggRarity() == R_LEGENDARIO) ? T(S_EGG_LEGEND) : T(S_EGG_RARE);
      gfx->setTextColor(pet.eggRarity() == R_LEGENDARIO ? UI_BAR_WARN : 0x4C98);
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(rar) * 6, 316);
      gfx->print(rar);
    }
    char reg[24];
    snprintf(reg, sizeof(reg), T(S_POKEDEX_FMT), pet.registeredCount(), DEX_COUNT);
    gfx->fillRect(0, 312, 466, 154, gNight ? UI_BG_NIGHT : UI_BG_DAY);
    gfx->setTextColor(inkColor());
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(reg) * 6, 348);
    gfx->print(reg);
  } else {
    const DexEntry &d = DEX_TBL[pet.speciesId];
    char name[28];
    const char *base = pet.nick[0] ? pet.nick : dexName(pet.speciesId);
    snprintf(name, sizeof(name), T(S_NAME_FMT), pet.shiny ? "*" : "", base, pet.level());
    drawHeader(name, gNight ? UI_INK_NIGHT : d.accent, statusMsg());
    drawStreakBadge();
    drawAdventureBadge();
    drawPet();
    drawBath();
    drawPoops();
    // panel inferior: base limpia para barras y botones sobre el paisaje
    gfx->fillRect(0, 312, 466, 154, gNight ? UI_BG_NIGHT : UI_BG_DAY);
    drawBars();
    drawButtons();
    drawCelebration();
    drawPetEvent();
    if (pet.wantEvolveButton()) drawEvolveButton();        // CTA rojo: evolucionar
    else if (pet.canRunawayNow()) drawRunawayButton();     // CTA sombrio: escapada (abandono)
    else if (pet.wantFarewellButton()) drawFarewellButton();  // CTA dorado: despedida
  }

  if (pet.sleeping) {
    gfx->setTextColor(UI_INK_NIGHT);
    gfx->setTextSize(3);
    gfx->setCursor(320, 130);
    gfx->print("Zz");
  }

  if (morningUntil) {
    if (deadlineReached(millis(), morningUntil)) morningUntil = 0;
    else {
      const char *hello = T(S_GOOD_MORNING);
      gfx->fillRoundRect(90, 78, 286, 44, 14, UI_WHITE);
      gfx->drawRoundRect(90, 78, 286, 44, 14, inkColor());
      gfx->setTextColor(inkColor());
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(hello) * 6, 92);
      gfx->print(hello);
    }
  }

  if (wildPromptUntil) {
    if (deadlineReached(millis(), wildPromptUntil)) wildPromptUntil = 0;
    else drawWildPrompt();
  }

  // selector de comida
  if (feedMenuUntil) {
    if (deadlineReached(millis(), feedMenuUntil)) {
      feedMenuUntil = 0;
    } else {
      gfx->fillRoundRect(101, 288, 264, 64, 14, UI_WHITE);
      gfx->drawRoundRect(101, 288, 264, 64, 14, inkColor());
      drawMap(SPR_ICON_FOOD, 16, 110, 296, 3, false);
      drawMap(SPR_ICON_BERRY_B, 16, 176, 296, 3, false);
      drawMap(SPR_ICON_BERRY_G, 16, 242, 296, 3, false);
      drawMap(SPR_ICON_CANDY, 16, 308, 296, 3, false);
    }
  }

  // dialogo "soltar?" (pulsacion larga sobre el bicho)
  if (confirmUntil) {
    if (deadlineReached(millis(), confirmUntil)) {
      confirmUntil = 0;
    } else {
      gfx->fillRoundRect(94, 168, 278, 152, 16, UI_WHITE);
      gfx->drawRoundRect(94, 168, 278, 152, 16, UI_INK);
      char q[28];
      snprintf(q, sizeof(q), T(S_RELEASE_FMT), dexName(pet.speciesId));
      gfx->setTextColor(UI_INK);
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(q) * 6, 196);
      gfx->print(q);
      gfx->fillRoundRect(118, 252, 100, 52, 12, UI_BAR_OK);
      gfx->setTextColor(UI_WHITE);
      gfx->setCursor(118 + (100 - (int)strlen(T(S_YES)) * 12) / 2, 270);
      gfx->print(T(S_YES));
      gfx->fillRoundRect(248, 252, 100, 52, 12, UI_BAR_BAD);
      gfx->setCursor(248 + (100 - (int)strlen(T(S_NO)) * 12) / 2, 270);
      gfx->print(T(S_NO));
    }
  }

  // dialogo de decision (evolucionar/mantener, despedirse/quedaros)
  if (choiceKind) {
    if (deadlineReached(millis(), choiceUntil)) choiceKind = 0;
    else drawChoiceDialog();
  }

  bool modalOpen = mainModalOpen() || wildPromptUntil;
  drawSwipeHints(mainSwipeHints(pet.isEgg(), pet.ceremony != 0, modalOpen), gNight);
  flushStampedFrame();
}

// ---------- minijuego: toques con la pokeball ----------

void startGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 0;
  gameOverUntil = 0;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  gameGain = 0;
  hitTime = 0;
  ballLastHitAt = 0;
  gamePetX = 233;
  respawnBall();
  sfxPlay(SFX_GAME_START);
}

void spawnCatchTarget() {
  catchX = 86 + random(294);
  catchY = 118 + random(206);
  catchIcon = random(3);
  uint32_t life = 980;
  uint32_t speedup = (uint32_t)gameScore * 35;
  if (speedup > 530) speedup = 530;
  life -= speedup;
  catchTargetUntil = millis() + life;
}

void startCatchGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 1;
  gameOverUntil = 0;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  gameGain = 0;
  catchUntil = millis() + 20000;
  spawnCatchTarget();
  sfxPlay(SFX_GAME_START);
}

void startMemoRound() {
  if (memoLen < 14) memoSeq[memoLen++] = random(4);
  memoShow = 0;
  memoInput = 0;
  memoActivePad = -1;
  memoHintPad = -1;
  memoShowing = true;
  memoNextAt = millis() + 350;
  memoTurnUntil = 0;
}

void startMemoGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 2;
  gameOverUntil = 0;
  gameScore = 0;
  gameNewHi = false;
  gameGain = 0;
  memoLen = 0;
  memoRounds = 0;
  memoFlashPad = -1;
  memoHintPad = -1;
  memoFlashUntil = memoFailUntil = memoTurnUntil = 0;
  startMemoRound();
  sfxPlay(SFX_GAME_START);
}

void spawnCleanSpot() {
  for (uint8_t i = 0; i < 4; i++) {
    if (cleanAlive[i]) continue;
    cleanX[i] = 88 + random(290);
    cleanY[i] = 122 + random(224);
    cleanAlive[i] = true;
    cleanActive++;
    return;
  }
}

void startCleanGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 3;
  gameOverUntil = 0;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  gameGain = 0;
  cleanActive = 0;
  for (uint8_t i = 0; i < 4; i++) cleanAlive[i] = false;
  cleanUntil = millis() + 18000;
  cleanSpawnAt = millis();
  spawnCleanSpot();
  sfxPlay(SFX_GAME_START);
}

static const uint8_t TYPE_DEF_POOL[] = {
  TYPE_GRASS, TYPE_FIRE, TYPE_WATER, TYPE_ELECTRIC, TYPE_ROCK, TYPE_GROUND,
  TYPE_FLYING, TYPE_POISON, TYPE_PSYCHIC, TYPE_GHOST, TYPE_DRAGON, TYPE_ICE
};
static const uint8_t TYPE_COUNTER_POOL[] = {
  TYPE_FIRE, TYPE_WATER, TYPE_GRASS, TYPE_GROUND, TYPE_WATER, TYPE_WATER,
  TYPE_ELECTRIC, TYPE_PSYCHIC, TYPE_BUG, TYPE_GHOST, TYPE_ICE, TYPE_FIRE
};
static const uint8_t TYPE_OPTION_POOL[] = {
  TYPE_NORMAL, TYPE_FIRE, TYPE_WATER, TYPE_ELECTRIC, TYPE_GRASS, TYPE_ICE,
  TYPE_FIGHTING, TYPE_POISON, TYPE_GROUND, TYPE_FLYING, TYPE_PSYCHIC, TYPE_BUG,
  TYPE_ROCK, TYPE_GHOST, TYPE_DRAGON
};

void nextTypeQuestion() {
  uint8_t q = (uint8_t)random(sizeof(TYPE_DEF_POOL));
  typeEnemy = TYPE_DEF_POOL[q];
  uint8_t correct = TYPE_COUNTER_POOL[q];
  typeCorrect = (uint8_t)random(3);
  for (uint8_t i = 0; i < 3; i++) typeChoice[i] = TYPE_NONE;
  typeChoice[typeCorrect] = correct;
  for (uint8_t i = 0; i < 3; i++) {
    if (i == typeCorrect) continue;
    uint8_t cand;
    do {
      cand = TYPE_OPTION_POOL[random(sizeof(TYPE_OPTION_POOL))];
    } while (cand == correct || cand == typeChoice[0] || cand == typeChoice[1] || cand == typeChoice[2] ||
             battleTypeEffectPct(cand, typeEnemy, TYPE_NONE) > 100);
    typeChoice[i] = cand;
  }
  typeUntil = millis() + 4200;
}

void startTypeGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 4;
  gameOverUntil = 0;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  gameGain = 0;
  nextTypeQuestion();
  sfxPlay(SFX_GAME_START);
}

uint32_t gameSeed() {
  return ((uint32_t)random(1, 0x7FFFFFFF) << 1) ^ millis();
}

void startLanesGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 5;
  gameOverUntil = 0;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  gameGain = 0;
  lanesInit(lanes, gameSeed());
  gameTickAt = millis();
  laneFx = 0;
  sfxPlay(SFX_GAME_START);
}

void startFishGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 6;
  gameOverUntil = 0;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  gameGain = 0;
  fishInit(fish, gameSeed());
  gameTickAt = millis();
  sfxPlay(SFX_GAME_START);
}

void startTiltGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 7;
  gameOverUntil = 0;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  gameGain = 0;
  tiltInit(tilt, gameSeed());
  tiltTouchOn = false;
  tiltFx = 0;
  memset(&tiltCal, 0, sizeof(tiltCal));
  float cx, cy;
  tiltUseImu = imuAccel(millis(), &cx, &cy) || imuOk();
  if (tiltUseImu) tiltCalibBegin(tiltCal, TILT_CALIB_START_MS);  // no IMU: drag fallback, no calibration
  gameTickAt = millis();
  sfxPlay(SFX_GAME_START);
}

void startRhythmGame() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  gameMenuOpen = false;
  gameOpen = true;
  gameMode = 8;
  gameOverUntil = 0;
  gameScore = 0;
  gameMisses = 0;
  gameNewHi = false;
  gameGain = 0;
  rhythmInit(rhythm, gameSeed());
  rhythmStartMs = millis();
  sfxPlay(SFX_GAME_START);
}

void respawnBall() {
  ballX = 112 + random(242);
  ballY = 82;
  float sp = 3.35f + gameScore * 0.14f;
  if (sp > 8.4f) sp = 8.4f;
  ballVX = random(2) ? sp : -sp;
  ballVX += ((int)random(9) - 4) * 0.28f;
  ballVY = 2.05f;
}

int ballHitRadius() {
  if (gameScore >= 20) return 38;
  if (gameScore >= 8) return 44;
  return 50;
}

void gameTap(int16_t x, int16_t y) {
  if (gameOverUntil) {  // result screen: after the short protection a tap returns (rewards were already applied)
    if (gameResultSkippable(millis(), gameOverUntil, GAME_RESULT_MS, GAME_RESULT_PROTECT_MS)) gameOverUntil = millis();
    return;
  }
  if (gameMode == 7) {
    if (!gameOverUntil && gameCloseHit(y)) { gameOpen = false; sfxPlay(SFX_TAP); }  // the plate itself is steered by tilt or drag
    return;
  }
  if (gameMode == 8) {
    rhythmGameTap(x, y);
    return;
  }
  if (gameMode == 5) {
    lanesTap(x, y);
    return;
  }
  if (gameMode == 6) {
    fishGameTap(x, y);
    return;
  }
  if (gameMode == 1) {
    catchTap(x, y);
    return;
  }
  if (gameMode == 2) {
    memoTap(x, y);
    return;
  }
  if (gameMode == 3) {
    cleanTap(x, y);
    return;
  }
  if (gameMode == 4) {
    typeTap(x, y);
    return;
  }
  if (gameOverUntil) return;
  if (gameCloseHit(y)) {  // top strip (chip) = leave without a reward
    gameOpen = false;
    sfxPlay(SFX_TAP);
    return;
  }
  float dx = ballX - x, dy = ballY - y;
  int hitRadius = ballHitRadius();
  if (dx * dx + dy * dy < hitRadius * hitRadius) {  // toque a la bola!
    uint32_t now = millis();
    if (now - ballLastHitAt < 260 || ballVY < -0.25f) return;
    gameScore++;
    sfxPlay(SFX_MINIGAME_OK);
    float lift = 4.65f + (gameScore > 16 ? 1.7f : gameScore * 0.11f);
    ballVY = -lift;
    float drift = 0.38f + (gameScore >= 6 ? 0.08f : 0.0f) + (gameScore >= 14 ? 0.10f : 0.0f);
    float chaos = ((int)random(17) - 8) * 0.26f;
    ballVX += dx * drift + chaos;
    if (random(100) < 28) ballVX = -ballVX * (0.72f + random(45) * 0.01f);
    if (ballVX > 11.5f) ballVX = 11.5f;
    if (ballVX < -11.5f) ballVX = -11.5f;
    hitX = ballX;
    hitY = ballY;
    hitTime = now;
    ballLastHitAt = now;
  }
}

void finishCatchGame() {
  gameNewHi = (gameScore > pet.catchHi);
  gameGain = pet.applyCatchResult(gameScore);
  sfxPlay(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
  gameOverUntil = millis() + GAME_RESULT_MS;
}

void catchTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  if (gameCloseHit(y)) { gameOpen = false; sfxPlay(SFX_TAP); return; }
  int dx = x - catchX, dy = y - catchY;
  if (dx * dx + dy * dy <= 52 * 52) {
    gameScore++;
    hitX = catchX;
    hitY = catchY;
    hitTime = millis();
    sfxPlay(SFX_MINIGAME_OK);
    spawnCatchTarget();
  } else if (++gameMisses >= 3) {
    finishCatchGame();
  } else {
    sfxPlay(SFX_MINIGAME_BAD);
  }
}

void finishMemoGame() {
  gameScore = memoRounds;
  gameNewHi = (memoRounds > pet.memoHi);
  gameGain = pet.applyMemoResult(memoRounds);
  sfxPlay(gameNewHi && memoRounds > 0 ? SFX_MEDAL : SFX_LEVEL);
  gameOverUntil = millis() + GAME_RESULT_MS;
}

int memoPadAt(int16_t x, int16_t y) {
  const int16_t px[4] = { 142, 324, 142, 324 };
  const int16_t py[4] = { 164, 164, 318, 318 };
  for (int i = 0; i < 4; i++) {
    int dx = x - px[i], dy = y - py[i];
    if (dx * dx + dy * dy <= 54 * 54) return i;
  }
  return -1;
}

void memoPadSound(uint8_t pad) {
  if (pad < 4) sfxPlay((uint8_t)(SFX_MEMO_PAD_0 + pad));
}

void memoTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  if (gameCloseHit(y)) { gameOpen = false; sfxPlay(SFX_TAP); return; }
  if (memoShowing || memoFailUntil || deadlineActive(millis(), memoTurnUntil)) return;
  int pad = memoPadAt(x, y);
  if (pad < 0) return;
  if (pad != memoSeq[memoInput]) {
    memoFlashPad = pad;
    memoFlashGood = false;
    memoFlashUntil = millis() + 620;
    memoHintPad = memoSeq[memoInput];
    memoFailUntil = memoFlashUntil;
    sfxPlay(SFX_MINIGAME_BAD);
    return;
  }
  memoFlashPad = pad;
  memoFlashGood = true;
  memoFlashUntil = millis() + 180;
  memoPadSound((uint8_t)pad);
  memoInput++;
  if (memoInput >= memoLen) {
    memoRounds++;
    if (memoLen >= 14) finishMemoGame();
    else startMemoRound();
  }
}

void finishCleanGame() {
  gameNewHi = (gameScore > pet.cleanHi);
  gameGain = pet.applyCleanResult(gameScore);
  sfxPlay(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
  gameOverUntil = millis() + GAME_RESULT_MS;
}

void cleanTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  if (gameCloseHit(y)) { gameOpen = false; sfxPlay(SFX_TAP); return; }
  for (uint8_t i = 0; i < 4; i++) {
    if (!cleanAlive[i]) continue;
    int dx = x - cleanX[i], dy = y - cleanY[i];
    if (dx * dx + dy * dy <= 38 * 38) {
      cleanAlive[i] = false;
      if (cleanActive) cleanActive--;
      gameScore++;
      hitX = cleanX[i];
      hitY = cleanY[i];
      hitTime = millis();
      sfxPlay(SFX_MINIGAME_OK);
      return;
    }
  }
  if (++gameMisses >= 3) finishCleanGame();
  else sfxPlay(SFX_MINIGAME_BAD);
}

void finishTypeGame() {
  gameNewHi = (gameScore > pet.typeHi);
  gameGain = pet.applyTypeResult(gameScore);
  sfxPlay(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
  gameOverUntil = millis() + GAME_RESULT_MS;
}

void typeTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  if (gameCloseHit(y)) { gameOpen = false; sfxPlay(SFX_TAP); return; }
  int idx = -1;
  for (int i = 0; i < 3; i++) {
    int by = 210 + i * 60;
    if (x >= 70 && x <= 396 && y >= by - 8 && y <= by + 56) idx = i;
  }
  if (idx < 0) return;
  if ((uint8_t)idx == typeCorrect) {
    gameScore++;
    sfxPlay(SFX_MINIGAME_OK);
    nextTypeQuestion();
  } else {
    if (++gameMisses >= 3) finishTypeGame();
    else sfxPlay(SFX_MINIGAME_BAD);
  }
}

// ---------- lanes minigame (gameMode 5): swipe to change lane, tap your lane to shield ----------

static const int16_t LANE_X[LANES_COUNT] = { 133, 233, 333 };

void finishLanesGame() {
  gameScore = lanes.score > 255 ? 255 : (uint8_t)lanes.score;
  gameNewHi = (gameScore > pet.laneHi);
  gameGain = pet.applyLaneResult(gameScore);
  sfxPlay(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
  gameOverUntil = millis() + GAME_RESULT_MS;
}

void lanesTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  if (gameCloseHit(y)) { gameOpen = false; sfxPlay(SFX_TAP); return; }
  uint8_t lane = x < 183 ? 0 : (x < 283 ? 1 : 2);
  if (lane == lanes.lane) {
    if (lanesShield(lanes)) sfxPlay(SFX_MEMO_STEP);
  } else if (lanesMoveTo(lanes, lane)) {
    sfxPlay(SFX_TAP);
  }
}

// Horizontal drag while a finger is down: one lane per swipe, without waiting for release.
void lanesSwipeStep(int dx) {
  if (gameOverUntil) return;
  if (lanesMove(lanes, dx > 0 ? 1 : -1)) sfxPlay(SFX_TAP);
}

void drawGamePet(int cx, int groundY, uint8_t act, uint8_t maxS) {
  if (pmd.loaded) {
    if (!pmd.has(act)) act = PMD_IDLE;
    drawPmdAct(act, cx, groundY, millis(), true, false, maxS);
  } else if (mon.loaded) {
    int s = (mon.h * 2 > 130) ? 1 : 2;
    int w = mon.w * s, h = mon.h * s;
    uint16_t fm = mon.frameMs ? mon.frameMs : 100;
    uint16_t fi = (millis() / fm) % mon.frames;
    const uint8_t *fr = mon.data + (uint32_t)fi * mon.w * mon.h;
    int px = cx - w / 2, py = groundY - h;
    for (int r = 0; r < mon.h; r++)
      for (int c = 0; c < mon.w; c++) {
        uint8_t idx = fr[r * mon.w + c];
        if (idx == 0xFF) continue;
        gfx->fillRect(px + c * s, py + r * s, s, s, mon.pal[idx]);
      }
  }
}

void drawGameHud(uint16_t ink, uint16_t record) {
  char buf[8];
  snprintf(buf, sizeof(buf), "%u", gameScore);
  gfx->setTextColor(ink);
  gfx->setTextSize(4);
  gfx->setCursor(CX - strlen(buf) * 12, 26);
  gfx->print(buf);
  char rec[12];
  snprintf(rec, sizeof(rec), T(S_REC_FMT), record);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(rec) * 6, 66);
  gfx->print(rec);
}

void renderLanesGame() {
  uint32_t now = millis();
  if (gameOverUntil) {
    drawGameResult(T(S_RECORD_FMT), pet.laneHi, S_SPD_GAIN_FMT);
    return;
  }
  uint32_t dt = now - gameTickAt;
  gameTickAt = now;
  if (dt > 120) dt = 120;
  uint8_t ev = lanesStep(lanes, dt);
  if (ev) {
    laneFx = ev;
    laneFxAt = now;
    if (ev & LANE_EV_CRASH) sfxPlay(SFX_MINIGAME_BAD);
    else if (ev & LANE_EV_PARRY) sfxPlay(SFX_EFFECTIVE);
    else if (ev & LANE_EV_BLOCK) sfxPlay(SFX_MINIGAME_OK);
  }
  gameScore = lanes.score > 255 ? 255 : (uint8_t)lanes.score;
  if (lanes.done) {
    finishLanesGame();
    return;
  }
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  drawGameHud(ink, pet.laneHi);
  int bw = 240;
  int fw = (int)((uint32_t)bw * (LANES_ROUND_MS - lanes.elapsedMs) / LANES_ROUND_MS);
  gfx->fillRoundRect(CX - bw / 2, 88, bw, 8, 4, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(CX - bw / 2, 88, fw, 8, 4, UI_BAR_OK);

  // lane dividers scroll with the game speed
  int off = (int)((uint32_t)lanes.elapsedMs * lanesSpeed(lanes.elapsedMs) / 1000 % 28);
  for (int d = 0; d < 2; d++)
    for (int y = 104 + off - 28; y < 372; y += 28) {
      int y0 = y < 104 ? 104 : y, y1 = y + 14 > 372 ? 372 : y + 14;
      if (y1 > y0) gfx->fillRect(183 + d * 100 - 1, y0, 3, y1 - y0, UI_TRACK);
    }
  for (uint8_t i = 0; i < LANES_MAX_ROWS; i++) {
    const LaneRow &row = lanes.rows[i];
    if (!row.active) continue;
    int y = row.yq >> 8;
    if (y > LANES_HIT_Y + 30) continue;  // past the pet
    for (uint8_t l = 0; l < LANES_COUNT; l++) {
      if (!(row.mask & (1u << l))) continue;
      gfx->fillRoundRect(LANE_X[l] - 30, y - 22, 60, 40, 12, 0x7B5C);
      gfx->fillRoundRect(LANE_X[l] - 22, y - 16, 28, 12, 6, 0xAD75);
      gfx->drawRoundRect(LANE_X[l] - 30, y - 22, 60, 40, 12, ink);
    }
  }

  int px = LANE_X[lanes.lane];
  bool stunned = lanesStunned(lanes);
  if (!stunned || ((now / 120) & 1)) drawGamePet(px, 394, stunned && pmd.has(PMD_HURT) ? PMD_HURT : PMD_IDLE, 3);
  if (lanesShieldUp(lanes)) {
    bool parry = lanes.shieldAgeMs <= LANES_PARRY_MS;
    for (int r = 52; r < 56; r++) gfx->drawCircle(px, 352, r, parry ? UI_BAR_WARN : 0x4C98);
  }
  if (stunned)
    for (int k = 0; k < 3; k++) {
      float a = now * 0.012f + k * 2.1f;
      gfx->fillCircle(px + (int)(cosf(a) * 28), 298 + (int)(sinf(a) * 7), 5, UI_BAR_WARN);
    }
  if (laneFx && now - laneFxAt < 600) {
    const char *msg = (laneFx & LANE_EV_CRASH) ? T(S_LANE_OUCH) : ((laneFx & LANE_EV_PARRY) ? T(S_LANE_PARRY) : nullptr);
    if (msg) {
      gfx->setTextColor((laneFx & LANE_EV_CRASH) ? UI_BAR_BAD : UI_BAR_OK);
      gfx->setTextSize(3);
      gfx->setCursor(CX - strlen(msg) * 9, 128);
      gfx->print(msg);
    }
  }
  gfx->setTextSize(2);
  gfx->setTextColor(lanes.cooldownMs ? UI_TRACK : ink);
  gfx->setCursor(CX - strlen(T(S_LANE_SHIELD)) * 6, 416);
  gfx->print(T(S_LANE_SHIELD));
  drawGameCloseChip();
  flushStampedFrame();
}

// ---------- fishing minigame (gameMode 6): cast, wait for the bite, tap fast ----------

void finishFishGame() {
  gameScore = fish.score > 255 ? 255 : (uint8_t)fish.score;
  gameNewHi = (gameScore > pet.fishHi);
  gameGain = pet.applyFishResult(gameScore);
  sfxPlay(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
  gameOverUntil = millis() + GAME_RESULT_MS;
}

void fishResultSound(uint8_t result) {
  switch (result) {
    case FISHRES_RARE: sfxPlay(SFX_MEDAL); break;
    case FISHRES_MEDIUM: sfxPlay(SFX_EFFECTIVE); break;
    case FISHRES_SMALL: sfxPlay(SFX_MINIGAME_OK); break;
    default: sfxPlay(SFX_MINIGAME_BAD); break;
  }
}

// Brings the fishing logic up to now; true when the bite started in this step.
bool fishAdvance() {
  uint32_t now = millis();
  uint32_t dt = now - gameTickAt;
  gameTickAt = now;
  bool bite = fishStep(fish, dt);
  if (bite) sfxPlay(SFX_EVENT_SPARKLE);
  return bite;
}

void fishGameTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  if (gameCloseHit(y)) { gameOpen = false; sfxPlay(SFX_TAP); return; }
  fishAdvance();
  uint8_t before = fish.phase;
  fishTap(fish);
  if (before == FISH_IDLE && fish.phase == FISH_WAIT) sfxPlay(SFX_BALL_BOUNCE);
  else if (before != fish.phase && fish.phase == FISH_RESULT) fishResultSound(fish.result);
}

void drawFishShape(int cx, int cy, int scale, uint16_t col) {
  gfx->fillCircle(cx, cy, 8 * scale, col);
  gfx->fillTriangle(cx + 6 * scale, cy, cx + 15 * scale, cy - 7 * scale, cx + 15 * scale, cy + 7 * scale, col);
  gfx->fillCircle(cx - 3 * scale, cy - scale * 2, scale + 1, UI_INK);
}

void renderFishGame() {
  uint32_t now = millis();
  if (gameOverUntil) {
    drawGameResult(T(S_RECORD_FMT), pet.fishHi, S_DEF_GAIN_FMT);
    return;
  }
  uint8_t before = fish.phase;
  fishAdvance();
  if (before == FISH_BITE && fish.phase == FISH_RESULT) fishResultSound(fish.result);  // the fish got away
  gameScore = fish.score > 255 ? 255 : (uint8_t)fish.score;
  if (fish.phase == FISH_DONE) {
    finishFishGame();
    return;
  }
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  drawGameHud(ink, pet.fishHi);
  char cast[16];
  snprintf(cast, sizeof(cast), T(S_FISH_CAST_FMT), fish.casts, FISH_CASTS);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(cast) * 6, 90);
  gfx->print(cast);

  const uint16_t water = night ? 0x2B2F : 0x4C98;
  gfx->fillRoundRect(60, 214, 346, 130, 40, water);
  gfx->drawRoundRect(60, 214, 346, 130, 40, ink);
  int fx = 300, fy = 262;
  bool biting = fish.phase == FISH_BITE;
  if (fish.phase == FISH_WAIT) fy += (int)(sinf(now * 0.006f) * 3);
  if (biting) fy += 14 + (int)(sinf(now * 0.04f) * 3);
  if (fish.phase == FISH_WAIT || biting) {
    gfx->drawLine(196, 302, fx, fy - 40, ink);  // line from the rod tip down to the float
    gfx->drawLine(fx, fy - 40, fx, fy, ink);
    gfx->fillCircle(fx, fy, 9, UI_BAR_BAD);
    gfx->fillCircle(fx, fy + 4, 5, UI_WHITE);
    gfx->drawCircle(fx, fy + 10, 14 + (int)((now / 60) % 8), UI_WHITE);
  }
  gfx->drawLine(150, 330, 196, 302, ink);  // rod
  drawGamePet(130, 394, PMD_IDLE, 3);

  const char *msg = nullptr;
  uint16_t msgCol = ink;
  char tmp[24];
  switch (fish.phase) {
    case FISH_IDLE: msg = T(S_FISH_CAST); break;
    case FISH_WAIT: msg = T(S_FISH_WAIT); msgCol = UI_TRACK; break;
    case FISH_BITE: msg = T(S_FISH_BITE); msgCol = UI_BAR_BAD; break;
    case FISH_RESULT:
      if (fish.result == FISHRES_EARLY) { msg = T(S_FISH_EARLY); msgCol = UI_BAR_BAD; }
      else if (fish.result == FISHRES_AWAY) { msg = T(S_FISH_AWAY); msgCol = UI_BAR_BAD; }
      else {
        const StrId names[3] = { S_FISH_SMALL, S_FISH_MEDIUM, S_FISH_RARE };
        snprintf(tmp, sizeof(tmp), "%s +%u", T(names[fish.result - FISHRES_SMALL]), fishPoints(fish.result));
        msg = tmp;
        msgCol = UI_BAR_OK;
      }
      break;
  }
  if (msg) {
    gfx->setTextColor(msgCol);
    gfx->setTextSize(3);
    gfx->setCursor(CX - strlen(msg) * 9, 128);
    gfx->print(msg);
  }
  if (fish.phase == FISH_RESULT && fish.result >= FISHRES_SMALL) {
    static const uint16_t fishCol[3] = { 0xAD55, UI_BAR_WARN, 0xFEA0 };
    int sc = fish.result - FISHRES_SMALL + 2;
    drawFishShape(fx - 20, 250, sc, fishCol[fish.result - FISHRES_SMALL]);
  }
  if (biting) {
    int bw = 240;
    int fw = (int)((uint32_t)bw * (FISH_REACT_WINDOW_MS - (fish.phaseMs > FISH_REACT_WINDOW_MS ? FISH_REACT_WINDOW_MS : fish.phaseMs)) / FISH_REACT_WINDOW_MS);
    gfx->fillRoundRect(CX - bw / 2, 358, bw, 10, 4, UI_TRACK);
    if (fw > 2) gfx->fillRoundRect(CX - bw / 2, 358, fw, 10, 4, UI_BAR_WARN);
    gfx->setTextColor(UI_BAR_BAD);
    gfx->setTextSize(6);
    gfx->setCursor(104, 250);
    gfx->print("!");
  }
  drawGameCloseChip();
  flushStampedFrame();
}

// ---------- tilt minigame (gameMode 7): roll the ball into the goal, avoid the holes ----------

void finishTiltGame() {
  gameScore = tilt.score > 255 ? 255 : (uint8_t)tilt.score;
  gameNewHi = (gameScore > pet.tiltHi);
  gameGain = pet.applyTiltResult(gameScore);
  sfxPlay(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
  gameOverUntil = millis() + GAME_RESULT_MS;
}

void renderTiltGame() {
  uint32_t now = millis();
  if (gameOverUntil) {
    drawGameResult(T(S_RECORD_FMT), pet.tiltHi, S_ATK_GAIN_FMT);
    return;
  }
  uint32_t dt = now - gameTickAt;
  gameTickAt = now;
  if (dt > 120) dt = 120;
  float ax, ay, tx = 0, ty = 0;
  bool useImu = imuAccel(now, &ax, &ay);
  tiltUseImu = useImu;
  bool calibrating = tiltCal.active;
  uint8_t ev = 0;
  if (calibrating) {
    // ball frozen, round timer paused
    if (tiltCalibFeed(tiltCal, dt, useImu, ax, ay)) {
      calibrating = false;
      tilt.vx = tilt.vy = tilt.fx = tilt.fy = 0;
    }
  } else {
    if (useImu) {
      float rx, ry;
      tiltRelative(tiltCal, ax, ay, &rx, &ry);
      tiltAxisMap(rx, ry, &tx, &ty);
    } else if (tiltTouchOn) tiltFromDrag(tiltTouchX - TILT_CX, tiltTouchY - TILT_CY, &tx, &ty);
    ev = tiltStep(tilt, dt, tx, ty);
  }
  if (ev) {
    tiltFx = ev;
    tiltFxAt = now;
    sfxPlay((ev & TILT_EV_HOLE) ? SFX_MINIGAME_BAD : SFX_MINIGAME_OK);
  }
  gameScore = tilt.score > 255 ? 255 : (uint8_t)tilt.score;
  if (tilt.done) {
    finishTiltGame();
    return;
  }
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  drawGameHud(ink, pet.tiltHi);
  int bw = 200;
  int fw = (int)((uint32_t)bw * (TILT_ROUND_MS - (tilt.elapsedMs > TILT_ROUND_MS ? TILT_ROUND_MS : tilt.elapsedMs)) / TILT_ROUND_MS);
  gfx->fillRoundRect(CX - bw / 2, 82, bw, 6, 3, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(CX - bw / 2, 82, fw, 6, 3, UI_BAR_OK);

  gfx->fillCircle(TILT_CX, TILT_CY, TILT_PLATE_R, night ? C565(0x4a, 0x44, 0x5a) : C565(0xb8, 0x9c, 0x6e));
  gfx->drawCircle(TILT_CX, TILT_CY, TILT_PLATE_R, ink);
  gfx->drawCircle(TILT_CX, TILT_CY, TILT_PLATE_R - 1, ink);
  for (uint8_t h = 0; h < tilt.holeCount; h++) {
    gfx->fillCircle(tilt.holes[h].x, tilt.holes[h].y, TILT_HOLE_R, 0x0841);
    gfx->drawCircle(tilt.holes[h].x, tilt.holes[h].y, TILT_HOLE_R, ink);
  }
  for (int r = TILT_GOAL_R - 3; r <= TILT_GOAL_R; r++) gfx->drawCircle(tilt.goalX, tilt.goalY, r, UI_BAR_OK);
  gfx->fillCircle(tilt.goalX, tilt.goalY, 6, UI_BAR_OK);
  if (!tilt.respawnMs || ((now / 100) & 1)) {
    gfx->fillCircle((int)tilt.px + 3, (int)tilt.py + 4, TILT_BALL_R, 0x2104);
    gfx->fillCircle((int)tilt.px, (int)tilt.py, TILT_BALL_R, UI_BAR_BAD);
    gfx->fillCircle((int)tilt.px - 4, (int)tilt.py - 4, 4, UI_WHITE);
  }
  if (calibrating) {
    uint8_t pct = tiltCalibPercent(tiltCal);
    const int ringR = 76, dots = 24;
    gfx->fillCircle(TILT_CX, TILT_CY, ringR + 10, night ? C565(0x2a, 0x26, 0x38) : C565(0xe8, 0xd8, 0xb0));
    for (int i = 0; i < dots; i++) {
      float a = (float)i * 6.2831853f / dots - 1.5707963f;
      int dx = TILT_CX + (int)(cosf(a) * ringR), dy = TILT_CY + (int)(sinf(a) * ringR);
      if (i * 100 < pct * dots) gfx->fillCircle(dx, dy, 5, UI_BAR_OK);
      else gfx->drawCircle(dx, dy, 4, UI_TRACK);
    }
    gfx->setTextSize(2);
    gfx->setTextColor(ink);
    gfx->setCursor(TILT_CX - (int)strlen(T(S_TILT_HOLD)) * 6, TILT_CY - 7);
    gfx->print(T(S_TILT_HOLD));
  }
  if (tiltFx && now - tiltFxAt < 500) {
    gfx->setTextColor((tiltFx & TILT_EV_HOLE) ? UI_BAR_BAD : UI_BAR_OK);
    gfx->setTextSize(3);
    const char *msg = (tiltFx & TILT_EV_HOLE) ? "X" : "+1";
    gfx->setCursor(CX - strlen(msg) * 9, 104);
    gfx->print(msg);
  }
  if (!useImu) {
    if (tiltTouchOn) gfx->drawCircle(tiltTouchX, tiltTouchY, 16, ink);
    gfx->setTextSize(2);
    gfx->setTextColor(ink);
    gfx->setCursor(CX - strlen(T(S_TILT_DRAG)) * 6, 420);
    gfx->print(T(S_TILT_DRAG));
  } else if (!calibrating) {
    gfx->setTextSize(2);
    gfx->setTextColor(ink);
    gfx->setCursor(CX - (int)strlen(T(S_TILT_RECENTER)) * 6, 420);
    gfx->print(T(S_TILT_RECENTER));
  }
  drawGameCloseChip();
  flushStampedFrame();
}

// ---------- rhythm minigame (gameMode 8): tap the lane when the note reaches the line ----------

#define RHY_TOP_Y 112
#define RHY_LINE_Y 322

void finishRhythmGame() {
  gameScore = rhythm.score > 255 ? 255 : (uint8_t)rhythm.score;
  gameNewHi = (gameScore > pet.rhythmHi);
  gameGain = pet.applyRhythmResult(gameScore);
  sfxPlay(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
  gameOverUntil = millis() + GAME_RESULT_MS;
}

// The judgement uses the time of the touch event, not the frame time.
void rhythmGameTap(int16_t x, int16_t y) {
  if (gameOverUntil) return;
  if (gameCloseHit(y)) { gameOpen = false; sfxPlay(SFX_TAP); return; }
  uint8_t lane = x < 183 ? 0 : (x < 283 ? 1 : 2);
  uint8_t j = rhythmTap(rhythm, lane, millis() - rhythmStartMs);
  if (j != RHY_NONE) sfxPlay((uint8_t)(SFX_MEMO_PAD_0 + lane));
}

void renderRhythmGame() {
  uint32_t now = millis();
  if (gameOverUntil) {
    drawGameResult(T(S_RECORD_FMT), pet.rhythmHi, S_SPD_GAIN_FMT);
    return;
  }
  uint32_t t = now - rhythmStartMs;
  if (rhythmStep(rhythm, t)) sfxPlay(SFX_MINIGAME_BAD);
  gameScore = rhythm.score > 255 ? 255 : (uint8_t)rhythm.score;
  if (rhythm.done) {
    finishRhythmGame();
    return;
  }
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  drawGameHud(ink, pet.rhythmHi);
  if (rhythm.combo >= 2) {
    char cb[16];
    snprintf(cb, sizeof(cb), T(S_RHY_COMBO_FMT), rhythm.combo);
    gfx->setTextSize(2);
    gfx->setTextColor(UI_BAR_WARN);
    gfx->setCursor(CX - strlen(cb) * 6, 90);
    gfx->print(cb);
    if (rhythmMultiplier(rhythm.combo) > 1) {
      gfx->print(" x");
      gfx->print((int)rhythmMultiplier(rhythm.combo));
    }
  }
  const uint16_t laneCol[RHY_LANES] = { UI_BAR_BAD, UI_BAR_WARN, 0x4C98 };
  for (int l = 0; l < RHY_LANES; l++) {
    gfx->drawRoundRect(LANE_X[l] - 46, RHY_TOP_Y - 8, 92, RHY_LINE_Y - RHY_TOP_Y + 40, 10, UI_TRACK);
    gfx->drawCircle(LANE_X[l], RHY_LINE_Y, 30, laneCol[l]);
    gfx->drawCircle(LANE_X[l], RHY_LINE_Y, 29, laneCol[l]);
  }
  gfx->fillRect(LANE_X[0] - 46, RHY_LINE_Y - 2, LANE_X[2] - LANE_X[0] + 92, 4, ink);
  for (uint8_t i = 0; i < rhythm.count; i++) {
    const RhyNote &n = rhythm.notes[i];
    if (n.state != RHY_PENDING) continue;
    int32_t ahead = (int32_t)n.dueMs - (int32_t)t;
    if (ahead > RHY_FALL_MS) break;  // notes are sorted by time
    int y = RHY_LINE_Y - (int)((int64_t)ahead * (RHY_LINE_Y - RHY_TOP_Y) / RHY_FALL_MS);
    gfx->fillCircle(LANE_X[n.lane], y, 24, laneCol[n.lane]);
    gfx->drawCircle(LANE_X[n.lane], y, 24, ink);
    gfx->fillCircle(LANE_X[n.lane] - 7, y - 7, 5, UI_WHITE);
  }
  if (rhythm.lastJudge && t - rhythm.lastJudgeMs < 450) {
    const char *msg = rhythm.lastJudge == RHY_J_PERFECT ? T(S_RHY_PERFECT) : (rhythm.lastJudge == RHY_J_GOOD ? T(S_RHY_GOOD) : T(S_RHY_MISS));
    gfx->setTextColor(rhythm.lastJudge == RHY_J_PERFECT ? UI_BAR_WARN : (rhythm.lastJudge == RHY_J_GOOD ? UI_BAR_OK : UI_BAR_BAD));
    gfx->setTextSize(3);
    gfx->setCursor(CX - strlen(msg) * 9, 124);
    gfx->print(msg);
    if (rhythm.lastJudge != RHY_J_MISS) gfx->fillCircle(LANE_X[rhythm.lastLane], RHY_LINE_Y, 24, UI_WHITE);
  }
  drawGamePet(CX, 410, rhythm.combo >= 10 && pmd.has(PMD_HOP) ? PMD_HOP : PMD_IDLE, 2);
  drawGameCloseChip();
  flushStampedFrame();
}

void stepGame() {
  float grav = 1.14f + gameScore * 0.046f;
  if (gameScore >= 5) grav += 0.14f;
  if (gameScore >= 12) grav += 0.18f;
  if (grav > 2.10f) grav = 2.10f;
  ballVX += sinf((millis() + gameScore * 97) * 0.018f) * 0.11f;
  if (random(100) < 7) ballVX += ((int)random(7) - 3) * 0.22f;
  ballVY += grav;
  ballX += ballVX;
  ballY += ballVY;
  // rebote en la pared circular
  float dx = ballX - CX, dy = ballY - CY;
  float d = sqrtf(dx * dx + dy * dy);
  if (d > 205) {
    float nx = dx / d, ny = dy / d;
    float dot = ballVX * nx + ballVY * ny;
    if (dot > 0) {
      ballVX = (ballVX - 2 * dot * nx) * 1.05f;
      ballVY = (ballVY - 2 * dot * ny) * 0.88f;
      ballVX += ((int)random(9) - 4) * 0.18f;
      sfxPlay(SFX_BALL_BOUNCE);
    }
    ballX = CX + nx * 205;
    ballY = CY + ny * 205;
  }
  if (ballY > 384) {  // al suelo
    if (++gameMisses >= 3) {
      gameNewHi = (gameScore > pet.gameHi);
      pet.playResult(gameScore);  // actualiza el record y da felicidad
      sfxPlay(gameNewHi && gameScore > 0 ? SFX_MEDAL : SFX_LEVEL);
      gameOverUntil = millis() + GAME_RESULT_MS;
    } else {
      respawnBall();
      sfxPlay(SFX_BALL_MISS);
    }
  }
  // el bicho la sigue por abajo
  float chase = (ballX - gamePetX) * 0.12f;
  if (chase > 7) chase = 7;
  if (chase < -7) chase = -7;
  gamePetX += chase;
}

// ---------- saco de entrenamiento (entrena la fuerza) ----------

void startSack() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony) return;
  sackOpen = true;
  sackUntil = millis() + 10000;
  sackOverUntil = 0;
  sackHits = 0;
  sackShake = 0;
  sackNewHi = false;
  sfxPlay(SFX_GAME_START);
}

void sackTap() {
  if (deadlineReached(millis(), sackUntil)) return;  // ya termino el tiempo
  sackHits++;
  sackShake = 16;  // sacude el saco
  if ((sackHits & 1) == 1) sfxPlay(SFX_PLAY);
}

void drawGameScene();  // prototipo (definida mas abajo)
const char *battleTypeName(uint8_t type);
uint16_t battleTypeColor(uint8_t type);

void renderSack() {
  uint32_t now = millis();
  drawGameScene();  // fondo del habitat
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;

  // pantalla de resultado
  if (sackOverUntil) {
    if (deadlineReached(now, sackOverUntil)) { sackOpen = false; return; }
    char b[20];
    snprintf(b, sizeof(b), T(S_HITS_FMT), sackHits);
    gfx->setTextColor(ink);
    gfx->setTextSize(4);
    gfx->setCursor(CX - strlen(b) * 12, 150);
    gfx->print(b);
    char g[18];
    snprintf(g, sizeof(g), T(S_STR_GAIN_FMT), sackGain);
    gfx->setTextColor(UI_BAR_BAD);
    gfx->setTextSize(3);
    gfx->setCursor(CX - strlen(g) * 9, 210);
    gfx->print(g);
    gfx->setTextSize(2);
    if (sackNewHi && sackHits > 0) {
      gfx->setTextColor(UI_BAR_WARN);
      gfx->setCursor(CX - strlen(T(S_NEW_RECORD)) * 6, 256);
      gfx->print(T(S_NEW_RECORD));
    } else {
      char r[18];
      snprintf(r, sizeof(r), T(S_RECORD_FMT), pet.strHi);
      gfx->setTextColor(ink);
      gfx->setCursor(CX - strlen(r) * 6, 256);
      gfx->print(r);
    }
    flushStampedFrame();
    return;
  }

  // se acabaron los 10 s: aplicar entrenamiento
  if (deadlineReached(now, sackUntil)) {
    sackNewHi = (sackHits > pet.strHi);
    sackGain = pet.trainStrength(sackHits);
    sfxPlay(sackNewHi ? SFX_MEDAL : SFX_PLAY);
    sackOverUntil = now + SACK_RESULT_MS;
    flushStampedFrame();
    return;
  }

  // aporreo activo
  sackShake *= 0.84f;
  int off = (int)(sackShake * sinf(now * 0.05f));
  int sx = CX + off, top = 86, sy = 150;
  gfx->fillRect(CX - 3, 56, 6, top - 56, ink);          // gancho/cuerda
  gfx->fillRect(sx - 4, top - 30, 8, 34, ink);          // cadena
  gfx->fillRoundRect(sx - 42, top, 84, 150, 26, C565(0xb5, 0x3a, 0x3a));  // saco
  gfx->fillRoundRect(sx - 42, top, 84, 22, 18, C565(0x7e, 0x28, 0x28));   // tapa
  gfx->drawRoundRect(sx - 42, top, 84, 150, 26, ink);
  gfx->fillRect(sx - 42, top + 70, 84, 4, C565(0x7e, 0x28, 0x28));        // costura

  // contador de golpes
  char buf[8];
  snprintf(buf, sizeof(buf), "%u", sackHits);
  gfx->setTextColor(ink);
  gfx->setTextSize(6);
  gfx->setCursor(CX - strlen(buf) * 18, 268);
  gfx->print(buf);

  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_HIT_FAST)) * 6, 322);
  gfx->print(T(S_HIT_FAST));

  // barra de tiempo
  uint32_t left = sackUntil - now;
  int bw = 280, fw = (int)((uint32_t)bw * left / 10000);
  gfx->fillRoundRect(CX - bw / 2, 350, bw, 16, 5, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(CX - bw / 2, 350, fw, 16, 5, UI_BAR_OK);

  drawGameCloseChip();
  flushStampedFrame();
}

// fondo del minijuego: hatibat del bicho (cielo por hora + suelo del bioma)
void drawGameScene() {
  int hh = sceneHour();
  bool night = hh < 6 || hh >= 20;
  uint16_t top, bot;
  if (night)       { top = C565(0x0c, 0x12, 0x24); bot = C565(0x1e, 0x26, 0x46); }
  else if (hh < 8) { top = C565(0xd1, 0x6a, 0x86); bot = C565(0xf3, 0xb8, 0x7c); }
  else if (hh < 18){ top = C565(0x8f, 0xc8, 0xea); bot = C565(0xdc, 0xee, 0xe6); }
  else             { top = C565(0xc7, 0x5a, 0x4a); bot = C565(0xf0, 0xae, 0x64); }
  int hor = 376;
  for (int y = 0; y < hor; y += 8)
    gfx->fillRect(0, y, 466, 8, lerp565(top, bot, y, hor));
  if (night)
    for (auto &st : STARS) gfx->fillRect(st[0], st[1], 4, 4, UI_WHITE);
  uint8_t bio = pet.isEgg() ? 0 : DEX_TBL[pet.speciesId].biome;
  uint16_t soil = BIOME_SOIL[bio < 7 ? bio : 0];
  if (night) soil = lerp565(soil, C565(0x16, 0x1c, 0x30), 9, 16);
  gfx->fillRect(0, hor, 466, 466 - hor, soil);
}

void drawGameResult(const char *recordFmt, uint16_t record, StrId gainFmt) {
  drawGameScene();
  if (deadlineReached(millis(), gameOverUntil)) {
    gameOpen = false;
    return;
  }
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  char buf[22];
  snprintf(buf, sizeof(buf), T(S_SCORE_FMT), gameScore);
  gfx->setTextColor(ink);
  gfx->setTextSize(4);
  gfx->setCursor(CX - strlen(buf) * 12, 148);
  gfx->print(buf);
  char gain[18];
  snprintf(gain, sizeof(gain), T(gainFmt), gameGain);
  gfx->setTextColor(gainFmt == S_DEF_GAIN_FMT ? 0x4C98 : (gainFmt == S_HYG_GAIN_FMT ? UI_BAR_OK : UI_BAR_WARN));
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(gain) * 9, 204);
  gfx->print(gain);
  gfx->setTextSize(2);
  if (gameNewHi && gameScore > 0) {
    gfx->setTextColor(UI_BAR_WARN);
    gfx->setCursor(CX - strlen(T(S_NEW_RECORD)) * 6, 256);
    gfx->print(T(S_NEW_RECORD));
  } else {
    char rec[20];
    snprintf(rec, sizeof(rec), recordFmt, record);
    gfx->setTextColor(ink);
    gfx->setCursor(CX - strlen(rec) * 6, 256);
    gfx->print(rec);
  }
  flushStampedFrame();
}

void renderCatchGame() {
  uint32_t now = millis();
  if (gameOverUntil) {
    drawGameResult(T(S_RECORD_FMT), pet.catchHi, S_SPD_GAIN_FMT);
    return;
  }
  if (deadlineReached(now, catchUntil) || gameMisses >= 3) {
    finishCatchGame();
    return;
  }
  if (deadlineReached(now, catchTargetUntil)) {
    if (++gameMisses >= 3) {
      finishCatchGame();
      return;
    }
    spawnCatchTarget();
  }
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  gfx->setTextColor(ink);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_CATCH_TITLE)) * 9, 32);
  gfx->print(T(S_CATCH_TITLE));
  char score[16], rec[16];
  snprintf(score, sizeof(score), T(S_SCORE_FMT), gameScore);
  snprintf(rec, sizeof(rec), T(S_REC_FMT), pet.catchHi);
  gfx->setTextSize(2);
  gfx->setCursor(50, 78);
  gfx->print(score);
  gfx->setCursor(294, 78);
  gfx->print(rec);
  for (int i = 0; i < 3; i++) {
    if (i < 3 - gameMisses) gfx->fillCircle(180 + i * 28, 104, 6, UI_BAR_BAD);
    else gfx->drawCircle(180 + i * 28, 104, 6, UI_TRACK);
  }
  const char *const *icon = catchIcon == 0 ? SPR_ICON_FOOD : (catchIcon == 1 ? SPR_ICON_BERRY_B : SPR_ICON_BERRY_G);
  gfx->fillCircle(catchX, catchY, 34, UI_WHITE);
  gfx->drawCircle(catchX, catchY, 36, UI_BAR_WARN);
  drawMap(icon, 16, catchX - 24, catchY - 24, 3, false);
  int bw = 280;
  int fw = (int)((uint32_t)bw * (catchUntil - now) / 20000);
  if (fw < 0) fw = 0;
  gfx->fillRoundRect(CX - bw / 2, 362, bw, 16, 5, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(CX - bw / 2, 362, fw, 16, 5, UI_BAR_OK);
  uint32_t ht = millis() - hitTime;
  if (hitTime && ht < 220) gfx->drawCircle((int)hitX, (int)hitY, 42 + ht / 8, UI_BAR_WARN);
  drawGameCloseChip();
  flushStampedFrame();
}

void stepMemoGame() {
  uint32_t now = millis();
  if (memoFailUntil) {
    if (deadlineReached(now, memoFailUntil)) {
      memoFailUntil = 0;
      memoHintPad = -1;
      finishMemoGame();
    }
    return;
  }
  if (!memoShowing || deadlineActive(now, memoNextAt)) return;
  if (memoActivePad >= 0) {
    memoActivePad = -1;
    memoShow++;
    if (memoShow >= memoLen) {
      memoShowing = false;
      memoInput = 0;
      memoTurnUntil = now + 520;
    } else {
      memoNextAt = now + 150;
    }
    return;
  }
  memoActivePad = memoSeq[memoShow];
  memoPadSound((uint8_t)memoActivePad);
  memoNextAt = now + 480;
}

void renderMemoGame() {
  if (gameOverUntil) {
    drawGameResult(T(S_RECORD_FMT), pet.memoHi, S_DEF_GAIN_FMT);
    return;
  }
  stepMemoGame();
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  char roundBuf[18], rec[16];
  snprintf(roundBuf, sizeof(roundBuf), T(S_ROUND_FMT), memoRounds + 1);
  snprintf(rec, sizeof(rec), T(S_REC_FMT), pet.memoHi);
  gfx->setTextColor(ink);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_GAME_MEMO)) * 9, 34);
  gfx->print(T(S_GAME_MEMO));
  gfx->setTextSize(2);
  gfx->setCursor(60, 82);
  gfx->print(roundBuf);
  gfx->setCursor(310, 82);
  gfx->print(rec);
  const int16_t px[4] = { 142, 324, 142, 324 };
  const int16_t py[4] = { 164, 164, 318, 318 };
  const uint16_t col[4] = { UI_BAR_BAD, UI_BAR_WARN, 0x4C98, UI_BAR_OK };
  int active = memoShowing ? memoActivePad : (memoFailUntil ? memoHintPad : -1);
  for (int i = 0; i < 4; i++) {
    uint16_t fill = i == active ? lerp565(col[i], UI_WHITE, 5, 8) : col[i];
    gfx->fillCircle(px[i], py[i], 48, fill);
    gfx->drawCircle(px[i], py[i], 52, ink);
    if (i == active) {
      int pulse = 56 + (int)((millis() / 70) % 5);
      gfx->drawCircle(px[i], py[i], pulse, col[i]);
    }
    if (i == memoFlashPad && deadlineActive(millis(), memoFlashUntil)) {
      gfx->drawCircle(px[i], py[i], 60, memoFlashGood ? UI_BAR_OK : UI_BAR_BAD);
      gfx->drawCircle(px[i], py[i], 64, memoFlashGood ? UI_BAR_OK : UI_BAR_BAD);
    }
  }
  char phase[28];
  if (memoFailUntil) snprintf(phase, sizeof(phase), "%s", T(S_MEMO_WRONG));
  else if (memoShowing) snprintf(phase, sizeof(phase), "%s", T(S_MEMO_WATCH));
  else snprintf(phase, sizeof(phase), T(S_MEMO_TURN_FMT), memoInput + 1, memoLen);
  // Freier Streifen zwischen den oberen und unteren Pads: dadurch bleibt die
  // Anleitung auf dem runden Display klar lesbar und liegt nicht auf Farben.
  gfx->fillRoundRect(78, 230, 310, 24, 7, night ? UI_BG_NIGHT : UI_BG_DAY);
  gfx->drawRoundRect(78, 230, 310, 24, 7, ink);
  gfx->setTextColor(memoFailUntil ? UI_BAR_BAD : (memoShowing ? UI_BAR_WARN : UI_BAR_OK));
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(phase) * 6, 234);
  gfx->print(phase);
  drawGameCloseChip();
  flushStampedFrame();
}

void renderCleanGame() {
  uint32_t now = millis();
  if (gameOverUntil) {
    drawGameResult(T(S_RECORD_FMT), pet.cleanHi, S_HYG_GAIN_FMT);
    return;
  }
  if (deadlineReached(now, cleanUntil) || gameMisses >= 3) {
    finishCleanGame();
    return;
  }
  if (deadlineReached(now, cleanSpawnAt)) {
    if (cleanActive < 4) spawnCleanSpot();
    cleanSpawnAt = now + 720 - (gameScore > 12 ? 260 : gameScore * 20);
  }
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  gfx->setTextColor(ink);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_CLEAN_TITLE)) * 9, 32);
  gfx->print(T(S_CLEAN_TITLE));
  char score[16], rec[16];
  snprintf(score, sizeof(score), T(S_SCORE_FMT), gameScore);
  snprintf(rec, sizeof(rec), T(S_REC_FMT), pet.cleanHi);
  gfx->setTextSize(2);
  gfx->setCursor(50, 78);
  gfx->print(score);
  gfx->setCursor(294, 78);
  gfx->print(rec);
  for (int i = 0; i < 3; i++) {
    if (i < 3 - gameMisses) gfx->fillCircle(180 + i * 28, 104, 6, UI_BAR_BAD);
    else gfx->drawCircle(180 + i * 28, 104, 6, UI_TRACK);
  }
  for (uint8_t i = 0; i < 4; i++) {
    if (!cleanAlive[i]) continue;
    gfx->fillCircle(cleanX[i], cleanY[i], 26, C565(0x8a, 0x66, 0x45));
    gfx->drawCircle(cleanX[i], cleanY[i], 28, UI_INK);
    gfx->fillCircle(cleanX[i] - 8, cleanY[i] - 8, 5, C565(0x62, 0x45, 0x2e));
    gfx->fillCircle(cleanX[i] + 10, cleanY[i] + 4, 6, C565(0x62, 0x45, 0x2e));
  }
  int bw = 280;
  int fw = (int)((uint32_t)bw * (cleanUntil - now) / 18000);
  if (fw < 0) fw = 0;
  gfx->fillRoundRect(CX - bw / 2, 362, bw, 16, 5, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(CX - bw / 2, 362, fw, 16, 5, UI_BAR_OK);
  uint32_t ht = millis() - hitTime;
  if (hitTime && ht < 220) gfx->drawCircle((int)hitX, (int)hitY, 42 + ht / 8, UI_BAR_OK);
  drawGameCloseChip();
  flushStampedFrame();
}

void renderTypeGame() {
  uint32_t now = millis();
  if (gameOverUntil) {
    drawGameResult(T(S_RECORD_FMT), pet.typeHi, S_ATK_GAIN_FMT);
    return;
  }
  if (deadlineReached(now, typeUntil)) {
    if (++gameMisses >= 3) {
      finishTypeGame();
      return;
    }
    sfxPlay(SFX_MINIGAME_BAD);
    nextTypeQuestion();
  }
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  gfx->setTextColor(ink);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_TYPE_TITLE)) * 9, 32);
  gfx->print(T(S_TYPE_TITLE));
  char score[16], rec[16];
  snprintf(score, sizeof(score), T(S_SCORE_FMT), gameScore);
  snprintf(rec, sizeof(rec), T(S_REC_FMT), pet.typeHi);
  gfx->setTextSize(2);
  gfx->setCursor(50, 78);
  gfx->print(score);
  gfx->setCursor(294, 78);
  gfx->print(rec);
  for (int i = 0; i < 3; i++) {
    if (i < 3 - gameMisses) gfx->fillCircle(180 + i * 28, 104, 6, UI_BAR_BAD);
    else gfx->drawCircle(180 + i * 28, 104, 6, UI_TRACK);
  }

  const char *enemy = battleTypeName(typeEnemy);
  gfx->fillRoundRect(118, 126, 230, 54, 14, lerp565(battleTypeColor(typeEnemy), UI_WHITE, 4, 8));
  gfx->drawRoundRect(118, 126, 230, 54, 14, ink);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(enemy) * 9, 143);
  gfx->print(enemy);

  for (int i = 0; i < 3; i++) {
    int bx = 88;
    int by = 210 + i * 60;
    const char *label = battleTypeName(typeChoice[i]);
    gfx->fillRoundRect(bx, by, 290, 48, 12, lerp565(battleTypeColor(typeChoice[i]), UI_WHITE, 5, 8));
    gfx->drawRoundRect(bx, by, 290, 48, 12, ink);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(bx + (290 - (int)strlen(label) * 12) / 2, by + 17);
    gfx->print(label);
  }
  int bw = 280;
  int fw = (int)((uint32_t)bw * (typeUntil - now) / 4200);
  if (fw < 0) fw = 0;
  gfx->fillRoundRect(CX - bw / 2, 392, bw, 14, 5, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(CX - bw / 2, 392, fw, 14, 5, UI_BAR_OK);
  drawGameCloseChip();
  flushStampedFrame();
}

void renderGame() {
  // sin fillScreen(NEGRO): drawGameScene cubre los 466x466 completos. Si el
  // DMA del flush anterior aun lee el buffer, vera contenido valido (no negro
  // a medio pintar), que era el parpadeo a 25 fps.
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;

  if (gameMode == 1) {
    renderCatchGame();
    return;
  }
  if (gameMode == 2) {
    renderMemoGame();
    return;
  }
  if (gameMode == 3) {
    renderCleanGame();
    return;
  }
  if (gameMode == 4) {
    renderTypeGame();
    return;
  }
  if (gameMode == 5) {
    renderLanesGame();
    return;
  }
  if (gameMode == 7) {
    renderTiltGame();
    return;
  }
  if (gameMode == 8) {
    renderRhythmGame();
    return;
  }
  if (gameMode == 6) {
    renderFishGame();
    return;
  }

  if (gameOverUntil) {
    drawGameScene();
    if (deadlineReached(millis(), gameOverUntil)) {
      gameOpen = false;
      return;
    }
    char buf[22];
    snprintf(buf, sizeof(buf), T(S_SCORE_FMT), gameScore);
    gfx->setTextColor(ink);
    gfx->setTextSize(4);
    gfx->setCursor(CX - strlen(buf) * 12, 160);
    gfx->print(buf);
    gfx->setTextSize(2);
    if (gameNewHi && gameScore > 0) {
      gfx->setTextColor(UI_BAR_WARN);
      gfx->setCursor(CX - strlen(T(S_NEW_RECORD)) * 6, 214);
      gfx->print(T(S_NEW_RECORD));
    } else {
      char rec[20];
      snprintf(rec, sizeof(rec), T(S_RECORD_FMT), pet.gameHi);
      gfx->setTextColor(ink);
      gfx->setCursor(CX - strlen(rec) * 6, 214);
      gfx->print(rec);
    }
    const char *msg = gameScore >= 10 ? T(S_GREAT_JOY) : T(S_PLUS_JOY);
    gfx->setTextColor(ink);
    gfx->setCursor(CX - strlen(msg) * 6, 250);
    gfx->print(msg);
    flushStampedFrame();
    return;
  }

  drawGameScene();
  stepGame();

  // marcador, record y vidas
  char buf[8];
  snprintf(buf, sizeof(buf), "%u", gameScore);
  gfx->setTextColor(ink);
  gfx->setTextSize(4);
  gfx->setCursor(CX - strlen(buf) * 12, 30);
  gfx->print(buf);
  char rec[12];
  snprintf(rec, sizeof(rec), T(S_REC_FMT), pet.gameHi);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(rec) * 6, 76);
  gfx->print(rec);
  for (int i = 0; i < 3; i++) {
    if (i < 3 - gameMisses) gfx->fillCircle(180 + i * 28, 104, 6, UI_BAR_BAD);
    else gfx->drawCircle(180 + i * 28, 104, 6, UI_TRACK);
  }

  if (pmd.loaded) {
    uint8_t act = (ballX > gamePetX + 4) ? PMD_WALKR : (ballX < gamePetX - 4) ? PMD_WALKL : PMD_IDLE;
    if (!pmd.has(act)) act = PMD_IDLE;
    drawPmdAct(act, (int)gamePetX, 394, millis(), true, false, 3);
  } else if (mon.loaded) {
    int s = (mon.h * 2 > 130) ? 1 : 2;
    int w = mon.w * s, h = mon.h * s;
    uint16_t fm = mon.frameMs ? mon.frameMs : 100;
    uint16_t fi = (millis() / fm) % mon.frames;
    const uint8_t *fr = mon.data + (uint32_t)fi * mon.w * mon.h;
    int px = (int)gamePetX - w / 2, py = 394 - h;
    for (int r = 0; r < mon.h; r++)
      for (int c = 0; c < mon.w; c++) {
        uint8_t idx = fr[r * mon.w + c];
        if (idx == 0xFF) continue;
        gfx->fillRect(px + c * s, py + r * s, s, s, mon.pal[idx]);
      }
  }

  // anillo de impacto que se expande y desvanece (feedback suave del golpe)
  uint32_t ht = millis() - hitTime;
  if (hitTime && ht < 260) {
    int rad = 22 + (int)(ht / 6);
    gfx->drawCircle((int)hitX, (int)hitY, rad, C565(0xff, 0xe7, 0x9f));
    gfx->drawCircle((int)hitX, (int)hitY, rad - 2, C565(0xff, 0xd9, 0x8a));
  }

  // la pokeball
  drawMap(SPR_ICON_PLAY, 16, (int)ballX - 24, (int)ballY - 24, 3, false);

  drawGameCloseChip();
  flushStampedFrame();
}

// ---------- combate salvaje manual ----------

uint16_t battleHpFor(const BattleStats &stats) {
  return stats.hp ? stats.hp : (uint16_t)(30 + stats.level * 5 + stats.def);
}

BattleStats petBattleStats() {
  BattleStats stats = {};
  stats.level = pet.level();
  stats.atk = pet.atkStat();
  stats.def = pet.defStat();
  stats.spe = pet.speStat();
  stats.hp = 0;
  if (!pet.isEgg() && pet.speciesId >= 1 && pet.speciesId <= DEX_COUNT) {
    stats.type1 = DEX_TBL[pet.speciesId].type1;
    stats.type2 = DEX_TBL[pet.speciesId].type2;
  }
  return stats;
}

void scheduleNextWild(uint32_t now) {
  nextWildEligible = now + WILD_COOLDOWN_MS;
}

bool mainScreenReadyForWild() {
  if (screenOff || pet.awaitingStarter() || pet.isEgg() || pet.sleeping || pet.ceremony) return false;
  if (battleOpen || gameOpen || gameMenuOpen || sackOpen || cardOpen || galleryOpen || kbOpen || clockOpen || helpOpen || adventureOpen) return false;
  if (feedMenuUntil || confirmUntil || choiceKind || bathUntil || petEventUntil) return false;
  if (pet.evolving() || pet.wantEvolveButton() || pet.canRunawayNow() || pet.wantFarewellButton()) return false;
  return true;
}

void maybeOfferWildEncounter(uint32_t now) {
  if (nextWildEligible == 0) {
    scheduleNextWild(now);
    return;
  }
  if (wildPromptUntil) return;
  if (now - lastWildCheck < WILD_CHECK_MS) return;
  lastWildCheck = now;
  if (deadlineActive(now, nextWildEligible)) return;
  if (!mainScreenReadyForWild()) return;
  int16_t cand = pickWildSpecies((uint8_t)random(100), currentDayPhase());
  uint8_t phase = currentDayPhase();
  uint8_t chance = (phase == 3) ? 4 : (phase == 0 ? 7 : 8);
  if (phase == 3 && cand >= 1 && cand <= DEX_COUNT) {
    const DexEntry &d = DEX_TBL[cand];
    if (d.type1 == TYPE_GHOST || d.type2 == TYPE_GHOST ||
        d.type1 == TYPE_POISON || d.type2 == TYPE_POISON) chance = 8;
  }
  if ((uint8_t)random(100) >= chance) return;

  wildPromptDex = cand;
  wildPromptLevel = wildLevelFor(pet.level(), (uint8_t)random(100));
  wildPromptShiny = (random(4096) < pet.stepShinyChancePer4096());
  wildPromptUntil = now + WILD_PROMPT_MS;
  scheduleNextWild(now);
  sfxPlay(SFX_MENU);
}

void scheduleNextPetEvent(uint32_t now) {
  nextPetEventEligible = now + PET_EVENT_COOLDOWN_MS;
}

bool mainScreenReadyForPetEvent() {
  if (screenOff || pet.awaitingStarter() || pet.isEgg() || pet.sleeping || pet.ceremony) return false;
  if (battleOpen || gameOpen || gameMenuOpen || sackOpen || cardOpen || galleryOpen || kbOpen || clockOpen || helpOpen || adventureOpen) return false;
  if (feedMenuUntil || confirmUntil || choiceKind || bathUntil || wildPromptUntil) return false;
  if (pet.evolving() || pet.wantEvolveButton() || pet.canRunawayNow() || pet.wantFarewellButton()) return false;
  return true;
}

void maybeOfferPetEvent(uint32_t now) {
  if (nextPetEventEligible == 0) {
    scheduleNextPetEvent(now);
    return;
  }
  if (petEventUntil) {
    if (deadlineReached(now, petEventUntil)) petEventUntil = 0;
    return;
  }
  if (now - lastPetEventCheck < PET_EVENT_CHECK_MS) return;
  lastPetEventCheck = now;
  if (deadlineActive(now, nextPetEventEligible)) return;
  if (!mainScreenReadyForPetEvent()) return;
  uint8_t phase = currentDayPhase();
  uint8_t chance = (phase == 0) ? 14 : (phase == 3 ? 8 : 10);
  if ((uint8_t)random(100) >= chance) return;

  petEventType = (uint8_t)random(3);
  petEventUntil = now + PET_EVENT_PROMPT_MS;
  scheduleNextPetEvent(now);
  sfxPlay(SFX_EVENT_SPARKLE);
}

bool inPetEventHit(int16_t x, int16_t y) {
  int16_t ex = 366, ey = 286;
  int dx = x - ex, dy = y - ey;
  return dx * dx + dy * dy <= 44 * 44;
}

void acceptPetEvent() {
  uint8_t type = petEventType;
  petEventUntil = 0;
  scheduleNextPetEvent(millis());
  if (!pet.applyPetEvent(type)) return;
  StrId msg = S_EVENT_FOUND;
  if (type == PET_EVENT_HEART) msg = S_EVENT_PET;
  else if (type == PET_EVENT_SPARKLE) msg = S_EVENT_LUCKY;
  snprintf(petEventMsg, sizeof(petEventMsg), "%s", T(msg));
  petEventFeedbackUntil = millis() + 1800;
  sfxPlay(type == PET_EVENT_BERRY ? SFX_EAT : (type == PET_EVENT_SPARKLE ? SFX_EVENT_SPARKLE : SFX_HEART));
}

bool mainScreenReadyForShake() {
  if (screenOff || pet.awaitingStarter() || pet.isEgg() || pet.sleeping || pet.ceremony) return false;
  if (battleOpen || gameOpen || gameMenuOpen || sackOpen || galleryOpen || kbOpen || clockOpen || helpOpen || adventureOpen) return false;
  if (feedMenuUntil || confirmUntil || choiceKind || bathUntil) return false;
  if (pet.evolving()) return false;
  return true;
}

void maybeOfferMorning(uint32_t now) {
  if (morningUntil) {
    if (deadlineReached(now, morningUntil)) morningUntil = 0;
    return;
  }
  if (screenOff || pet.awaitingStarter() || pet.ceremony) return;
  if (battleOpen || gameOpen || gameMenuOpen || sackOpen || cardOpen || galleryOpen || kbOpen || clockOpen || helpOpen || adventureOpen) return;
  if (feedMenuUntil || confirmUntil || choiceKind || bathUntil || wildPromptUntil || petEventUntil) return;
  if (currentDayPhase() != 0) return;
  if (!pet.takeMorningGreeting()) return;
  morningUntil = now + 2500UL;
  if (!pet.sleeping && !pet.isEgg())
    speciesChirpPlay(pet.speciesId, true);
}

void closeBattle() {
  battleOpen = false;
  battleResolved = false;
  battleAttackMenuUntil = 0;
  battleCatchOffered = false;
  battleCatchTried = false;
  battleCatchDone = false;
  battleCatchSuccess = false;
  battleRespectCatch = false;
  battleCatchChance = 0;
  wildPmd.unload();
  markUiDirty();
  lockTouchBrief();
}

void startBattleWith(int16_t forcedDex, uint8_t forcedLevel, int8_t forcedShiny) {
  if (!canStartWildBattle(pet.isEgg(), pet.sleeping, pet.ceremony)) return;
  wildPromptUntil = 0;
  scheduleNextWild(millis());
  if (forcedDex >= 1 && forcedDex <= DEX_COUNT) {
    battleDex = forcedDex;
    battleLevel = forcedLevel ? forcedLevel : wildLevelFor(pet.level(), (uint8_t)random(100));
  } else {
    uint8_t speciesRoll = random(100);
    uint8_t levelRoll = random(100);
    battleDex = pickWildSpecies(speciesRoll, currentDayPhase());
    battleLevel = wildLevelFor(pet.level(), levelRoll);
  }
  battleShiny = forcedShiny < 0 ? (random(4096) < pet.stepShinyChancePer4096()) : forcedShiny != 0;
  battlePlayer = petBattleStats();
  battleEnemy = wildBattleStats(battleDex, battleLevel);
  battleEnemy.hp = 0;
  battleResult = {};
  battleRun = beginBattleRuntime(battlePlayer, battleEnemy);
  battleTurn = {};
  battleReward = {};
  battleMsg[0] = 0;
  battleAttackMenuUntil = 0;
  battleLowHpWarned = false;
  battleCatchOffered = false;
  battleCatchTried = false;
  battleCatchDone = false;
  battleCatchSuccess = false;
  battleRespectCatch = false;
  battleCatchChance = 0;
  battleResolved = false;
  battleOpen = true;
  battleDirty = true;
  wildPmd.unload();
  wildPmd.load(battleDex, battleShiny);
  sfxPlay(SFX_TAP);
  speciesChirpPlay(battleDex);
}

void startBattle() {
  startBattleWith(0, 0, -1);
}

void finishBattle() {
  if (battleResolved) return;
  battleResolved = true;
  battleDirty = true;
  if (battleTurn.playerWon) {
    bool closeWin = battleRun.playerHp <= battleRun.playerMaxHp / 3;
    battleReward = pet.applyBattleWin(battleDex, closeWin);
    battleCatchOffered = true;
    battleRespectCatch = false;
    battleCatchChance = pet.catchChanceForWild(battleDex, battleLevel, battlePlayer.level, closeWin);
    sfxPlay(SFX_BATTLE_WIN);
  } else {
    battleReward = {};
    pet.applyBattleLoss();
    bool closeLoss = battleRun.enemyHp > 0 && battleRun.enemyHp * 100UL <= battleRun.enemyMaxHp * 30UL;
    battleCatchChance = closeLoss ? pet.respectCatchChanceForWild(battleDex, battleLevel, battlePlayer.level) : 0;
    battleCatchOffered = battleCatchChance > 0;
    battleRespectCatch = battleCatchOffered;
    sfxPlay(SFX_BATTLE_LOSS);
  }
}

void performBattleAction(BattleAction action) {
  if (battleResolved) return;
  battleAttackMenuUntil = 0;
  battleLastAction = action;
  battleTurn = stepBattle(battleRun, action, (uint8_t)random(100));
  if (battleTurn.restFailed) {
    snprintf(battleMsg, sizeof(battleMsg), T(S_NO_REST));
  } else if (battleTurn.counterReady) {
    snprintf(battleMsg, sizeof(battleMsg), T(S_COUNTER_READY));
  } else if (battleTurn.playerRested) {
    char healMsg[18];
    snprintf(healMsg, sizeof(healMsg), T(S_RESTED_FMT), battleTurn.playerHeal);
    snprintf(battleMsg, sizeof(battleMsg), "%s %s", healMsg, T(S_GUARD));
  } else if (battleTurn.playerDamage > 0) {
    if (battleTurn.playerTypePct > 100) snprintf(battleMsg, sizeof(battleMsg), "%s %u", T(S_EFFECTIVE), battleTurn.playerDamage);
    else if (battleTurn.playerTypePct < 100) snprintf(battleMsg, sizeof(battleMsg), "%s %u", T(S_NOT_EFFECTIVE), battleTurn.playerDamage);
    else snprintf(battleMsg, sizeof(battleMsg), T(S_HIT_FMT), battleTurn.playerDamage);
  } else if (battleTurn.enemyDodged) {
    snprintf(battleMsg, sizeof(battleMsg), T(S_ENEMY_DODGED));
  } else if (battleTurn.playerDodged) {
    snprintf(battleMsg, sizeof(battleMsg), T(S_DODGED));
  } else {
    snprintf(battleMsg, sizeof(battleMsg), T(S_MISSED));
  }
  if (battleTurn.battleEnded) {
    finishBattle();
    return;
  }
  if (!battleLowHpWarned && battleRun.playerHp > 0 && battleRun.playerHp <= battleRun.playerMaxHp * 3 / 10) {
    battleLowHpWarned = true;
    sfxPlay(SFX_LOW_HP);
  }
  if (battleTurn.restFailed) sfxPlay(SFX_DENY);
  else if (battleTurn.counterReady) sfxPlay(SFX_COUNTER);
  else if (battleTurn.playerRested) sfxPlay(SFX_REST);
  else if (action == BATTLE_ATTACK_QUICK) sfxPlay(SFX_ATTACK_QUICK);
  else if (action == BATTLE_ATTACK_HEAVY) sfxPlay(SFX_ATTACK_HEAVY);
  else if (battleTurn.playerDamage > 0 && battleTurn.playerTypePct > 100) sfxPlay(SFX_EFFECTIVE);
  else if (battleTurn.playerDamage > 0 && battleTurn.playerTypePct < 100) sfxPlay(SFX_WEAK_HIT);
  else if (battleTurn.enemyDamage > 0) sfxPlay(SFX_ENEMY_HIT);
  else sfxPlay(battleTurn.playerDamage > 0 ? SFX_PLAY : SFX_TAP);
}

void battleTap(int16_t x, int16_t y) {
  if (battleResolved) {
    int resHit = battleResultHit(x, y, battleCatchOffered && !battleCatchDone);
    if (battleCatchOffered && !battleCatchDone) {
      if (resHit == 0) {
        bool closeWin = battleRun.playerHp <= battleRun.playerMaxHp / 3;
        battleCatchTried = true;
        battleCatchDone = true;
        if (battleRespectCatch) {
          battleCatchSuccess = pet.tryRespectCatchWild(battleDex, battleLevel, battlePlayer.level,
                                                       (uint8_t)random(100), battleShiny);
          battleCatchChance = pet.respectCatchChanceForWild(battleDex, battleLevel, battlePlayer.level);
        } else {
          battleCatchSuccess = pet.tryCatchWild(battleDex, battleLevel, battlePlayer.level, closeWin,
                                                (uint8_t)random(100), battleShiny);
          battleCatchChance = pet.catchChanceForWild(battleDex, battleLevel, battlePlayer.level, closeWin);
        }
        sfxPlay(battleCatchSuccess ? SFX_CATCH_OK : SFX_CATCH_FAIL);
        galleryDirty = true;
        battleDirty = true;
        return;
      }
      if (resHit == 1) {
        battleCatchDone = true;
        battleCatchTried = false;
        battleDirty = true;
        sfxPlay(SFX_TAP);
        return;
      }
      return;
    }
    if (resHit == 2) closeBattle();
    return;
  }
  if (battleAttackMenuUntil) {
    if (x >= 66 && x <= 232 && y >= 292 && y <= 352) {
      performBattleAction(BATTLE_ATTACK_QUICK);
      return;
    }
    if (x >= 234 && x <= 400 && y >= 292 && y <= 352) {
      performBattleAction(BATTLE_ATTACK_HEAVY);
      return;
    }
    battleAttackMenuUntil = 0;
    battleDirty = true;
    sfxPlay(SFX_TAP);
    return;
  }
  if (x >= 184 && x <= 282 && y >= 100 && y <= 136) {
    closeBattle();
    sfxPlay(SFX_TAP);
    return;
  }
  int mainHit = battleMainHit(x, y);
  if (mainHit == 0) {
    battleAttackMenuUntil = 1;
    sfxPlay(SFX_TAP);
  } else if (mainHit == 1) {
    performBattleAction(BATTLE_DODGE);
  } else if (mainHit == 2) {
    performBattleAction(BATTLE_REST);
  }
}

void drawBattleHpBar(int x, int y, uint16_t cur, uint16_t maxHp, uint16_t color) {
  if (maxHp == 0) maxHp = 1;
  int w = 150;
  int fw = (int)((uint32_t)cur * w / maxHp);
  if (fw > w) fw = w;
  gfx->fillRoundRect(x, y, w, 14, 4, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(x, y, fw, 14, 4, color);
}

void battleRewardText(char *buf, size_t len) {
  if (battleReward.amount == 0) { buf[0] = 0; return; }
  StrId fmt = S_SPD_GAIN_FMT;
  if (battleReward.stat == BATTLE_REWARD_ATK) fmt = S_ATK_GAIN_FMT;
  else if (battleReward.stat == BATTLE_REWARD_DEF) fmt = S_DEF_GAIN_FMT;
  snprintf(buf, len, T(fmt), battleReward.amount);
}

void drawBattleButtonLabel(int x, int y, int w, const char *label) {
  int px = (int)strlen(label) * 12;
  if (px <= w - 8) {
    gfx->setTextSize(2);
    gfx->setCursor(x + (w - px) / 2, y);
    gfx->print(label);
  } else {
    gfx->setTextSize(1);
    gfx->setCursor(x + (w - (int)strlen(label) * 6) / 2, y + 3);
    gfx->print(label);
    gfx->setTextSize(2);
  }
}

const char *battleTypeName(uint8_t type) {
  static const char *const TYPE_NAMES[LANG_COUNT][19] = {
    { "", "NORMAL", "FUEGO", "AGUA", "ELEC", "PLANTA", "HIELO", "LUCHA", "VENENO", "TIERRA", "VUELO", "PSI", "BICHO", "ROCA", "FANT", "DRAGON", "SINIE", "ACERO", "HADA" },
    { "", "NORMAL", "FIRE", "WATER", "ELEC", "GRASS", "ICE", "FIGHT", "POISON", "GROUND", "FLY", "PSY", "BUG", "ROCK", "GHOST", "DRAGON", "DARK", "STEEL", "FAIRY" },
    { "", "NORMAL", "FEU", "EAU", "ELEC", "PLANTE", "GLACE", "COMBAT", "POISON", "SOL", "VOL", "PSY", "INSECT", "ROCHE", "SPECTRE", "DRAGON", "TENEBR", "ACIER", "FEE" },
    { "", "NORMAL", "FEUER", "WASSER", "ELEKTRO", "PFLANZE", "EIS", "KAMPF", "GIFT", "BODEN", "FLUG", "PSYCHO", "KAEFER", "GESTEIN", "GEIST", "DRACHE", "UNLICHT", "STAHL", "FEE" },
    { "", "NORMALE", "FUOCO", "ACQUA", "ELETTRO", "ERBA", "GHIACCIO", "LOTTA", "VELENO", "TERRA", "VOLANTE", "PSICO", "COLEOT", "ROCCIA", "SPETTRO", "DRAGO", "BUIO", "ACCIAIO", "FOLLETTO" },
    { "", "NORMAL", "FOGO", "AGUA", "ELETR", "PLANTA", "GELO", "LUTA", "VENENO", "TERRA", "VOO", "PSI", "INSETO", "PEDRA", "FANT", "DRAGAO", "SOMBRIO", "ACO", "FADA" },
  };
  if (type < 19) return TYPE_NAMES[gLang][type];
  switch (type) {
    case TYPE_NORMAL: return "NORMAL";
    case TYPE_FIRE: return "FIRE";
    case TYPE_WATER: return "WATER";
    case TYPE_ELECTRIC: return "ELEC";
    case TYPE_GRASS: return "GRASS";
    case TYPE_ICE: return "ICE";
    case TYPE_FIGHTING: return "FIGHT";
    case TYPE_POISON: return "POISON";
    case TYPE_GROUND: return "GROUND";
    case TYPE_FLYING: return "FLY";
    case TYPE_PSYCHIC: return "PSY";
    case TYPE_BUG: return "BUG";
    case TYPE_ROCK: return "ROCK";
    case TYPE_GHOST: return "GHOST";
    case TYPE_DRAGON: return "DRAGON";
    case TYPE_DARK: return "DARK";
    case TYPE_STEEL: return "STEEL";
    case TYPE_FAIRY: return "FAIRY";
  }
  return "";
}

uint16_t battleTypeColor(uint8_t type) {
  switch (type) {
    case TYPE_FIRE: return 0xEA87;
    case TYPE_WATER: return 0x4C98;
    case TYPE_ELECTRIC: return 0xBCA1;
    case TYPE_GRASS: return 0x3C49;
    case TYPE_ICE: return 0x5D99;
    case TYPE_FIGHTING: return 0xA2A5;
    case TYPE_POISON: return 0x8A73;
    case TYPE_GROUND: return 0xB447;
    case TYPE_FLYING: return 0x8D7F;
    case TYPE_PSYCHIC: return 0xD28F;
    case TYPE_BUG: return 0x7CC4;
    case TYPE_ROCK: return 0x9407;
    case TYPE_GHOST: return 0x6B33;
    case TYPE_DRAGON: return 0x5A5F;
    case TYPE_DARK: return 0x5ACB;
    case TYPE_STEEL: return 0xA534;
    case TYPE_FAIRY: return 0xF3B7;
    default: return 0x8C4D;
  }
}

void typeText(char *buf, size_t len, const DexEntry &d) {
  if (d.type2 == TYPE_NONE) snprintf(buf, len, "%s", battleTypeName(d.type1));
  else snprintf(buf, len, "%s %s", battleTypeName(d.type1), battleTypeName(d.type2));
}

int typeChipWidth(uint8_t type) {
  return (int)strlen(battleTypeName(type)) * 6 + 14;
}

void drawTypeChip(int x, int y, uint8_t type) {
  if (type == TYPE_NONE) return;
  const char *label = battleTypeName(type);
  int w = typeChipWidth(type);
  gfx->fillRoundRect(x, y, w, 16, 5, lerp565(battleTypeColor(type), UI_WHITE, 5, 8));
  gfx->drawRoundRect(x, y, w, 16, 5, UI_INK);
  gfx->setTextSize(1);
  gfx->setTextColor(UI_INK);
  gfx->setCursor(x + 7, y + 5);
  gfx->print(label);
}

int drawTypeChips(int x, int y, const DexEntry &d, bool alignRight) {
  int w1 = typeChipWidth(d.type1);
  int w2 = d.type2 == TYPE_NONE ? 0 : typeChipWidth(d.type2);
  int total = w1 + (w2 ? 4 + w2 : 0);
  int sx = alignRight ? x - total : x;
  drawTypeChip(sx, y, d.type1);
  if (d.type2 != TYPE_NONE) drawTypeChip(sx + w1 + 4, y, d.type2);
  gfx->setTextSize(2);
  return sx;
}

void drawWildPrompt() {
  gfx->fillRoundRect(82, 156, 302, 178, 18, UI_WHITE);
  gfx->drawRoundRect(82, 156, 302, 178, 18, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_WILD_Q)) * 9, 176);
  gfx->print(T(S_WILD_Q));
  char name[28];
  snprintf(name, sizeof(name), "%s%s Lv.%u", wildPromptShiny ? "*" : "",
           dexName(wildPromptDex), wildPromptLevel);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(name) * 6, 206);
  gfx->print(name);

  gfx->fillRoundRect(93, 226, 280, 44, 12, UI_BAR_BAD);
  gfx->fillRoundRect(93, 278, 280, 44, 12, UI_TRACK);
  gfx->setTextColor(UI_WHITE);
  gfx->setCursor(CX - strlen(T(S_FIGHT)) * 6, 240);
  gfx->print(T(S_FIGHT));
  gfx->setTextColor(UI_BG_DAY);
  gfx->setCursor(CX - strlen(T(S_LATER)) * 6, 292);
  gfx->print(T(S_LATER));
}

void drawPetEvent() {
  uint32_t now = millis();
  if (petEventUntil && deadlineReached(now, petEventUntil)) petEventUntil = 0;
  if (!petEventUntil && (!petEventFeedbackUntil || deadlineReached(now, petEventFeedbackUntil))) return;

  int16_t ex = 366, ey = 286;
  if (petEventUntil) {
    gfx->fillCircle(ex, ey, 32, UI_WHITE);
    gfx->drawCircle(ex, ey, 34, UI_BAR_WARN);
    if (petEventType == PET_EVENT_BERRY) {
      drawMap(SPR_ICON_BERRY_G, 16, ex - 24, ey - 24, 3, false);
    } else if (petEventType == PET_EVENT_HEART) {
      drawMap(SPR_HEART, 32, ex - 32, ey - 32, 2, false);
    } else {
      gfx->setTextColor(UI_BAR_WARN);
      gfx->setTextSize(4);
      gfx->setCursor(ex - 12, ey - 18);
      gfx->print("*");
      gfx->fillCircle(ex - 14, ey + 12, 4, UI_WHITE);
      gfx->fillCircle(ex + 16, ey + 10, 4, UI_WHITE);
    }
  }
  if (petEventFeedbackUntil && deadlineActive(now, petEventFeedbackUntil)) {
    gfx->setTextColor(UI_BAR_WARN);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(petEventMsg) * 6, 292);
    gfx->print(petEventMsg);
  }
}

void renderBattle() {
  if (battleResolved) battleDirty = false;
  drawGameScene();
  bool night = sceneHour() < 6 || sceneHour() >= 20;
  uint16_t ink = night ? UI_INK_NIGHT : UI_INK;
  const DexEntry &mine = DEX_TBL[pet.speciesId];
  const DexEntry &wild = DEX_TBL[battleDex];

  gfx->setTextColor(ink);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_WILD_BATTLE)) * 9, 34);
  gfx->print(T(S_WILD_BATTLE));

  char left[24], right[24];
  snprintf(left, sizeof(left), "%s Lv.%u", pet.nick[0] ? pet.nick : dexName(pet.speciesId), battlePlayer.level);
  snprintf(right, sizeof(right), "%s%s Lv.%u", battleShiny ? "*" : "",
           dexName(battleDex), battleLevel);
  gfx->setTextSize(2);
  gfx->setCursor(28, 82);
  gfx->print(left);
  int rightLen = strlen(right);
  int rightTextSize = rightLen <= 12 ? 2 : 1;
  int rightTextW = rightLen * (rightTextSize == 2 ? 12 : 6);
  int rightX = 408 - rightTextW;
  if (rightX < 246) rightX = 246;
  gfx->setTextSize(rightTextSize);
  gfx->setCursor(rightX, rightTextSize == 2 ? 82 : 88);
  gfx->print(right);
  gfx->setTextSize(2);

  uint16_t playerMax = battleRun.playerMaxHp;
  uint16_t enemyMax = battleRun.enemyMaxHp;
  uint16_t playerCur = battleRun.playerHp;
  uint16_t enemyCur = battleRun.enemyHp;
  drawBattleHpBar(28, 110, playerCur, playerMax, UI_BAR_OK);
  drawBattleHpBar(288, 110, enemyCur, enemyMax, UI_BAR_BAD);
  drawTypeChips(28, 130, mine, false);
  int wildChipLeft = drawTypeChips(438, 130, wild, true);

  if (!battleResolved) {
    gfx->fillRoundRect(188, 102, 90, 32, 9, UI_TRACK);
    gfx->setTextColor(UI_BG_DAY);
    gfx->setTextSize(2);
    gfx->setCursor(188 + (90 - (int)strlen(T(S_RUN_BATTLE)) * 12) / 2, 111);
    gfx->print(T(S_RUN_BATTLE));
  }
  // Links neben den Typ-Chips des Gegners (Gift/Flug usw.). Oben rechts
  // neben dem Namen liegt der Marker ausserhalb des runden Displays.
  if (pet.isCaught(battleDex))
    drawCaughtBattleMarker(wildChipLeft - 36, 122);

  if (pmd.loaded) drawPmdAct(PMD_IDLE, 142, 286, millis(), true, false, 3);
  else {
    const uint8_t *th = thumbs.get(pet.speciesId);
    if (th) drawThumb(th, 94, 166, 3, false, THUMB_CELL_REF);
  }
  if (wildPmd.loaded) drawPmdActM(wildPmd, PMD_IDLE, 328, 286, millis(), true, false, 3);
  else {
    const uint8_t *th = thumbs.get(battleDex);
    if (th) drawThumb(th, 280, 166, 3, false, THUMB_CELL_REF);
  }

  if (battleResolved) {
    const char *res = battleTurn.playerWon ? T(S_WIN) : T(S_LOSS);
    gfx->setTextColor(battleTurn.playerWon ? UI_BAR_OK : UI_BAR_BAD);
    gfx->setTextSize(4);
    char reward[20];
    reward[0] = 0;
    if (battleTurn.playerWon) battleRewardText(reward, sizeof(reward));
    bool pendingCatch = battleCatchOffered && !battleCatchDone;
    bool closeLine = !battleTurn.playerWon && battleRespectCatch && pendingCatch;
    bool catchLine = !pendingCatch && battleCatchDone && battleCatchTried;
    uint8_t extras = (reward[0] ? 1 : 0) + ((closeLine || catchLine) ? 1 : 0);
    BattleResultRows rows = battleResultRows(extras);
    uint8_t nextExtra = 0;
    gfx->setCursor(CX - strlen(res) * 12, rows.titleY);
    gfx->print(res);
    char rounds[20], damage[28];
    snprintf(rounds, sizeof(rounds), T(S_ROUNDS_FMT), battleRun.round);
    snprintf(damage, sizeof(damage), T(S_DAMAGE_FMT), battleRun.playerDamageTotal, battleRun.enemyDamageTotal);
    gfx->setTextColor(ink);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(rounds) * 6, rows.roundsY);
    gfx->print(rounds);
    gfx->setCursor(CX - strlen(damage) * 6, rows.damageY);
    gfx->print(damage);
    if (reward[0]) {
      gfx->setTextColor(UI_BAR_WARN);
      gfx->setCursor(CX - strlen(reward) * 6, rows.extraY[nextExtra++]);
      gfx->print(reward);
    }
    if (closeLine) {
      gfx->setTextColor(UI_BAR_WARN);
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(T(S_CLOSE_CHANCE)) * 6, rows.extraY[nextExtra++]);
      gfx->print(T(S_CLOSE_CHANCE));
    }
    if (battleCatchOffered && !battleCatchDone) {
      gfx->fillRoundRect(BATTLE_CATCH_X, BATTLE_RES_Y, BATTLE_RES_HALF_W, BATTLE_RES_H, 14, UI_BAR_OK);
      gfx->fillRoundRect(BATTLE_LEAVE_X, BATTLE_RES_Y, BATTLE_RES_HALF_W, BATTLE_RES_H, 14, UI_TRACK);
      gfx->setTextColor(UI_BG_DAY);
      drawBattleButtonLabel(BATTLE_CATCH_X, BATTLE_RES_Y + 14, BATTLE_RES_HALF_W, T(S_CATCH_WILD));
      drawBattleButtonLabel(BATTLE_LEAVE_X, BATTLE_RES_Y + 14, BATTLE_RES_HALF_W, T(S_LEAVE_WILD));
    } else {
      if (catchLine) {
        const char *catchMsg = battleCatchSuccess ? T(S_CAUGHT_OK) : T(S_ESCAPED);
        gfx->setTextColor(battleCatchSuccess ? UI_BAR_OK : UI_BAR_BAD);
        gfx->setTextSize(2);
        gfx->setCursor(CX - strlen(catchMsg) * 6, rows.extraY[nextExtra++]);
        gfx->print(catchMsg);
      }
      gfx->fillRoundRect(BATTLE_OK_X, BATTLE_RES_Y, BATTLE_OK_W, BATTLE_RES_H, 14, UI_BAR_OK);
      gfx->setTextColor(UI_BG_DAY);
      gfx->setTextSize(3);
      gfx->setCursor(CX - strlen(T(S_OK)) * 9, BATTLE_RES_Y + 11);
      gfx->print(T(S_OK));
    }
  } else {
    char roundBuf[14];
    snprintf(roundBuf, sizeof(roundBuf), T(S_ROUND_SHORT_FMT), battleRun.round + 1);
    gfx->setTextColor(ink);
    gfx->setTextSize(2);
    gfx->setCursor(32, 318);
    gfx->print(roundBuf);
    if (battleMsg[0]) {
      gfx->setCursor(CX - strlen(battleMsg) * 6, 318);
      gfx->print(battleMsg);
      if (battleTurn.enemyDamage > 0) {
        char eb[16];
        snprintf(eb, sizeof(eb), "-%u", battleTurn.enemyDamage);
        gfx->setTextColor(UI_BAR_BAD);
        gfx->setCursor(CX - strlen(eb) * 6, 340);
        gfx->print(eb);
      }
    }

    if (battleAttackMenuUntil) {
      gfx->fillRoundRect(74, 298, 150, 46, 12, UI_BAR_BAD);
      gfx->fillRoundRect(242, 298, 150, 46, 12, UI_BAR_WARN);
      gfx->setTextColor(UI_BG_DAY);
      drawBattleButtonLabel(74, 312, 150, T(S_QUICK_ATTACK));
      drawBattleButtonLabel(242, 312, 150, T(S_HEAVY_ATTACK));
    }

    gfx->fillRoundRect(BATTLE_BTN_X0, BATTLE_BTN_Y, BATTLE_BTN_W, BATTLE_BTN_H, 13, UI_BAR_BAD);
    gfx->fillRoundRect(BATTLE_BTN_X1, BATTLE_BTN_Y, BATTLE_BTN_W, BATTLE_BTN_H, 13, 0x4C98);
    gfx->fillRoundRect(BATTLE_BTN_X2, BATTLE_BTN_Y, BATTLE_BTN_W, BATTLE_BTN_H, 13, UI_BAR_OK);
    gfx->setTextColor(UI_BG_DAY);
    drawBattleButtonLabel(BATTLE_BTN_X0, BATTLE_BTN_Y + 15, BATTLE_BTN_W, T(S_ATTACK));
    drawBattleButtonLabel(BATTLE_BTN_X1, BATTLE_BTN_Y + 15, BATTLE_BTN_W, T(S_DODGE));
    char restLabel[18];
    snprintf(restLabel, sizeof(restLabel), "%s %u", T(S_REST), battleRun.restUsesLeft);
    drawBattleButtonLabel(BATTLE_BTN_X2, BATTLE_BTN_Y + 15, BATTLE_BTN_W, restLabel);
  }

  flushStampedFrame();
}

// ---------- ficha del bicho (deslizar vertical) ----------

void drawCardStat(int y, const char *label, uint16_t val, uint16_t maxBar, uint16_t color) {
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(96, y);
  gfx->print(label);
  char num[8];
  snprintf(num, sizeof(num), "%u", val);
  gfx->setCursor(330, y);
  gfx->print(num);
  int bw = 160;
  int fw = (int)val * bw / maxBar;
  if (fw > bw) fw = bw;
  gfx->fillRoundRect(150, y + 2, bw, 11, 3, UI_TRACK);
  if (fw > 2) gfx->fillRoundRect(150, y + 2, fw, 11, 3, color);
}

// ---------- ajuste de hora en pantalla (deslizar abajo) ----------
// El usuario pone su hora LOCAL a ojo; el firmware la usa tal cual, asi que
// no hay que gestionar zona horaria. Preserva el dia (no rompe racha/edad).

void openClock() {
  uint32_t e = pet.lastSeenEpoch ? pet.lastSeenEpoch : rtcEpoch();
  clockH = (e / 3600) % 24;
  clockM = (e / 60) % 60;
  clockOpen = true;
  clockPage = SETPAGE_TIME;
  clockDirty = true;
  lockTouchBrief();
  sfxPlay(SFX_MENU);
}

void applyClock() {
  uint32_t base = pet.lastSeenEpoch ? pet.lastSeenEpoch : rtcEpoch();
  uint32_t e = (base / 86400) * 86400 + (uint32_t)clockH * 3600 + (uint32_t)clockM * 60;
  rtcSetEpoch(e);
  pet.setClock(e);
  clockOpen = false;
  markUiDirty();
  lockTouchBrief();
}

void drawClockBtn(int x, int y, const char *l) {
  gfx->fillRoundRect(x, y, 58, 58, 12, UI_WHITE);
  gfx->drawRoundRect(x, y, 58, 58, 12, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(4);
  gfx->setCursor(x + 17, y + 15);
  gfx->print(l);
}

static const char *const LANG_CODES[LANG_COUNT] = { "ES", "EN", "FR", "DE", "IT", "PT" };
static const char *const LANG_NAMES[LANG_COUNT] = { "Espanol", "English", "Francais", "Deutsch", "Italiano", "Portugues" };

const char *powerSaveLabel() {
  return powerSave ? T(S_PSAVE_ON) : T(S_PSAVE_OFF);
}

void drawStatusLine(int y, const char *label, const char *value, uint16_t valueColor) {
  gfx->setTextSize(2);
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(96, y);
  gfx->print(label);
  gfx->setTextColor(valueColor);
  gfx->setCursor(168, y);
  gfx->print(value);
}

static const char *const HELP_WORD[LANG_COUNT] = { "AYUDA", "HELP", "AIDE", "HILFE", "AIUTO", "AJUDA" };

// Pages come from HELP_TOPICS (help_guide.h); the strings live in i18n.cpp.
void renderHelp() {
  helpDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  uint8_t lang = (gLang < LANG_COUNT) ? (uint8_t)gLang : (uint8_t)LANG_EN;
  if (helpPage >= HELP_PAGE_COUNT) helpPage = 0;
  const HelpTopic &topic = HELP_TOPICS[helpPage];

  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  const char *h = HELP_WORD[lang];
  gfx->setCursor(CX - strlen(h) * 9, 36);
  gfx->print(h);

  gfx->setTextSize(2);
  gfx->setTextColor(UI_BAR_BAD);
  const char *title = T(topic.title);
  gfx->setCursor(CX - strlen(title) * 6, 76);
  gfx->print(title);

  gfx->setTextColor(UI_INK);
  bool iconPage = helpTopicHasIcons(topic);
  for (uint8_t i = 0, n = helpTopicLineCount(topic); i < n; i++) {
    const char *line = T(topic.lines[i]);
    if (iconPage) {  // icon rows: icon on the left, text left-aligned next to it
      int y = helpIconRowY(i);
      if (topic.icons[i] != HELPICON_NONE) drawHelpIcon(topic.icons[i], HELP_ICON_X, y);
      gfx->setCursor(HELP_ICON_TEXT_X, y - 7);
    } else {
      gfx->setCursor(CX - strlen(line) * 6, 118 + i * 36);
    }
    gfx->print(line);
  }

  char pg[12];
  snprintf(pg, sizeof(pg), "%u/%u", helpPage + 1, HELP_PAGE_COUNT);
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(CX - strlen(pg) * 6, 340);
  gfx->print(pg);

  drawPagerNav(helpPage, HELP_PAGE_COUNT, "X", UI_WHITE, UI_INK);  // same pager as settings and picker
  drawSwipeHints(SWIPE_UP, false);  // a vertical swipe returns to the settings
  flushStampedFrame();
}

void openHelp() {
  helpPage = 0;
  helpOpen = true;
  clockOpen = false;
  helpDirty = true;
  lockTouchBrief();
  sfxPlay(SFX_MENU);
}

void helpTap(int16_t x, int16_t y) {
  int nav = pagerNavHit(x, y);
  if (nav != 2) {
    if (nav == -1) {
      if (helpPage > 0) { helpPage--; helpDirty = true; sfxPlay(SFX_MENU); }
    } else if (nav == 1) {
      if (helpPage + 1 < HELP_PAGE_COUNT) { helpPage++; helpDirty = true; sfxPlay(SFX_MENU); }
    } else {
      helpOpen = false;
      clockOpen = true;
      clockDirty = true;
      lockTouchBrief();
      sfxPlay(SFX_TAP);
    }
    return;
  }
  if (x > CX && helpPage + 1 < HELP_PAGE_COUNT) { helpPage++; helpDirty = true; sfxPlay(SFX_MENU); return; }
  if (x < CX && helpPage > 0) { helpPage--; helpDirty = true; sfxPlay(SFX_MENU); return; }
}

// ---- settings pages: layout kept inside the central circle of the round panel ----
#define SET_NAV_Y 392      // bottom row: previous / OK / next
#define SET_NAV_H 44
#define SET_DOT_Y 372
#define SET_SLIDER_X 83    // slider track: 300 px wide, 60 px tall touch area
#define SET_SLIDER_W 300
#define SET_SLIDER_HIT 60
#define SET_VOL_SLIDER_Y 200   // vertical centre of the track
#define SET_BRIGHT_SLIDER_Y 200
#define SET_TEST_X 163
#define SET_TEST_Y 276
#define SET_TEST_W 140
#define SET_TEST_H 52
#define SET_CAT_Y0 118         // category sliders (volume page 2): track centres
#define SET_CAT_STEP 70
#define SET_PSAVE_X 103
#define SET_PSAVE_Y 318
#define SET_PSAVE_W 260
#define SET_PSAVE_H 40
#define SET_PSAVE_HINT_Y 240      // three 16 px lines above the power save button
#define SET_PSAVE_HINT_STEP 22
#define SET_LANG_X0 73     // language grid: 2 columns x 3 rows
#define SET_LANG_X1 243
#define SET_LANG_Y0 90
#define SET_LANG_W 150
#define SET_LANG_H 64
#define SET_LANG_ROW 74
#define SET_HELP_X 163
#define SET_HELP_Y 308
#define SET_HELP_W 140
#define SET_HELP_H 42

static bool inRect(int16_t x, int16_t y, int rx, int ry, int rw, int rh) {
  return x >= rx && x < rx + rw && y >= ry && y < ry + rh;
}

void drawSettingsCell(int x, int y, int w, int h, uint16_t fill) {
  gfx->fillRoundRect(x, y, w, h, 10, fill);
  gfx->drawRoundRect(x, y, w, h, 10, UI_INK);
}

void drawSettingsLabel(int x, int y, int w, int h, const char *l, uint8_t size, uint16_t color) {
  gfx->setTextSize(size);
  gfx->setTextColor(color);
  gfx->setCursor(x + (w - (int)strlen(l) * 6 * size) / 2, y + (h - 7 * size) / 2);
  gfx->print(l);
}

// Dots plus previous / center / next buttons of a pager (settings, picker, guide, Adventure, cards, Pokedex).
void drawPagerNav(uint8_t page, uint8_t count, const char *centerLabel, uint16_t centerFill, uint16_t centerText) {
  PageDots pd = windowedDots(page, count, PAGER_DOTS_MAX);  // long pagers (Pokedex) show a window
  for (int i = 0; i < pd.count; i++) {
    int dx = CX + (2 * i - (pd.count - 1)) * 10;
    bool edge = (pd.moreBefore && i == 0) || (pd.moreAfter && i == pd.count - 1);
    if (pd.first + i == page) gfx->fillCircle(dx, SET_DOT_Y, 5, UI_INK);
    else if (edge) gfx->fillCircle(dx, SET_DOT_Y, 2, UI_TRACK);
    else gfx->drawCircle(dx, SET_DOT_Y, 4, UI_TRACK);
  }
  if (page > 0) {
    drawSettingsCell(126, SET_NAV_Y, 56, SET_NAV_H, UI_WHITE);
    drawSettingsLabel(126, SET_NAV_Y, 56, SET_NAV_H, "<", 3, UI_INK);
  }
  drawSettingsCell(190, SET_NAV_Y, 86, SET_NAV_H, centerFill);
  drawSettingsLabel(190, SET_NAV_Y, 86, SET_NAV_H, centerLabel, 3, centerText);
  if (page + 1 < count) {
    drawSettingsCell(284, SET_NAV_Y, 56, SET_NAV_H, UI_WHITE);
    drawSettingsLabel(284, SET_NAV_Y, 56, SET_NAV_H, ">", 3, UI_INK);
  }
}

void drawSettingsNav() {
  drawPagerNav(clockPage, SETPAGE_COUNT, "X", UI_WHITE, UI_INK);
}

// ---- minigame picker: procedural icons (80x80 box centered on cx, cy) ----

void drawIconBall(int cx, int cy) {
  const int r = 38;
  gfx->fillCircle(cx, cy, r, UI_BAR_BAD);
  for (int dy = 0; dy <= r; dy++) {
    int w = (int)sqrtf((float)(r * r - dy * dy));
    gfx->fillRect(cx - w, cy + dy, 2 * w + 1, 1, UI_WHITE);
  }
  gfx->fillRect(cx - r, cy - 3, 2 * r + 1, 6, UI_INK);
  gfx->drawCircle(cx, cy, r, UI_INK);
  gfx->drawCircle(cx, cy, r - 1, UI_INK);
  gfx->fillCircle(cx, cy, 13, UI_INK);
  gfx->fillCircle(cx, cy, 8, UI_WHITE);
}

void drawIconCatch(int cx, int cy) {
  gfx->fillCircle(cx, cy, 38, UI_WHITE);
  gfx->drawCircle(cx, cy, 38, UI_BAR_WARN);
  gfx->drawCircle(cx, cy, 37, UI_BAR_WARN);
  drawMap(SPR_ICON_FOOD, 16, cx - 24, cy - 24, 3, false);
}

void drawIconMemo(int cx, int cy) {
  const uint16_t col[4] = { UI_BAR_BAD, UI_BAR_WARN, 0x4C98, UI_BAR_OK };
  for (int i = 0; i < 4; i++) {
    int x = cx - 38 + (i % 2) * 42, y = cy - 38 + (i / 2) * 42;
    gfx->fillRoundRect(x, y, 34, 34, 8, col[i]);
    gfx->drawRoundRect(x, y, 34, 34, 8, UI_INK);
  }
}

void drawIconClean(int cx, int cy) {
  gfx->fillCircle(cx - 16, cy + 10, 20, 0x8B45);
  gfx->fillCircle(cx + 14, cy + 14, 14, 0x8B45);
  gfx->fillCircle(cx + 2, cy - 14, 15, 0xA1A6);
  for (int k = 0; k < 3; k++) {  // sparkles
    int sx = cx + 30 - k * 4, sy = cy - 30 + k * 26;
    gfx->drawFastHLine(sx - 6, sy, 13, UI_BAR_WARN);
    gfx->drawFastVLine(sx, sy - 6, 13, UI_BAR_WARN);
  }
}

void drawIconType(int cx, int cy) {
  gfx->fillCircle(cx - 22, cy, 22, battleTypeColor(TYPE_FIRE));
  gfx->fillCircle(cx + 22, cy, 22, battleTypeColor(TYPE_WATER));
  gfx->drawCircle(cx - 22, cy, 22, UI_INK);
  gfx->drawCircle(cx + 22, cy, 22, UI_INK);
  gfx->fillTriangle(cx - 8, cy - 10, cx - 8, cy + 10, cx + 8, cy, UI_INK);
}

void drawIconLanes(int cx, int cy) {
  for (int i = -1; i <= 1; i++) gfx->fillRoundRect(cx + i * 26 - 10, cy - 38, 20, 76, 5, UI_TRACK);
  gfx->fillRoundRect(cx - 26 - 8, cy - 28, 16, 16, 4, UI_BAR_BAD);
  gfx->fillRoundRect(cx + 26 - 8, cy - 4, 16, 16, 4, UI_BAR_BAD);
  gfx->fillCircle(cx, cy + 26, 9, UI_BAR_OK);
  gfx->drawCircle(cx, cy + 26, 14, 0x4C98);
  gfx->drawCircle(cx, cy + 26, 15, 0x4C98);
}

void drawIconFish(int cx, int cy) {
  gfx->fillRoundRect(cx - 38, cy + 8, 77, 30, 8, 0x4C98);
  gfx->drawFastHLine(cx - 30, cy + 18, 22, UI_WHITE);
  gfx->drawFastHLine(cx + 6, cy + 28, 24, UI_WHITE);
  gfx->drawLine(cx + 30, cy - 38, cx + 30, cy + 6, UI_INK);
  gfx->fillCircle(cx + 30, cy + 8, 6, UI_BAR_BAD);
  gfx->fillCircle(cx + 30, cy + 11, 3, UI_WHITE);
  gfx->fillCircle(cx - 14, cy - 6, 14, UI_BAR_WARN);
  gfx->fillTriangle(cx - 26, cy - 6, cx - 38, cy - 18, cx - 38, cy + 6, UI_BAR_WARN);
  gfx->fillCircle(cx - 8, cy - 9, 3, UI_INK);
}

void drawIconTilt(int cx, int cy) {
  gfx->fillCircle(cx, cy, 38, C565(0xb8, 0x9c, 0x6e));
  gfx->drawCircle(cx, cy, 38, UI_INK);
  gfx->fillCircle(cx + 14, cy - 16, 11, 0x0841);
  gfx->fillCircle(cx - 18, cy + 12, 11, 0x0841);
  gfx->drawCircle(cx + 18, cy + 18, 13, UI_BAR_OK);
  gfx->drawCircle(cx + 18, cy + 18, 12, UI_BAR_OK);
  gfx->fillCircle(cx - 2, cy - 2, 8, UI_BAR_BAD);
  gfx->fillCircle(cx - 4, cy - 4, 2, UI_WHITE);
}

void drawIconRhythm(int cx, int cy) {
  const uint16_t col[3] = { UI_BAR_BAD, UI_BAR_WARN, 0x4C98 };
  for (int i = -1; i <= 1; i++) gfx->fillRoundRect(cx + i * 26 - 10, cy - 38, 20, 76, 5, UI_TRACK);
  gfx->fillCircle(cx - 26, cy - 16, 9, col[0]);
  gfx->fillCircle(cx + 26, cy - 30, 9, col[2]);
  gfx->fillCircle(cx, cy + 6, 9, col[1]);
  gfx->fillRect(cx - 38, cy + 22, 77, 5, UI_INK);
}

typedef void (*GameIconFn)(int cx, int cy);
static const GameIconFn GAME_ICONS[GAMEICON_COUNT] = {
  drawIconBall, drawIconCatch, drawIconMemo, drawIconClean, drawIconType, drawIconLanes, drawIconFish,
  drawIconTilt, drawIconRhythm
};

uint16_t gameHiForMode(uint8_t mode) {
  switch (mode) {
    case 0: return pet.gameHi;
    case 1: return pet.catchHi;
    case 2: return pet.memoHi;
    case 3: return pet.cleanHi;
    case 4: return pet.typeHi;
    case 5: return pet.laneHi;
    case 7: return pet.tiltHi;
    case 8: return pet.rhythmHi;
    default: return pet.fishHi;
  }
}

void renderGamePicker() {
  gameMenuDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  if (gamePickPage >= GAME_COUNT) gamePickPage = 0;
  const GameInfo &g = GAME_INFO[gamePickPage];
  drawSettingsLabel(0, 30, 466, 30, T(g.title), 3, UI_INK);
  GAME_ICONS[g.icon](CX, 118);
  drawSettingsLabel(0, 166, 466, 16, T(g.line1), 2, UI_INK);
  drawSettingsLabel(0, 192, 466, 16, T(g.line2), 2, UI_INK);
  drawSettingsLabel(0, 226, 466, 16, T(g.reward), 2, UI_BAR_BAD);
  char rec[20];
  snprintf(rec, sizeof(rec), T(S_RECORD_FMT), gameHiForMode(g.mode));
  drawSettingsLabel(0, 256, 466, 16, rec, 2, UI_TRACK);
  drawSettingsCell(PICK_PLAY_X, PICK_PLAY_Y, PICK_PLAY_W, PICK_PLAY_H, UI_BAR_OK);
  drawSettingsLabel(PICK_PLAY_X, PICK_PLAY_Y, PICK_PLAY_W, PICK_PLAY_H, T(S_PLAY), 3, UI_BG_DAY);
  drawPagerNav(gamePickPage, GAME_COUNT, "X", UI_WHITE, UI_INK);
  flushStampedFrame();
}

void renderSettingsTime() {
  char t[8];
  snprintf(t, sizeof(t), "%02d:%02d", clockH, clockM);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(7);
  gfx->setCursor(CX - 105, 108);
  gfx->print(t);

  drawClockBtn(104, 190, "-");  // hora -
  drawClockBtn(170, 190, "+");  // hora +
  drawClockBtn(252, 190, "-");  // min -
  drawClockBtn(318, 190, "+");  // min +
  gfx->setTextSize(2);
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(120, 256);
  gfx->print(T(S_HOUR));
  gfx->setCursor(276, 256);
  gfx->print(T(S_MIN));
  drawSettingsLabel(0, 282, 466, 16, T(S_CLOCK_CANCEL), 2, UI_TRACK);  // X and a vertical swipe leave without applying
  drawSettingsCell(CLOCK_APPLY_X, CLOCK_APPLY_Y, CLOCK_APPLY_W, CLOCK_APPLY_H, UI_BAR_OK);  // only this applies the time
  drawSettingsLabel(CLOCK_APPLY_X, CLOCK_APPLY_Y, CLOCK_APPLY_W, CLOCK_APPLY_H, T(S_CLOCK_APPLY), 2, UI_BG_DAY);
}

void drawSettingsSlider(int cy, int value, int minV, int maxV, uint16_t fill) {
  int thumb = sliderThumbX(value, SET_SLIDER_X, SET_SLIDER_W, minV, maxV);
  gfx->fillRoundRect(SET_SLIDER_X, cy - 7, SET_SLIDER_W, 14, 7, UI_TRACK);
  if (thumb > SET_SLIDER_X) gfx->fillRoundRect(SET_SLIDER_X, cy - 7, thumb - SET_SLIDER_X, 14, 7, fill);
  gfx->fillCircle(thumb, cy, 19, UI_WHITE);
  gfx->drawCircle(thumb, cy, 19, UI_INK);
  gfx->drawCircle(thumb, cy, 18, UI_INK);
}

void renderSettingsVolume() {
  uint8_t shown = audioVolume();
  char pc[8];
  snprintf(pc, sizeof(pc), "%u%%", shown);
  drawSettingsLabel(0, 96, 466, 40, pc, 5, UI_INK);
  drawSettingsSlider(SET_VOL_SLIDER_Y, shown, 0, 100, UI_BAR_OK);
  drawSettingsCell(SET_TEST_X, SET_TEST_Y, SET_TEST_W, SET_TEST_H, UI_WHITE);
  drawSettingsLabel(SET_TEST_X, SET_TEST_Y, SET_TEST_W, SET_TEST_H, T(S_TEST), 3, UI_INK);
}

void renderSettingsVolumeCats() {
  static const StrId labels[VOLCAT_COUNT] = { S_VOL_PET, S_VOL_UI, S_VOL_GAME, S_VOL_EVENT };
  for (int c = 0; c < VOLCAT_COUNT; c++) {
    int cy = SET_CAT_Y0 + c * SET_CAT_STEP;
    uint8_t v = audioCategoryVolume(c);
    char pc[8];
    snprintf(pc, sizeof(pc), "%u%%", v);
    gfx->setTextSize(2);
    gfx->setTextColor(UI_INK);
    gfx->setCursor(SET_SLIDER_X, cy - 34);
    gfx->print(T(labels[c]));
    gfx->setCursor(SET_SLIDER_X + SET_SLIDER_W - (int)strlen(pc) * 12, cy - 34);
    gfx->print(pc);
    drawSettingsSlider(cy, v, 0, 100, UI_BAR_OK);
  }
}

void renderSettingsBright() {
  char pc[8];
  snprintf(pc, sizeof(pc), "%u%%", brightPct);
  drawSettingsLabel(0, 96, 466, 40, pc, 5, UI_INK);
  drawSettingsSlider(SET_BRIGHT_SLIDER_Y, brightPct, BRIGHT_PCT_MIN, BRIGHT_PCT_MAX, UI_BAR_WARN);
  // Three-line hint (lines split by '\n') between the slider and the power save button.
  const char *hint = T(S_PSAVE_HINT);
  for (int y = SET_PSAVE_HINT_Y; *hint; y += SET_PSAVE_HINT_STEP) {
    const char *end = strchr(hint, '\n');
    char buf[40];
    size_t n = end ? (size_t)(end - hint) : strlen(hint);
    if (n >= sizeof(buf)) n = sizeof(buf) - 1;
    memcpy(buf, hint, n);
    buf[n] = 0;
    drawSettingsLabel(0, y, 466, 16, buf, 2, UI_INK);
    hint = end ? end + 1 : hint + n;
  }
  drawSettingsCell(SET_PSAVE_X, SET_PSAVE_Y, SET_PSAVE_W, SET_PSAVE_H, powerSave ? UI_BAR_WARN : UI_WHITE);
  drawSettingsLabel(SET_PSAVE_X, SET_PSAVE_Y, SET_PSAVE_W, SET_PSAVE_H, powerSaveLabel(), 2, powerSave ? UI_BG_DAY : UI_INK);
}

void renderSettingsLang() {
  for (int i = 0; i < LANG_COUNT; i++) {
    int x = (i % 2) ? SET_LANG_X1 : SET_LANG_X0;
    int y = SET_LANG_Y0 + (i / 2) * SET_LANG_ROW;
    bool on = (i == gLang);
    drawSettingsCell(x, y, SET_LANG_W, SET_LANG_H, on ? UI_BAR_OK : UI_WHITE);
    drawSettingsLabel(x, y + 4, SET_LANG_W, 30, LANG_CODES[i], 3, on ? UI_BG_DAY : UI_INK);
    drawSettingsLabel(x, y + 38, SET_LANG_W, 18, LANG_NAMES[i], 2, on ? UI_BG_DAY : UI_TRACK);
  }
}

void renderSettingsAbout() {
  char fwLine[34];
  snprintf(fwLine, sizeof(fwLine), "v%s", FW_VERSION);
  drawStatusLine(96, "FW", fwLine, UI_INK);
  drawStatusLine(126, "BASE", "v" FW_BASE_UPSTREAM, UI_INK);
  drawStatusLine(156, "SAVE", pet.saveLoadedFromNvs ? T(S_OK) : T(S_STATUS_NEW), pet.saveLoadedFromNvs ? UI_BAR_OK : UI_BAR_WARN);
  drawStatusLine(186, "SD", sdReady ? "OK" : "NO", sdReady ? UI_BAR_OK : UI_BAR_WARN);
  drawStatusLine(216, "SPR", (pmd.loaded || mon.loaded) ? T(S_OK) : T(S_STATUS_FLASH_NO), (pmd.loaded || mon.loaded) ? UI_BAR_OK : UI_BAR_WARN);
  char petLine[32];
  if (pet.isEgg()) snprintf(petLine, sizeof(petLine), "%s", T(S_EGG_HDR));
  else {
    char level[12];
    snprintf(level, sizeof(level), T(S_LEVEL_SHORT_FMT), pet.level());
    snprintf(petLine, sizeof(petLine), "#%d %s", pet.speciesId, level);
  }
  drawStatusLine(246, "PET", petLine, UI_INK);

  drawSettingsCell(SET_HELP_X, SET_HELP_Y, SET_HELP_W, SET_HELP_H, UI_WHITE);
  drawSettingsLabel(SET_HELP_X, SET_HELP_Y, SET_HELP_W, SET_HELP_H, HELP_WORD[gLang], 2, UI_INK);
}

void renderClock() {
  clockDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  if (clockPage >= SETPAGE_COUNT) clockPage = SETPAGE_TIME;
  static const StrId titles[SETPAGE_COUNT] = { S_SET_TIME, S_SET_VOLUME, S_SET_VOLUME, S_SET_BRIGHT, S_SET_LANG, S_SET_ABOUT };
  const char *title = T(titles[clockPage]);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(title) * 9, 44);
  gfx->print(title);

  switch (clockPage) {
    case SETPAGE_VOLUME: renderSettingsVolume(); break;
    case SETPAGE_VOLUME_CATS: renderSettingsVolumeCats(); break;
    case SETPAGE_BRIGHT: renderSettingsBright(); break;
    case SETPAGE_LANG: renderSettingsLang(); break;
    case SETPAGE_ABOUT: renderSettingsAbout(); break;
    default: renderSettingsTime(); break;
  }
  drawSettingsNav();
  drawSwipeHints(SWIPE_UP, false);  // any vertical swipe leaves; the page arrows already show the sideways swipes
  flushStampedFrame();
}

void settingsGoPage(int dir) {
  uint8_t np = settingsPageStep(clockPage, dir);
  if (np == clockPage) return;
  clockPage = np;
  clockDirty = true;
  sfxPlay(SFX_MENU);
}

void closeSettings() {
  clockOpen = false;
  markUiDirty();
  lockTouchBrief();
  sfxPlay(SFX_TAP);
}

void clockTap(int16_t x, int16_t y) {
  int nav = pagerNavHit(x, y);  // bottom row: previous / X (close, never applies the time) / next
  if (nav != 2) {
    if (nav < 0) settingsGoPage(-1);
    else if (nav > 0) settingsGoPage(1);
    else closeSettings();
    return;
  }
  if (clockPage == SETPAGE_TIME) {
    if (inRect(x, y, CLOCK_APPLY_X, CLOCK_APPLY_Y, CLOCK_APPLY_W, CLOCK_APPLY_H)) {
      applyClock();
      return;
    }
    if (y >= 190 && y <= 248) {  // fila de botones +/-
      if (x >= 104 && x < 162) clockH = (clockH + 23) % 24;
      else if (x >= 170 && x < 228) clockH = (clockH + 1) % 24;
      else if (x >= 252 && x < 310) clockM = (clockM + 59) % 60;
      else if (x >= 318 && x < 376) clockM = (clockM + 1) % 60;
      clockDirty = true;
    }
  } else if (clockPage == SETPAGE_VOLUME) {
    if (inRect(x, y, SET_TEST_X, SET_TEST_Y, SET_TEST_W, SET_TEST_H)) sfxPlayTest(SFX_LEVEL, true);
  } else if (clockPage == SETPAGE_BRIGHT) {
    if (inRect(x, y, SET_PSAVE_X, SET_PSAVE_Y, SET_PSAVE_W, SET_PSAVE_H)) {
      setPowerSave(!powerSave);
      clockDirty = true;
      sfxPlay(powerSave ? SFX_MENU : SFX_TAP);
    }
  } else if (clockPage == SETPAGE_LANG) {
    for (int i = 0; i < LANG_COUNT; i++) {
      int gx = (i % 2) ? SET_LANG_X1 : SET_LANG_X0;
      int gy = SET_LANG_Y0 + (i / 2) * SET_LANG_ROW;
      if (inRect(x, y, gx, gy, SET_LANG_W, SET_LANG_H)) {
        if (gLang != i) setLang((Lang)i);
        clockDirty = true;
        sfxPlay(SFX_TAP);
        return;
      }
    }
  } else if (inRect(x, y, SET_HELP_X, SET_HELP_Y, SET_HELP_W, SET_HELP_H)) {
    openHelp();
  }
}

// Slider on the current settings page under (x, y): 1 master volume, 2 brightness,
// 3 + VOLCAT_* category volume, 0 none.
uint8_t settingsSliderAt(int16_t x, int16_t y) {
  if (x < SET_SLIDER_X - 24 || x > SET_SLIDER_X + SET_SLIDER_W + 24) return 0;
  if (clockPage == SETPAGE_VOLUME && abs(y - SET_VOL_SLIDER_Y) <= SET_SLIDER_HIT / 2) return 1;
  if (clockPage == SETPAGE_BRIGHT && abs(y - SET_BRIGHT_SLIDER_Y) <= SET_SLIDER_HIT / 2) return 2;
  if (clockPage == SETPAGE_VOLUME_CATS) {
    for (int c = 0; c < VOLCAT_COUNT; c++)
      if (abs(y - (SET_CAT_Y0 + c * SET_CAT_STEP)) <= SET_SLIDER_HIT / 2) return 3 + c;
  }
  return 0;
}

// Drag handling for the sliders: owns the whole touch (no page swipe, no tap).
// Returns true while it consumed the sample.
bool settingsSliderTouch(bool pressed, int16_t x, int16_t y) {
  uint32_t now = millis();
  if (pressed && !sliderDrag) {
    if (wasPressed || dimStage > 0 || screenOff) return false;  // wake-up touches stay a plain wake
    sliderDrag = settingsSliderAt(x, y);
    if (!sliderDrag) return false;
    lastInteract = now;
    sliderDrawAt = 0;
  }
  if (!sliderDrag) return false;
  if (pressed) {
    lastInteract = now;
    bool bright = (sliderDrag == 2);
    int v = sliderValueFromX(x, SET_SLIDER_X, SET_SLIDER_W, bright ? BRIGHT_PCT_MIN : 0, bright ? BRIGHT_PCT_MAX : 100);
    if (bright) {
      brightPct = (uint8_t)v;
    } else {
      if (sliderDrag == 1) {
        if (v != audioVolume()) audioSetVolume((uint8_t)v);
      } else {
        audioSetCategoryVolume(sliderDrag - 3, (uint8_t)v);
      }
    }
    static uint8_t lastDrawn = 255;
    if (v != lastDrawn && now - sliderDrawAt >= 60) {
      lastDrawn = (uint8_t)v;
      sliderDrawAt = now;
      clockDirty = true;
    }
    return true;
  }
  if (sliderDrag == 2) {
    saveBrightPct();
  } else {
    audioSaveVolume();
    if (sliderDrag == 1) sfxPlayTest(SFX_LEVEL, true);  // master: independent of the categories
    else sfxPlayTest(SFX_TEST_FOR_CAT[sliderDrag - 3]);          // a sound that belongs to that category
  }
  sliderDrag = 0;
  clockDirty = true;
  return true;
}

// llama + numero de racha arriba a la izquierda
void drawStreakBadge() {
  if (pet.streak < 1) return;
  int x = 26, y = 16;
  gfx->fillTriangle(x + 8, y, x + 1, y + 17, x + 15, y + 17, UI_BAR_BAD);
  gfx->fillTriangle(x + 8, y + 7, x + 4, y + 17, x + 12, y + 17, UI_BAR_WARN);
  char s[6];
  snprintf(s, sizeof(s), "%u", pet.streak);
  gfx->setTextColor(inkColor());
  gfx->setTextSize(2);
  gfx->setCursor(x + 22, y + 2);
  gfx->print(s);
}

// banner temporal: medalla nueva o hito de racha
void drawCelebration() {
  const char *l1 = nullptr, *l2 = nullptr;
  char buf[20];
  if (pet.showMedal()) {
    for (int i = 0; i < MED_COUNT; i++)
      if (pet.newMedal & (1 << i)) { l2 = medalName(i); break; }
    l1 = T(S_MEDAL_BANNER);
  } else if (pet.showDexReward()) {
    l1 = T(S_NEW_FRAME);
    l2 = T((StrId)(S_RANK_TRAINER + pet.collectionRank()));
  } else if (pet.showMilestone()) {
    snprintf(buf, sizeof(buf), T(S_STREAK_DAYS_FMT), pet.streak);
    l1 = T(S_GREAT);
    l2 = buf;
  } else if (pet.showStepReward()) {
    l1 = T(S_STEP_REWARD);
    if (pet.lastStepReward() == STEP_REWARD_TRAIL_RANK) {
      snprintf(buf, sizeof(buf), T(S_TRAIL_RANK_FMT), pet.stepTrailRank());
      l2 = buf;
    } else if (pet.lastStepReward() == STEP_REWARD_ENERGY) {
      l2 = T(S_ITEM_ENERGY);
    } else if (pet.lastStepReward() == STEP_REWARD_TRAIN) {
      l2 = T(S_ITEM_TRAIN);
    } else {
      l2 = T(S_ITEM_SNACK);
    }
  }
  if (!l1) return;
  gfx->fillRoundRect(73, 150, 320, 96, 16, UI_BAR_WARN);
  gfx->drawRoundRect(73, 150, 320, 96, 16, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(l1) * 9, 176);
  gfx->print(l1);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(l2) * 6, 212);
  gfx->print(l2);
}

uint16_t collectionFrameColor(uint8_t frame) {
  static const uint16_t COLORS[] = {
    UI_TRACK, UI_BAR_WARN, UI_BAR_OK, 0x4C98, UI_BAR_BAD, 0xF3B7, 0x7B5C,
    0x7BEF, 0xD452, 0xFD20, 0x051D,
  };
  return COLORS[frame < sizeof(COLORS) / sizeof(COLORS[0]) ? frame : 0];
}

void drawCaughtBattleMarker(int x, int y) {
  // Gleicher 16er-Pokeball wie im Minispiel, 2x neben den Typ-Chips (32 px).
  drawMap(SPR_ICON_PLAY, 16, x, y, 2, false);
}

static void drawFrameCorner(int x, int y, int sx, int sy, uint16_t color, uint8_t len) {
  gfx->drawLine(x, y, x + sx * len, y, color);
  gfx->drawLine(x, y, x, y + sy * len, color);
}

void drawCollectionFrame(uint8_t frame) {
  // Rahmen liegen hinter dem Portrait: Der Sprite bleibt voll sichtbar und
  // die frueheren ueberlagernden Kreise koennen nicht wieder auftauchen.
  if (frame >= pet.unlockedCollectionFrameCount()) frame = 0;
  const int left = 108, right = 358, top = 94, bottom = 302;
  uint16_t color = collectionFrameColor(frame);
  uint8_t len = 22 + frame * 3;
  drawFrameCorner(left, top, 1, 1, color, len);
  drawFrameCorner(right, top, -1, 1, color, len);
  drawFrameCorner(left, bottom, 1, -1, color, len);
  drawFrameCorner(right, bottom, -1, -1, color, len);

  if (frame >= 1) {
    uint16_t accent = frame == 4 ? UI_BAR_WARN : color;
    gfx->fillCircle(left + len + 7, top, 3, accent);
    gfx->fillCircle(right - len - 7, top, 3, accent);
    gfx->fillCircle(left + len + 7, bottom, 3, accent);
    gfx->fillCircle(right - len - 7, bottom, 3, accent);
  }
  if (frame >= 2) {
    uint8_t inner = len - 6;
    drawFrameCorner(left + 6, top + 6, 1, 1, color, inner);
    drawFrameCorner(right - 6, top + 6, -1, 1, color, inner);
    drawFrameCorner(left + 6, bottom - 6, 1, -1, color, inner);
    drawFrameCorner(right - 6, bottom - 6, -1, -1, color, inner);
  }
  if (frame >= 3) {
    gfx->fillRect(CX - 3, top - 3, 6, 6, color);
    gfx->fillRect(CX - 3, bottom - 3, 6, 6, color);
  }
  if (frame >= 4) {
    gfx->drawLine(left + 2, top + len + 10, left + 10, top + len + 2, UI_BAR_WARN);
    gfx->drawLine(right - 2, top + len + 10, right - 10, top + len + 2, UI_BAR_WARN);
    gfx->drawLine(left + 2, bottom - len - 10, left + 10, bottom - len - 2, UI_BAR_WARN);
    gfx->drawLine(right - 2, bottom - len - 10, right - 10, bottom - len - 2, UI_BAR_WARN);
  }
  if (frame >= 5) {
    gfx->fillCircle(CX, top - 12, 3, UI_BAR_WARN);
    gfx->fillCircle(CX, bottom + 12, 3, UI_BAR_WARN);
    gfx->fillCircle(left - 12, CY, 3, UI_BAR_WARN);
    gfx->fillCircle(right + 12, CY, 3, UI_BAR_WARN);
  }
}

// medallas en la ficha: badge con etiqueta, color si conseguida
void drawMedalBadge(int x, int y, int i) {
  bool got = pet.hasMedal(1 << i);
  gfx->fillRoundRect(x, y, 100, 24, 6, got ? UI_BAR_OK : UI_TRACK);
  if (!got) gfx->drawRoundRect(x, y, 100, 24, 6, UI_TRACK);
  gfx->setTextColor(got ? UI_BG_DAY : 0x9492);
  gfx->setTextSize(2);
  gfx->setCursor(x + (100 - (int)strlen(medalLabel(i)) * 12) / 2, y + 5);
  gfx->print(medalLabel(i));
}

// pagina 0: perfil (retrato grande, identidad, racha, vinculo, baya)
void renderCardProfile() {
  const DexEntry &d = DEX_TBL[pet.speciesId];
  const char *nm = pet.nick[0] ? pet.nick : dexName(pet.speciesId);
  char head[26];
  snprintf(head, sizeof(head), T(S_NAME_FMT), pet.shiny ? "*" : "", nm, pet.level());
  gfx->setTextColor(d.accent);
  // auto-encoge: a tamano 3 los nombres largos no caben en la franja estrecha de
  // arriba de la pantalla redonda, asi que se cortaban por el borde
  int hlen = strlen(head);
  int hts = (hlen <= 11) ? 3 : 2;
  gfx->setTextSize(hts);
  gfx->setCursor(CX - hlen * (hts == 3 ? 9 : 6), hts == 3 ? 34 : 40);
  gfx->print(head);
  if (pet.nick[0]) {  // especie real bajo el apodo
    gfx->setTextColor(UI_TRACK);
    gfx->setTextSize(2);
    const char *speciesName = dexName(pet.speciesId);
    gfx->setCursor(CX - (strlen(speciesName) + 2) * 6, 64);
    gfx->printf("(%s)", speciesName);
  }

  drawCollectionFrame(pet.collectionFrame);
  if (pmd.loaded) drawPmdAct(PMD_IDLE, CX, 206, millis(), true, false, 4);

  // racha con llama
  int sx = 138, sy = 224;
  gfx->fillTriangle(sx + 8, sy, sx + 1, sy + 18, sx + 15, sy + 18, UI_BAR_BAD);
  gfx->fillTriangle(sx + 8, sy + 7, sx + 4, sy + 18, sx + 12, sy + 18, UI_BAR_WARN);
  char rl[30];
  snprintf(rl, sizeof(rl), T(S_STREAK_FMT), pet.streak, pet.bestStreak);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(sx + 24, sy + 2);
  gfx->print(rl);

  drawCardStat(258, T(S_VIN), pet.bond, 100, C565(0xd4, 0x52, 0x7e));

  const char *berry = !pet.berryKnown ? T(S_BERRY_UNK)
                      : pet.lovesBerry(0) ? T(S_BERRY_RED)
                      : pet.lovesBerry(1) ? T(S_BERRY_BLUE)
                                          : T(S_BERRY_GREEN);
  char info[40];
  snprintf(info, sizeof(info), T(S_INFO_FMT), berry,
           (unsigned long)(pet.ageMinutes / 1440));
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  ProfileRows pr = profileRows();
  gfx->setCursor(CX - strlen(info) * 6, pr.infoY);
  gfx->print(info);

  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(1);
  gfx->setCursor(CX - (int)strlen(T(S_RENAME_HINT)) * 3, pr.hintY);
  gfx->print(T(S_RENAME_HINT));

  const char *rank = T((StrId)(S_RANK_TRAINER + pet.collectionRank()));
  char known[22], frame[22];
  snprintf(known, sizeof(known), T(S_KNOWN_FMT), pet.knownDexCount(), DEX_COUNT);
  snprintf(frame, sizeof(frame), T(S_FRAME_FMT), pet.collectionFrame + 1, pet.unlockedCollectionFrameCount());
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(1);
  gfx->setCursor(CX - (int)strlen(T(S_COLLECTION)) * 3, pr.collectionY);
  gfx->print(T(S_COLLECTION));
  // rank and known count share one centred line so the small rows never crowd each other
  int rankLen = (int)strlen(rank), totalLen = rankLen + 2 + (int)strlen(known);
  gfx->setTextColor(collectionFrameColor(pet.collectionFrame));
  gfx->setCursor(CX - totalLen * 3, pr.rankY);
  gfx->print(rank);
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(CX - totalLen * 3 + (rankLen + 2) * 6, pr.rankY);
  gfx->print(known);

  drawSettingsCell(PROFILE_FRAME_PREV_X, PROFILE_FRAME_BTN_Y, PROFILE_FRAME_BTN_W, PROFILE_FRAME_BTN_H, UI_WHITE);
  drawSettingsLabel(PROFILE_FRAME_PREV_X, PROFILE_FRAME_BTN_Y, PROFILE_FRAME_BTN_W, PROFILE_FRAME_BTN_H, "<", 3, UI_INK);
  drawSettingsCell(PROFILE_FRAME_NEXT_X, PROFILE_FRAME_BTN_Y, PROFILE_FRAME_BTN_W, PROFILE_FRAME_BTN_H, UI_WHITE);
  drawSettingsLabel(PROFILE_FRAME_NEXT_X, PROFILE_FRAME_BTN_Y, PROFILE_FRAME_BTN_W, PROFILE_FRAME_BTN_H, ">", 3, UI_INK);
  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(1);
  gfx->setCursor(PROFILE_FRAME_PREV_X + PROFILE_FRAME_BTN_W / 2 - (int)strlen(frame) * 3, PROFILE_FRAME_LABEL_Y);
  gfx->print(frame);
  gfx->setTextSize(2);
}

StrId personalityNameId(PetPersonality p) {
  switch (p) {
    case PERS_PLAYFUL: return S_PERS_PLAYFUL;
    case PERS_BRAVE: return S_PERS_BRAVE;
    case PERS_CALM: return S_PERS_CALM;
    case PERS_LAZY: return S_PERS_LAZY;
    default: return S_PERS_BALANCED;
  }
}

StrId personalityHintId(PetPersonality p) {
  switch (p) {
    case PERS_PLAYFUL: return S_PERS_PLAYFUL_HINT;
    case PERS_BRAVE: return S_PERS_BRAVE_HINT;
    case PERS_CALM: return S_PERS_CALM_HINT;
    case PERS_LAZY: return S_PERS_LAZY_HINT;
    default: return S_PERS_BALANCED_HINT;
  }
}

uint16_t personalityColor(PetPersonality p) {
  switch (p) {
    case PERS_PLAYFUL: return UI_BAR_WARN;
    case PERS_BRAVE: return UI_BAR_BAD;
    case PERS_CALM: return 0x4C98;
    case PERS_LAZY: return 0xB3C8;
    default: return UI_BAR_OK;
  }
}

void drawPersonalityRecord(int x, int y, const char *label, uint16_t val, uint16_t color) {
  gfx->fillRoundRect(x, y, 118, 34, 8, UI_WHITE);
  gfx->drawRoundRect(x, y, 118, 34, 8, color);
  gfx->setTextColor(color);
  gfx->setTextSize(1);
  gfx->setCursor(x + 10, y + 6);
  gfx->print(label);
  char num[8];
  snprintf(num, sizeof(num), "%u", val);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(x + 118 - 12 - (int)strlen(num) * 12, y + 14);
  gfx->print(num);
}

// pagina 1: personalidad calculada + records largos, sin tocar balance
void renderCardPersonality() {
  PetPersonality pers = pet.personality();
  const char *title = T(S_PERSONALITY);
  const char *name = T(personalityNameId(pers));
  const char *hint = T(personalityHintId(pers));
  uint16_t col = personalityColor(pers);

  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(title) * 9, 44);
  gfx->print(title);

  gfx->fillRoundRect(62, 86, 342, 70, 16, col);
  gfx->setTextColor(UI_BG_DAY);
  int nts = (strlen(name) <= 10) ? 3 : 2;
  gfx->setTextSize(nts);
  gfx->setCursor(CX - strlen(name) * (nts == 3 ? 9 : 6), nts == 3 ? 104 : 111);
  gfx->print(name);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(hint) * 6, 136);
  gfx->print(hint);

  PersonalityRows pr = personalityRows();
  char age[20];
  snprintf(age, sizeof(age), T(S_AGE_DAYS_FMT), (unsigned long)(pet.ageMinutes / 1440));
  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(age) * 6, pr.ageY);
  gfx->print(age);

  drawCardStat(pr.bondY, T(S_VIN), pet.bond, 100, C565(0xd4, 0x52, 0x7e));
  drawCardStat(pr.joyY, T(S_BAR_JOY), pet.joy, 100, UI_BAR_WARN);

  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_RECORDS)) * 6, pr.recLabelY);
  gfx->print(T(S_RECORDS));
  drawPersonalityRecord(52, pr.recRowY[0], T(S_GAME_BALL), pet.gameHi, UI_BAR_OK);
  drawPersonalityRecord(178, pr.recRowY[0], T(S_GAME_CATCH), pet.catchHi, UI_BAR_WARN);
  drawPersonalityRecord(304, pr.recRowY[0], T(S_GAME_MEMO), pet.memoHi, 0x4C98);
  drawPersonalityRecord(52, pr.recRowY[1], T(S_GAME_CLEAN), pet.cleanHi, UI_BAR_OK);
  drawPersonalityRecord(178, pr.recRowY[1], T(S_GAME_TYPE), pet.typeHi, 0xF3B7);
  drawPersonalityRecord(304, pr.recRowY[1], T(S_BATTLE), pet.bestBattleStreak, UI_BAR_BAD);
}

StrId dailyGoalLabelId(uint8_t goalType) {
  switch (goalType) {
    case DAILY_GOAL_CARE: return S_GOAL_CARE;
    case DAILY_GOAL_PLAY: return S_GOAL_PLAY;
    case DAILY_GOAL_BATTLE: return S_GOAL_BATTLE;
    case DAILY_GOAL_CATCH: return S_GOAL_CATCH;
    case DAILY_GOAL_MEMO: return S_GOAL_MEMO;
    default: return S_GOAL_CARE;
  }
}

uint16_t dailyGoalColor(uint8_t goalType) {
  switch (goalType) {
    case DAILY_GOAL_CARE: return C565(0xd4, 0x52, 0x7e);
    case DAILY_GOAL_PLAY: return UI_BAR_WARN;
    case DAILY_GOAL_BATTLE: return UI_BAR_BAD;
    case DAILY_GOAL_CATCH: return UI_BAR_OK;
    case DAILY_GOAL_MEMO: return 0x4C98;
    default: return UI_INK;
  }
}

void drawDailyGoalRow(int y, uint8_t idx) {
  uint8_t type = pet.dailyGoalType[idx];
  uint8_t target = pet.dailyGoalTarget(type);
  uint8_t progress = pet.dailyGoalProgress[idx] > target ? target : pet.dailyGoalProgress[idx];
  bool done = pet.dailyGoalComplete(idx);
  uint16_t col = dailyGoalColor(type);
  gfx->fillRoundRect(58, y, 350, 52, 12, done ? col : UI_WHITE);
  gfx->drawRoundRect(58, y, 350, 52, 12, col);
  gfx->setTextSize(2);
  gfx->setTextColor(done ? UI_BG_DAY : UI_INK);
  gfx->setCursor(82, y + 18);
  gfx->print(T(dailyGoalLabelId(type)));

  char prog[12];
  snprintf(prog, sizeof(prog), "%u/%u", progress, target);
  gfx->setCursor(286, y + 18);
  gfx->print(done ? T(S_DONE) : prog);
  if (done) {
    gfx->fillCircle(374, y + 26, 12, UI_BG_DAY);
    gfx->setTextColor(col);
    gfx->setCursor(368, y + 18);
    gfx->print("v");
  }
}

// pagina 2: objetivos diarios
void renderCardDaily() {
  pet.ensureDailyGoals();
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_DAILY)) * 9, 44);
  gfx->print(T(S_DAILY));
  const char *phase = T(dayPhaseTextId(currentDayPhase()));
  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(phase) * 6, 74);
  gfx->print(phase);

  uint8_t done = 0;
  for (uint8_t i = 0; i < DAILY_GOAL_COUNT; i++) {
    if (pet.dailyGoalComplete(i)) done++;
    drawDailyGoalRow(104 + i * 70, i);
  }

  char bonus[24];
  snprintf(bonus, sizeof(bonus), "%s %u/%u", T(S_REWARD), done, DAILY_GOAL_COUNT);
  gfx->setTextColor(done == DAILY_GOAL_COUNT ? UI_BAR_OK : UI_TRACK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(bonus) * 6, 324);
  gfx->print(bonus);
}

#define BOX_ROWS 5

bool boxComesBefore(int16_t a, int16_t b) {
  if (boxSort == 1) {
    const DexEntry &da = DEX_TBL[a];
    const DexEntry &db = DEX_TBL[b];
    if (da.type1 != db.type1) return da.type1 < db.type1;
    if (da.type2 != db.type2) return da.type2 < db.type2;
  } else if (boxSort == 2) {
    bool ra = pet.isRegistered(a);
    bool rb = pet.isRegistered(b);
    if (ra != rb) return ra;
  }
  return a < b;
}

uint16_t boxBuildList(int16_t *out) {
  uint16_t n = 0;
  for (int16_t dex = 1; dex <= DEX_COUNT; dex++)
    if (pet.isCaught(dex)) out[n++] = dex;
  for (uint16_t i = 1; i < n; i++) {
    int16_t v = out[i];
    int j = i - 1;
    while (j >= 0 && boxComesBefore(v, out[j])) {
      out[j + 1] = out[j];
      j--;
    }
    out[j + 1] = v;
  }
  return n;
}

uint8_t boxPageCount() {
  uint16_t count = pet.caughtCount();
  uint8_t pages = (count + BOX_ROWS - 1) / BOX_ROWS;
  return pages > 0 ? pages : 1;
}

int16_t boxDexAt(uint16_t index) {
  int16_t list[DEX_COUNT];
  uint16_t n = boxBuildList(list);
  return index < n ? list[index] : 0;
}

const char *boxSortLabel() {
  if (boxSort == 1) return T(S_SORT_TYPE);
  if (boxSort == 2) return T(S_SORT_RAISED);
  return T(S_SORT_DEX);
}

void renderCardBox() {
  uint8_t pages = boxPageCount();
  if (boxPage >= pages) boxPage = pages - 1;

  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  BoxHeaderRows bh = boxHeaderRows();
  gfx->setCursor(CX - strlen(T(S_BOX)) * 9, bh.titleY);
  gfx->print(T(S_BOX));

  const char *sort = boxSortLabel();
  gfx->fillRoundRect(bh.chipX, bh.chipY, bh.chipW, bh.chipH, 9, UI_WHITE);
  gfx->drawRoundRect(bh.chipX, bh.chipY, bh.chipW, bh.chipH, 9, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(1);
  gfx->setCursor(bh.chipX + (bh.chipW - (int)strlen(sort) * 6) / 2, bh.chipY + 8);
  gfx->print(sort);

  char caught[24], known[24], goal[22];
  snprintf(caught, sizeof(caught), T(S_CAUGHT_COUNT_FMT), pet.caughtCount(), DEX_COUNT);
  snprintf(known, sizeof(known), T(S_KNOWN_FMT), pet.knownDexCount(), DEX_COUNT);
  snprintf(goal, sizeof(goal), T(S_DEX_GOAL_FMT), pet.nextDexGoal());
  gfx->setTextSize(2);
  gfx->setTextColor(UI_INK);
  gfx->setCursor(CX - (int)strlen(caught) * 6, bh.caughtY);
  gfx->print(caught);
  gfx->setTextSize(1);
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(100, bh.infoY);
  gfx->print(known);
  gfx->setCursor(366 - (int)strlen(goal) * 6, bh.infoY);
  gfx->print(goal);
  gfx->setTextSize(2);

  if (pet.caughtCount() == 0) {
    gfx->fillRoundRect(82, 178, 302, 72, 16, UI_WHITE);
    gfx->drawRoundRect(82, 178, 302, 72, 16, UI_TRACK);
    gfx->setTextColor(UI_TRACK);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(T(S_NO_CATCHES)) * 6, 207);
    gfx->print(T(S_NO_CATCHES));
    return;
  }

  int16_t boxList[DEX_COUNT];
  uint16_t boxCount = boxBuildList(boxList);
  uint16_t first = (uint16_t)boxPage * BOX_ROWS;
  for (uint8_t i = 0; i < BOX_ROWS; i++) {
    uint16_t index = first + i;
    int16_t dex = index < boxCount ? boxList[index] : 0;
    if (dex <= 0) break;
    const DexEntry &d = DEX_TBL[dex];
    int y = 122 + i * 42;
    bool raised = pet.isRegistered(dex);
    gfx->fillRoundRect(58, y, 350, 34, 9, UI_WHITE);
    gfx->drawRoundRect(58, y, 350, 34, 9, d.accent);
    char name[24];
    snprintf(name, sizeof(name), "#%03d %s", dex, dexName(dex));
    int ts = strlen(name) <= 16 ? 2 : 1;
    gfx->setTextSize(ts);
    gfx->setTextColor(UI_INK);
    gfx->setCursor(72, y + (ts == 2 ? 7 : 5));
    gfx->print(name);
    char types[22];
    typeText(types, sizeof(types), d);
    gfx->setTextSize(1);
    gfx->setTextColor(battleTypeColor(d.type1));
    gfx->setCursor(72, y + 24);
    gfx->print(types);
    if (raised) {
      gfx->setTextColor(UI_BAR_OK);
      gfx->setCursor(330, y + 15);
      gfx->print(T(S_RAISED_MARK));
    }
  }
  gfx->fillRoundRect(76, BOX_PAGER_Y, 94, BOX_PAGER_H, 11, boxPage > 0 ? UI_TRACK : C565(0xe4, 0xe8, 0xee));
  gfx->fillRoundRect(296, BOX_PAGER_Y, 94, BOX_PAGER_H, 11, boxPage + 1 < pages ? UI_TRACK : C565(0xe4, 0xe8, 0xee));
  gfx->setTextColor(UI_BG_DAY);
  gfx->setTextSize(3);
  gfx->setCursor(111, BOX_PAGER_Y + 5);
  gfx->print("<");
  gfx->setCursor(331, BOX_PAGER_Y + 5);
  gfx->print(">");
  char pg[12];
  snprintf(pg, sizeof(pg), T(S_PAGE_FMT), boxPage + 1, pages);
  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(pg) * 6, BOX_PAGER_Y + 9);
  gfx->print(pg);
}

// pagina 3: combate (4 barras + botones)
void renderCardStats() {
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_BATTLE)) * 9, 48);
  gfx->print(T(S_BATTLE));

  drawCardStat(112, T(S_STAT_ATK), pet.atkStat(), 260, UI_BAR_BAD);
  drawCardStat(150, T(S_STAT_DEF), pet.defStat(), 260, 0x4C98);
  drawCardStat(188, T(S_STAT_SPE), pet.speStat(), 260, UI_BAR_WARN);
  drawCardStat(226, T(S_STAT_WGT), pet.weight, 100, 0xB3C8);

  char wl[20], bs[18], bb[16];
  snprintf(wl, sizeof(wl), T(S_WL_FMT), pet.battleWins, pet.battleLosses);
  snprintf(bs, sizeof(bs), T(S_BSTREAK_FMT), pet.battleStreak);
  snprintf(bb, sizeof(bb), T(S_BBEST_FMT), pet.bestBattleStreak);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(74, 266);
  gfx->print(wl);
  gfx->setCursor(210, 266);
  gfx->print(bs);
  gfx->setCursor(334, 266);
  gfx->print(bb);

  gfx->fillRoundRect(96, STATS_WILD_Y, 274, STATS_BTN_H, 11, 0x4C98);
  gfx->setTextColor(UI_BG_DAY);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_WILD_BATTLE)) * 6, STATS_WILD_Y + 11);
  gfx->print(T(S_WILD_BATTLE));

  // boton: saco de entrenamiento de fuerza
  gfx->fillRoundRect(96, STATS_TRAIN_Y, 274, STATS_BTN_H, 11, UI_BAR_BAD);
  gfx->setTextColor(UI_BG_DAY);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_TRAIN_STR)) * 6, STATS_TRAIN_Y + 11);
  gfx->print(T(S_TRAIN_STR));
}

// pagina 2: medallas con etiqueta descriptiva
void renderCardMedals() {
  int got = 0;
  for (int i = 0; i < MED_COUNT; i++)
    if (pet.hasMedal(1 << i)) got++;
  char head[20];
  snprintf(head, sizeof(head), T(S_MEDALS_FMT), got, MED_COUNT);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(head) * 9, 48);
  gfx->print(head);

  for (int i = 0; i < MED_COUNT; i++) {
    int x = 28 + (i % 2) * 206, y = 104 + (i / 2) * 54;
    bool g = pet.hasMedal(1 << i);
    gfx->fillRoundRect(x, y, 196, 44, 10, g ? UI_BAR_OK : UI_TRACK);
    if (g) {  // marca de conseguida
      gfx->fillCircle(x + 22, y + 22, 11, UI_BG_DAY);
      gfx->setTextColor(UI_BAR_OK);
      gfx->setTextSize(2);
      gfx->setCursor(x + 16, y + 13);
      gfx->print("v");
    }
    gfx->setTextColor(g ? UI_BG_DAY : 0x8410);
    int mts = medalTextSize((int)strlen(medalDesc(i)));
    gfx->setTextSize(mts);
    gfx->setCursor(x + 44, y + (mts == 2 ? 14 : 18));
    gfx->print(medalDesc(i));
  }
}

// pagina 3: progreso (nivel, evolucion, descuidos) — saca a la luz mecanicas
// que antes eran invisibles (cuanto falta para subir/evolucionar y por que)
void renderCardProgress() {
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - strlen(T(S_PROGRESS)) * 9, 44);
  gfx->print(T(S_PROGRESS));

  // nivel grande
  char lv[10];
  snprintf(lv, sizeof(lv), T(S_LVL_FMT), pet.level());
  gfx->setTextSize(5);
  gfx->setCursor(CX - strlen(lv) * 15, 86);
  gfx->print(lv);

  // barra de progreso al siguiente nivel (1 nivel = 60 min de juego)
  uint8_t into = pet.ageMinutes % MINUTES_PER_LEVEL;
  int bx = 93, bw = 280, by = 158, bh = 22;
  gfx->fillRoundRect(bx, by, bw, bh, 6, UI_TRACK);
  int fw = (bw - 4) * into / MINUTES_PER_LEVEL;
  if (fw > 0) gfx->fillRoundRect(bx + 2, by + 2, fw, bh - 4, 5, UI_BAR_OK);
  char nx[26];
  snprintf(nx, sizeof(nx), T(S_NEXT_LVL_FMT), MINUTES_PER_LEVEL - into, pet.level() + 1);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(nx) * 6, by + 32);
  gfx->print(nx);

  // estado de evolucion
  gfx->setTextColor(UI_TRACK);
  gfx->setCursor(CX - strlen(T(S_EVO_LABEL)) * 6, 230);
  gfx->print(T(S_EVO_LABEL));
  char evoBuf[28];
  const char *evo;
  uint16_t evoCol = UI_INK;
  if (!pet.hasEvolutionPath(pet.speciesId)) {
    evo = T(S_FINAL_FORM);
  } else {
    int needed = pet.evolutionRequiredLevel();
    if (pet.evolutionUnlocked()) {
      if (pet.canEvolveNow()) { evo = T(S_EVO_READY); evoCol = UI_BAR_OK; }
      else { evo = T(S_EVO_BLOCKED); evoCol = UI_BAR_BAD; }
    } else if (pet.level() >= needed) {
      evo = T(pet.evolutionNeedsMoreBond() ? S_EVO_NEED_BOND : S_EVO_BLOCKED);
      evoCol = UI_BAR_BAD;
    } else {
      snprintf(evoBuf, sizeof(evoBuf), T(S_EVO_IN_FMT), needed - pet.level());
      evo = evoBuf;
    }
  }
  gfx->setTextColor(evoCol);
  gfx->setCursor(CX - strlen(evo) * 6, 256);
  gfx->print(evo);

  // descuidos (retrasan la evolucion)
  char ms[24];
  snprintf(ms, sizeof(ms), T(S_MISTAKES_FMT), pet.careMistakes);
  gfx->setTextColor(pet.careMistakes > 0 ? UI_BAR_BAD : UI_INK);
  gfx->setCursor(CX - strlen(ms) * 6, 312);
  gfx->print(ms);
}

StrId stepRewardTextId(uint8_t index) {
  if (index == 0) return S_ITEM_SNACK;
  if (index == 1) return S_ITEM_ENERGY;
  return S_ITEM_TRAIN;
}

StrId expeditionItemText(ExpeditionItem item) {
  switch (item) {
    case EXP_ITEM_SNACK: return S_ITEM_SNACK;
    case EXP_ITEM_ENERGY: return S_ITEM_ENERGY;
    case EXP_ITEM_CARE: return S_ITEM_CARE;
    case EXP_ITEM_TRAIN: return S_ITEM_TRAIN;
    default: return S_WAIT;
  }
}

uint16_t expeditionSiteColor(ExpeditionSite site) {
  return site == EXP_SITE_VOLCANO ? UI_BAR_BAD : site == EXP_SITE_FOREST ? UI_BAR_OK : 0x4C98;
}

uint16_t expeditionItemColor(ExpeditionItem item) {
  switch (item) {
    case EXP_ITEM_SNACK: return UI_BAR_WARN;
    case EXP_ITEM_ENERGY: return 0x4C98;
    case EXP_ITEM_CARE: return UI_BAR_OK;
    case EXP_ITEM_TRAIN: return UI_BAR_BAD;
    default: return UI_TRACK;
  }
}

// The RTC read is an I2C transaction; the main screen asks for the time many times per
// frame (badge, scenery, pet behaviour), so the value is cached for a quarter of a second.
uint32_t expeditionNowEpoch() {
  static uint32_t cached = 0, cachedAt = 0;
  uint32_t ms = millis();
  if (cached && ms - cachedAt < 250UL) return cached;
  uint32_t nowEpoch = rtcEpoch();
  cached = nowEpoch ? nowEpoch : pet.lastSeenEpoch;
  cachedAt = ms;
  return cached;
}

// Scenery biome of the main screen: the destination while a trip is away or unclaimed.
uint8_t mainSceneBiome() {
  return adventureSceneBiome(pet, pet.isEgg() ? 0 : DEX_TBL[pet.speciesId].biome);
}

// ---------- Adventure badge (top left of the main screen) ----------

// Main-screen elements that own the touch or the top area hide the badge.
static bool adventureOverlayUp() {
  return cardOpen || gameOpen || sackOpen || battleOpen || galleryOpen || kbOpen || clockOpen || helpOpen ||
         adventureOpen || gameMenuOpen || feedMenuUntil || confirmUntil || choiceKind || bathUntil ||
         petEventUntil || wildPromptUntil || pet.evolving();
}

static uint8_t adventureBadgeNow() {
  return adventureBadgeState(pet, expeditionNowEpoch(), adventureOverlayUp());
}

bool inAdventureBadgeHit(int16_t x, int16_t y) {
  bool cta = pet.wantEvolveButton() || pet.canRunawayNow() || pet.wantFarewellButton();
  return adventureBadgeNow() != ADV_BADGE_HIDDEN && advBadgeHit(x, y, cta);
}

// Treasure chest from primitives, 14 x 12 units of s pixels with its top-left at (x, y).
// open lifts the lid by lift units (0 = closed).
void drawAdventureChest(int x, int y, int s, int lift) {
  uint16_t wood = C565(0xb0, 0x76, 0x34), lid = C565(0x8c, 0x56, 0x22), gold = C565(0xf2, 0xc0, 0x3a);
  gfx->fillRect(x, y + 5 * s, 14 * s, 7 * s, wood);
  gfx->fillRoundRect(x, y - lift * s, 14 * s, 6 * s, s * 2, lid);
  gfx->fillRect(x + 6 * s, y - lift * s, 2 * s, 6 * s + (lift ? 0 : s), gold);
  gfx->fillRect(x + 6 * s, y + 6 * s, 2 * s, 6 * s, gold);
  if (!lift) gfx->fillRect(x + 6 * s, y + 3 * s, 2 * s, 3 * s, gold);
  if (s >= 2) {
    gfx->drawRect(x, y + 5 * s, 14 * s, 7 * s, UI_INK);
    gfx->drawRoundRect(x, y - lift * s, 14 * s, 6 * s, s * 2, UI_INK);
  } else {
    gfx->drawFastHLine(x, y + 5, 14, UI_INK);
  }
}

// Compass from primitives: double ring, tick marks and a diagonal needle (red tip).
static void drawAdventureCompass(int cx, int cy, int r) {
  gfx->drawCircle(cx, cy, r, UI_WHITE);
  gfx->drawCircle(cx, cy, r - 1, UI_WHITE);
  gfx->fillRect(cx - 1, cy - r + 2, 3, 4, UI_WHITE);
  gfx->fillRect(cx - 1, cy + r - 5, 3, 4, UI_WHITE);
  gfx->fillRect(cx - r + 2, cy - 1, 4, 3, UI_WHITE);
  gfx->fillRect(cx + r - 5, cy - 1, 4, 3, UI_WHITE);
  int n = r * 2 / 3, w = r / 4 + 1;
  gfx->fillTriangle(cx + n, cy - n, cx + w, cy + w, cx - w, cy - w, UI_BAR_BAD);
  gfx->fillTriangle(cx - n, cy + n, cx + w, cy + w, cx - w, cy - w, UI_WHITE);
}

// Progress ring: a 3 px track plus a clockwise arc from the top.
static void drawAdventureRing(int cx, int cy, int r, uint16_t permille, uint16_t col) {
  uint16_t track = C565(0x4a, 0x54, 0x6c);
  for (int d = 0; d < 3; d++) gfx->drawCircle(cx, cy, r - d, track);
  int steps = (int)permille * 72 / 1000;
  for (int k = 0; k < steps; k++) {
    float a = -1.5707963f + k * 0.08726646f;
    int px = cx + (int)lroundf(cosf(a) * (r - 1)), py = cy + (int)lroundf(sinf(a) * (r - 1));
    gfx->fillRect(px - 1, py - 1, 3, 3, col);
  }
}

// Small glyph of the destination inside the ring: waves, a volcano or a tree.
static void drawAdventureSiteGlyph(int cx, int cy, uint8_t site) {
  if (site == EXP_SITE_VOLCANO) {
    gfx->fillTriangle(cx - 8, cy + 7, cx + 8, cy + 7, cx, cy - 7, UI_WHITE);
    gfx->fillRect(cx - 2, cy - 7, 5, 3, UI_BAR_BAD);
  } else if (site == EXP_SITE_FOREST) {
    gfx->fillTriangle(cx - 7, cy + 2, cx + 7, cy + 2, cx, cy - 8, UI_WHITE);
    gfx->fillTriangle(cx - 8, cy + 8, cx + 8, cy + 8, cx, cy - 2, UI_WHITE);
    gfx->fillRect(cx - 1, cy + 8, 3, 3, UI_WHITE);
  } else {
    for (int i = 0; i < 3; i++) {
      gfx->fillRect(cx - 8, cy - 6 + i * 6, 6, 2, UI_WHITE);
      gfx->fillRect(cx - 2, cy - 4 + i * 6, 6, 2, UI_WHITE);
      gfx->fillRect(cx + 4, cy - 6 + i * 6, 5, 2, UI_WHITE);
    }
  }
}

// Blends the dark panel colour over the framebuffer inside a convex quad (scanline spans, no
// allocation): alpha in 32nds. Reads and writes about 6.4k pixels per frame.
static void blendPolyDark(const AdvPoint *p, uint16_t color, uint8_t alpha32) {
  uint16_t *fb = gfx->getFramebuffer();
  if (!fb) return;
  int y0 = p[0].y, y1 = p[0].y;
  for (int i = 1; i < 4; i++) { if (p[i].y < y0) y0 = p[i].y; if (p[i].y > y1) y1 = p[i].y; }
  uint32_t c = (uint32_t)color;
  c = (c | (c << 16)) & 0x07E0F81FUL;
  for (int y = y0; y <= y1; y++) {
    int xl = 466, xr = -1;
    for (int i = 0; i < 4; i++) {  // crossings of this scanline with the edges
      const AdvPoint &a = p[i], &b = p[(i + 1) % 4];
      if ((y < a.y && y < b.y) || (y > a.y && y > b.y) || a.y == b.y) continue;
      int x = a.x + (b.x - a.x) * (y - a.y) / (b.y - a.y);
      if (x < xl) xl = x;
      if (x > xr) xr = x;
    }
    if (xl < 0) xl = 0;
    if (xr > 465) xr = 465;
    uint16_t *row = fb + (size_t)y * 466;
    for (int x = xl; x <= xr; x++) {
      uint32_t d = row[x];
      d = (d | (d << 16)) & 0x07E0F81FUL;
      uint32_t m = (c * alpha32 + d * (32 - alpha32)) >> 5;
      m &= 0x07E0F81FUL;
      row[x] = (uint16_t)(m | (m >> 16));
    }
  }
}

// Text with a dark one-pixel shadow so it stays readable on bright scenery. Each glyph stays upright
// but steps down along the slope of the badge's bottom edge.
static void printBadgeText(const char *t, int cx, int midY, uint8_t size) {
  int n = (int)strlen(t), cw = size == 1 ? 7 : 6 * size, x = cx - n * cw / 2, y = midY - 7 * size / 2;
  uint16_t shadow = C565(0x0a, 0x10, 0x20);
  gfx->setTextSize(size);
  for (int pass = 0; pass < 2; pass++) {
    gfx->setTextColor(pass == 0 ? shadow : UI_WHITE);
    int o = pass == 0 ? 1 : 0;
    for (int i = 0; i < n; i++) {
      int gx = x + i * cw, gy = y + advBadgeTextDy(gx + cw / 2, cx);
      gfx->setCursor(gx + o, gy + o);
      gfx->print(t[i]);
      if (size == 1) { gfx->setCursor(gx + 1 + o, gy + o); gfx->print(t[i]); }  // faux bold for the thin size-1 font
    }
  }
}

void drawAdventureBadge() {
  uint32_t nowEpoch = expeditionNowEpoch();
  uint8_t state = adventureBadgeState(pet, nowEpoch, adventureOverlayUp());
  if (state == ADV_BADGE_HIDDEN) return;

  const AdvPoint *p = ADV_BADGE_POLY;
  uint16_t accent = state == ADV_BADGE_READY ? UI_BAR_OK : state == ADV_BADGE_AWAY ? 0x4C98 : UI_BAR_WARN;
  blendPolyDark(p, C565(0x10, 0x18, 0x30), 19);  // about 60 % panel colour, 40 % scenery
  uint16_t rim = C565(0xe4, 0xe8, 0xf2);
  for (int x = 0; x <= p[1].x; x++) {
    int ty = p[0].y + (x - p[0].x) * (p[1].y - p[0].y) / (p[1].x - p[0].x);
    gfx->drawFastVLine(x, ty, 2, rim);
    if (x < p[1].x) gfx->drawFastVLine(x, ty + 2, 4, accent);
  }
  for (int d = 0; d < 2; d++) {
    gfx->drawLine(p[1].x - d, p[1].y, p[2].x - d, p[2].y, rim);
    gfx->drawLine(p[2].x, p[2].y - d, p[3].x, p[3].y - d, rim);
  }

  const int iy = ADV_BADGE_ICON_Y, ix = advBadgeCenterX(iy);
  char label[12];
  if (state == ADV_BADGE_AWAY) {
    drawAdventureRing(ix, iy, 19, adventureProgressPermille(pet, nowEpoch), accent);
    drawAdventureSiteGlyph(ix, iy, pet.expeditionSite);
    adventureTimeLeftText(label, sizeof(label), adventureSecondsLeft(pet, nowEpoch));
  } else if (state == ADV_BADGE_READY) {
    drawAdventureChest(ix - 20, iy - 12 - adventureBounce(millis()) / 2, 3, 0);  // 42x36 chest, hops 1 px
    snprintf(label, sizeof(label), "%s", T(S_EXP_READY));
  } else {
    drawAdventureCompass(ix, iy, 17);
    snprintf(label, sizeof(label), "%s", T(S_ADV_BADGE));
  }
  printBadgeText(label, advBadgeCenterX(ADV_BADGE_TEXT_MID_Y), ADV_BADGE_TEXT_MID_Y, advBadgeTextSize((int)strlen(label)));
}

// Icons of the guide's icon list pages, from the same helpers as the buttons, the BAG page and
// the badge (no assets).
void drawHelpIcon(uint8_t id, int cx, int cy) {
  uint16_t dark = C565(0x14, 0x1c, 0x32);
  if (id >= HELPICON_FOOD && id <= HELPICON_CLEAN) {
    static const char *const *const ICONS[4] = { SPR_ICON_FOOD, SPR_ICON_PLAY, SPR_ICON_LIGHT, SPR_ICON_CLEAN };
    gfx->fillRoundRect(cx - 19, cy - 19, 38, 38, 10, UI_WHITE);
    gfx->drawRoundRect(cx - 19, cy - 19, 38, 38, 10, UI_INK);
    drawMap(ICONS[id - HELPICON_FOOD], 16, cx - 16, cy - 16, 2, false);
  } else if (id >= HELPICON_ITEM_SNACK && id <= HELPICON_ITEM_TRAIN) {
    drawAdventureItemIcon(cx, cy, id - HELPICON_ITEM_SNACK, 16, false);
  } else if (id == HELPICON_COMPASS) {
    gfx->fillCircle(cx, cy, 18, dark);
    drawAdventureCompass(cx, cy, 14);
  } else if (id == HELPICON_RING) {
    gfx->fillCircle(cx, cy, 18, dark);
    drawAdventureRing(cx, cy, 17, 650, 0x4C98);
    gfx->fillRect(cx - 1, cy - 8, 3, 9, UI_WHITE);  // clock hands
    gfx->fillRect(cx - 1, cy, 7, 3, UI_WHITE);
  } else if (id == HELPICON_CHEST) {
    drawAdventureChest(cx - 14, cy - 12, 2, 0);
  }
}

void renderExpeditionTrainChoice() {
  gfx->fillRoundRect(58, 118, 350, 190, 14, UI_WHITE);
  gfx->drawRoundRect(58, 118, 350, 190, 14, UI_INK);
  const char *title = T(S_ITEM_TRAIN);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(title) * 6, 136);
  gfx->print(title);

  const StrId labels[3] = { S_TRAIN_ATK, S_TRAIN_DEF, S_TRAIN_SPE };
  const uint8_t values[3] = { pet.trAtk, pet.trDef, pet.trSpe };
  const uint16_t cols[3] = { UI_BAR_BAD, 0x4C98, UI_BAR_WARN };
  for (uint8_t i = 0; i < 3; i++) {
    int x = 74 + i * 108;
    bool usable = values[i] < 100;
    gfx->fillRoundRect(x, 172, 102, 66, 9, usable ? cols[i] : UI_TRACK);
    gfx->setTextColor(UI_BG_DAY);
    gfx->setTextSize(2);
    const char *label = T(labels[i]);
    gfx->setCursor(x + (102 - (int)strlen(label) * 12) / 2, 184);
    gfx->print(label);
    if (usable) {
      gfx->setTextSize(1);
      gfx->setCursor(x + 37, 210);
      gfx->print("+2");
    } else {
      const char *maxed = T(S_ITEM_MAXED);
      gfx->setTextSize(1);
      gfx->setCursor(x + (102 - (int)strlen(maxed) * 6) / 2, 210);
      gfx->print(maxed);
    }
  }
  gfx->setTextColor(UI_TRACK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_BACK)) * 6, 268);
  gfx->print(T(S_BACK));
}

// Tap while the training-token stat chooser is up: picks a stat or dismisses the chooser.
void expeditionTrainChoiceTap(int16_t x, int16_t y) {
  if (y >= 172 && y <= 238 && x >= 74 && x <= 398) {
    int8_t stat = (x - 74) / 108;
    if (stat > TRAIN_STAT_SPE || !pet.useExpeditionItem(EXP_ITEM_TRAIN, stat)) sfxPlay(SFX_DENY);
    else sfxPlay(SFX_ITEM_USE);
    expeditionTrainChoiceOpen = false;
    adventureDirty = true;
    lockTouchBrief();
    return;
  }
  expeditionTrainChoiceOpen = false;
  adventureDirty = true;
  sfxPlay(SFX_TAP);
}

// ---------- Adventure hub: destinations, trip, bag and journal pages ----------

// Item icon from primitives inside a disc of radius r (dim = greyed out).
void drawAdventureItemIcon(int cx, int cy, uint8_t item, int r, bool dim) {
  uint16_t col = dim ? UI_TRACK : expeditionItemColor((ExpeditionItem)item);
  gfx->fillCircle(cx, cy, r, col);
  int u = r / 4 < 2 ? 2 : r / 4;
  if (item == EXP_ITEM_SNACK) {
    gfx->fillCircle(cx, cy, r / 2 + 1, UI_WHITE);
    gfx->fillCircle(cx - u, cy - u / 2, 1 + u / 3, col);
    gfx->fillCircle(cx + u, cy - u, 1 + u / 3, col);
    gfx->fillCircle(cx, cy + u, 1 + u / 3, col);
  } else if (item == EXP_ITEM_ENERGY) {
    gfx->fillTriangle(cx + u, cy - r / 2, cx - u - u / 2, cy + 1, cx + 1, cy + 1, UI_WHITE);
    gfx->fillTriangle(cx - 1, cy - 1, cx + u + u / 2, cy - 1, cx - u, cy + r / 2, UI_WHITE);
  } else if (item == EXP_ITEM_CARE) {
    gfx->fillRect(cx - u / 2, cy - r / 2, u + 1, r, UI_WHITE);
    gfx->fillRect(cx - r / 2, cy - u / 2, r, u + 1, UI_WHITE);
  } else {
    gfx->fillRect(cx - r / 2, cy - u / 2, r, u, UI_WHITE);
    gfx->fillRect(cx - r / 2 - 1, cy - u, u, 2 * u, UI_WHITE);
    gfx->fillRect(cx + r / 2 - u + 1, cy - u, u, 2 * u, UI_WHITE);
  }
}

static void drawAdventureMiniBall(int cx, int cy, int r) {
  gfx->fillCircle(cx, cy, r, UI_BAR_BAD);
  for (int dy = 1; dy <= r; dy++) {
    int w = (int)sqrtf((float)(r * r - dy * dy));
    gfx->fillRect(cx - w, cy + dy, 2 * w + 1, 1, UI_WHITE);
  }
  gfx->fillRect(cx - r, cy - 1, 2 * r + 1, 3, UI_INK);
  gfx->drawCircle(cx, cy, r, UI_INK);
  gfx->fillCircle(cx, cy, r / 3 + 1, UI_WHITE);
  gfx->drawCircle(cx, cy, r / 3 + 1, UI_INK);
}

// White rounded plate with an ink border behind text over the scenery.
static void drawAdventurePlate(const AdvRect &r, uint16_t border) {
  gfx->fillRoundRect(r.x, r.y, r.w, r.h, 10, UI_WHITE);
  gfx->drawRoundRect(r.x, r.y, r.w, r.h, 10, border);
}

static void drawAdventureRibbon(const AdvRect &r, uint8_t site) {
  drawSettingsCell(r.x, r.y, r.w, r.h, expeditionSiteColor((ExpeditionSite)site));
  drawSettingsLabel(r.x, r.y, r.w, r.h, T(adventureDest(site).name), 3, UI_WHITE);
}

// Text centred in a plate, at the largest size that fits.
static void drawAdventurePlateText(const AdvRect &r, const char *text, uint16_t color) {
  drawSettingsLabel(r.x, r.y, r.w, r.h, text, advFitSize((int)strlen(text), r.w - 12), color);
}

static void drawAdventureDestPage(const AdvDest &d, uint32_t epoch) {
  const AdvRect *R = ADV_RECTS_DEST;
  drawScene(d.biome, millis(), gNight);
  drawAdventureRibbon(R[ADV_D_NAME], d.site);

  const AdvRect &f = R[ADV_D_FINDS];
  drawAdventurePlate(f, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(1);
  gfx->setCursor(f.x + 10, f.y + f.h / 2 - 3);
  gfx->print(T(S_ADV_FINDS));
  for (uint8_t i = 0; i < d.findCount; i++) drawAdventureItemIcon(f.x + 84 + i * 40, f.y + f.h / 2, d.finds[i], 14, false);

  uint8_t mask = adventureChipMask(pet, epoch);
  adventureChip = adventureChipPick(adventureChip, mask);
  for (uint8_t i = 0; i < ADV_CHIP_COUNT; i++) {
    const AdvRect &c = R[ADV_D_CHIP0 + i];
    bool ok = mask & (1 << i);
    uint16_t col = i == 0 ? UI_BAR_OK : i == 1 ? 0x4C98 : UI_BAR_BAD;
    if (ok && i == adventureChip) {
      gfx->drawRoundRect(c.x - 3, c.y - 3, c.w + 6, c.h + 6, 12, UI_INK);
      gfx->drawRoundRect(c.x - 4, c.y - 4, c.w + 8, c.h + 8, 13, UI_INK);
    }
    gfx->fillRoundRect(c.x, c.y, c.w, c.h, 10, ok ? col : UI_TRACK);
    drawSettingsLabel(c.x, c.y + 8, c.w, 14, T(ADV_CHIP_LABEL[i]), 2, UI_WHITE);
    char cost[14];
    snprintf(cost, sizeof(cost), "-%u %s", Pet::expeditionEnergyCost(ADV_CHIP_MINUTES[i]), T(S_BAR_ENE));
    drawSettingsLabel(c.x, c.y + 34, c.w, 8, cost, 1, UI_WHITE);
  }

  uint8_t minutes = ADV_CHIP_MINUTES[adventureChip];
  uint8_t reason = adventureGoReason(pet, minutes, epoch);
  const AdvRect &go = R[ADV_D_GO];
  drawSettingsCell(go.x, go.y, go.w, go.h, reason == ADV_GO_OK ? UI_BAR_OK : UI_TRACK);
  drawSettingsLabel(go.x, go.y, go.w, go.h, T(S_ADV_GO), 4, reason == ADV_GO_OK ? UI_BG_DAY : UI_WHITE);

  char hint[28];
  const char *text = hint;
  if (reason == ADV_GO_OK) snprintf(hint, sizeof(hint), T(S_ADV_WALK_FMT), 0, Pet::expeditionStepGoal(minutes));
  else if (reason == ADV_GO_NEED_ENERGY) snprintf(hint, sizeof(hint), T(S_NEED_ENE_FMT), Pet::expeditionEnergyCost(minutes));
  else text = T(reason == ADV_GO_AWAY ? S_ADV_AWAY_HINT : reason == ADV_GO_READY ? S_ADV_READY_HINT :
                reason == ADV_GO_SLEEPING ? S_ADV_SLEEP_HINT : reason == ADV_GO_BAG_FULL ? S_INV_FULL : S_ADV_BLOCKED_HINT);
  drawAdventurePlate(R[ADV_D_HINT], reason == ADV_GO_OK ? UI_INK : UI_BAR_BAD);
  drawAdventurePlateText(R[ADV_D_HINT], text, reason == ADV_GO_OK ? UI_INK : UI_BAR_BAD);
}

static void drawAdventureTripPage(uint32_t epoch) {
  const AdvRect *R = ADV_RECTS_TRIP;
  uint8_t site = pet.expeditionSite < EXPEDITION_SITE_COUNT ? pet.expeditionSite : EXP_SITE_COAST;
  drawScene(adventureDest(site).biome, millis(), gNight);
  drawAdventureRibbon(R[ADV_T_NAME], site);
  bool ready = pet.expeditionReady(epoch);

  char left[12];
  if (ready) snprintf(left, sizeof(left), "%s", T(S_EXP_READY));
  else adventureTimeLeftText(left, sizeof(left), adventureSecondsLeft(pet, epoch));
  drawAdventurePlate(R[ADV_T_TIME], ready ? UI_BAR_OK : 0x4C98);
  drawSettingsLabel(R[ADV_T_TIME].x, R[ADV_T_TIME].y, R[ADV_T_TIME].w, R[ADV_T_TIME].h, left, 4, ready ? UI_BAR_OK : 0x4C98);

  // path with the pet marker (a pokeball) at the trip progress
  const AdvRect &pr = R[ADV_T_PATH];
  drawAdventurePlate(pr, UI_INK);
  static const int16_t PX[5] = { 94, 150, 214, 282, 340 }, PY[5] = { 184, 160, 186, 158, 182 };
  uint16_t prog = ready ? 1000 : adventureProgressPermille(pet, epoch);
  int seg = prog * 4 / 1000;
  if (seg > 3) seg = 3;
  int frac = prog * 4 - seg * 1000;
  if (frac > 1000) frac = 1000;
  int mx = PX[seg] + (PX[seg + 1] - PX[seg]) * frac / 1000, my = PY[seg] + (PY[seg + 1] - PY[seg]) * frac / 1000;
  for (int k = 0; k < 4; k++) {
    int ex = k < seg ? PX[k + 1] : k == seg ? mx : PX[k], ey = k < seg ? PY[k + 1] : k == seg ? my : PY[k];
    if (k <= seg) {
      gfx->drawLine(PX[k], PY[k], ex, ey, 0x4C98);
      gfx->drawLine(PX[k], PY[k] + 1, ex, ey + 1, 0x4C98);
      gfx->drawLine(PX[k], PY[k] + 2, ex, ey + 2, 0x4C98);
    }
    if (k >= seg) {  // the part still to walk: dotted
      int sx = k == seg ? mx : PX[k], sy = k == seg ? my : PY[k];
      int dx = PX[k + 1] - sx, dy = PY[k + 1] - sy;
      for (int t = 0; t < 8; t += 2)
        gfx->fillRect(sx + dx * t / 8, sy + dy * t / 8 + 1, 5, 3, lerp565(UI_TRACK, UI_INK, 1, 2));
    }
  }
  gfx->fillCircle(PX[0], PY[0], 5, UI_BAR_OK);
  drawAdventureChest(356, 166, 2, 0);
  drawAdventureMiniBall(mx, my - 8, 9);

  char walk[30];
  bool earned = pet.expeditionWalkBonusEarned();
  if (earned) snprintf(walk, sizeof(walk), "%s", T(S_EXP_WALK_EARNED));
  else snprintf(walk, sizeof(walk), T(S_ADV_WALK_FMT), pet.expeditionSteps, Pet::expeditionStepGoal(pet.expeditionMinutes));
  drawAdventurePlate(R[ADV_T_WALK], earned ? UI_BAR_OK : UI_INK);
  drawAdventurePlateText(R[ADV_T_WALK], walk, earned ? UI_BAR_OK : UI_INK);

  if (ready) {
    bool blocked = pet.expeditionClaimBlocked();  // the bag cannot take the find yet
    const AdvRect &c = R[ADV_T_CLAIM];
    drawSettingsCell(c.x, c.y, c.w, c.h, blocked ? UI_TRACK : UI_BAR_OK);
    drawSettingsLabel(c.x, c.y, c.w, c.h, T(S_EXP_CLAIM), 3, blocked ? UI_WHITE : UI_BG_DAY);
    drawAdventurePlate(R[ADV_T_NOTE], blocked ? UI_BAR_BAD : UI_INK);
    drawAdventurePlateText(R[ADV_T_NOTE], T(blocked ? S_ADV_BAG_FULL : S_ADV_BACK), blocked ? UI_BAR_BAD : UI_INK);
  }
}

static void drawAdventureBagPage() {
  const AdvRect *R = ADV_RECTS_BAG;
  gfx->fillScreen(UI_BG_DAY);
  drawSettingsLabel(R[ADV_B_TITLE].x, R[ADV_B_TITLE].y, R[ADV_B_TITLE].w, R[ADV_B_TITLE].h, T(S_ADV_BAG), 3, UI_INK);
  for (uint8_t i = 0; i < EXP_ITEM_COUNT; i++) {
    const AdvRect &t = R[ADV_B_TILE0 + i];
    uint8_t count = pet.itemCounts[i];
    uint16_t col = expeditionItemColor((ExpeditionItem)i);
    gfx->fillRoundRect(t.x, t.y, t.w, t.h, 12, count ? UI_WHITE : C565(0xe4, 0xe8, 0xee));
    gfx->drawRoundRect(t.x, t.y, t.w, t.h, 12, count ? col : UI_TRACK);
    drawAdventureItemIcon(t.x + 30, t.y + 38, i, 16, count == 0);
    gfx->setTextSize(1);
    gfx->setTextColor(count ? UI_INK : UI_TRACK);
    gfx->setCursor(t.x + 56, t.y + 14);
    gfx->print(T(expeditionItemText((ExpeditionItem)i)));
    char amount[6];
    snprintf(amount, sizeof(amount), "x%u", count);
    gfx->setTextSize(3);
    gfx->setCursor(t.x + 56, t.y + 30);
    gfx->print(amount);
    drawSettingsCell(t.x + 56, t.y + 60, 64, 24, count ? col : UI_TRACK);
    drawSettingsLabel(t.x + 56, t.y + 60, 64, 24, T(S_ADV_USE), 2, UI_WHITE);
  }
}

static void drawAdventureJournalPage() {
  const AdvRect *R = ADV_RECTS_JOURNAL;
  gfx->fillScreen(UI_BG_DAY);
  drawSettingsLabel(R[ADV_J_TITLE].x, R[ADV_J_TITLE].y, R[ADV_J_TITLE].w, R[ADV_J_TITLE].h, T(S_ADV_JOURNAL), 3, UI_INK);

  char today[28], total[28];
  snprintf(today, sizeof(today), T(S_STEPS_TODAY_FMT), (unsigned long)pet.stepsToday);
  snprintf(total, sizeof(total), T(S_STEPS_TOTAL_FMT), (unsigned long)pet.stepsTotal);
  const AdvRect &a = R[ADV_J_TODAY], &b = R[ADV_J_TOTAL];
  gfx->fillRoundRect(a.x, a.y, a.w, a.h, 12, UI_WHITE);
  gfx->drawRoundRect(a.x, a.y, a.w, a.h, 12, UI_BAR_OK);
  gfx->fillRoundRect(b.x, b.y, b.w, b.h, 12, UI_WHITE);
  gfx->drawRoundRect(b.x, b.y, b.w, b.h, 12, UI_BAR_WARN);
  drawAdventurePlateText({ a.x, a.y, a.w, a.h }, today, UI_INK);
  drawAdventurePlateText({ b.x, b.y, b.w, b.h }, total, UI_INK);

  char rank[24], extra[44], shiny[20], catchBuf[20];
  snprintf(rank, sizeof(rank), T(S_TRAIL_RANK_FMT), pet.stepTrailRank());
  uint16_t units = pet.stepShinyChancePer4096();
  uint16_t denominator = units ? (uint16_t)((4096U + units / 2U) / units) : 0;
  snprintf(shiny, sizeof(shiny), T(S_SHINY_LUCK_FMT), denominator);
  snprintf(catchBuf, sizeof(catchBuf), T(S_CATCH_BONUS_FMT), pet.stepCatchBonus());
  snprintf(extra, sizeof(extra), "%s   %s", shiny, catchBuf);
  drawSettingsLabel(R[ADV_J_RANK].x, R[ADV_J_RANK].y, R[ADV_J_RANK].w, R[ADV_J_RANK].h, rank, 2, UI_BAR_WARN);
  drawSettingsLabel(R[ADV_J_BONUS].x, R[ADV_J_BONUS].y, R[ADV_J_BONUS].w, R[ADV_J_BONUS].h, extra, 1, UI_TRACK);

  for (uint8_t i = 0; i < STEP_DAILY_GOAL_COUNT; i++) {
    const AdvRect &g = R[ADV_J_GOAL0 + i];
    uint32_t goal = pet.stepGoal(i);
    uint32_t progress = pet.stepsToday < goal ? pet.stepsToday : goal;
    bool done = pet.stepGoalComplete(i);
    uint16_t col = i == 0 ? UI_BAR_OK : (i == 1 ? UI_BAR_WARN : UI_BAR_BAD);
    gfx->fillRoundRect(g.x, g.y, g.w, g.h, 10, done ? col : UI_WHITE);
    gfx->drawRoundRect(g.x, g.y, g.w, g.h, 10, col);
    gfx->setTextColor(done ? UI_BG_DAY : UI_INK);
    gfx->setTextSize(1);
    char goalText[18], prog[18];
    snprintf(goalText, sizeof(goalText), T(S_STEP_GOAL_FMT), (unsigned long)goal);
    snprintf(prog, sizeof(prog), "%lu/%lu", (unsigned long)progress, (unsigned long)goal);
    gfx->setCursor(g.x + 16, g.y + 10);
    gfx->print(goalText);
    gfx->setCursor(g.x + 170, g.y + 10);
    gfx->print(T(stepRewardTextId(i)));
    gfx->setCursor(g.x + 290 - (int)strlen(done ? T(S_DONE) : prog) * 6 + 24, g.y + 10);
    gfx->print(done ? T(S_DONE) : prog);
  }

  char seals[24];
  uint8_t sealCount = pet.hoennSealCount();
  if (sealCount == EXPEDITION_SITE_COUNT) snprintf(seals, sizeof(seals), "%s", medalName(8));
  else snprintf(seals, sizeof(seals), T(S_EXP_SEALS_FMT), sealCount);
  drawSettingsLabel(R[ADV_J_SEALS].x, R[ADV_J_SEALS].y, R[ADV_J_SEALS].w, R[ADV_J_SEALS].h, seals, 1,
                    sealCount == EXPEDITION_SITE_COUNT ? UI_BAR_WARN : UI_TRACK);
  for (uint8_t i = 0; i < EXPEDITION_SITE_COUNT; i++) {
    const AdvRect &s = R[ADV_J_SEAL0 + i];
    bool owned = pet.hasHoennSeal((ExpeditionSite)ADV_DEST[i].site);
    uint16_t col = expeditionSiteColor((ExpeditionSite)ADV_DEST[i].site);
    gfx->fillRoundRect(s.x, s.y, s.w, s.h, 10, owned ? col : UI_WHITE);
    gfx->drawRoundRect(s.x, s.y, s.w, s.h, 10, owned ? col : UI_TRACK);
    drawSettingsLabel(s.x, s.y, s.w, s.h, T(ADV_DEST[i].name), 1, owned ? UI_WHITE : UI_TRACK);
  }
}

static void adventureRevealNext() {
  adventureRevealIdx++;
  adventureRevealPopped = false;
  adventureRevealT0 = millis();
  if (adventureRevealIdx >= adventureRevealCount) adventureRevealOn = false;
  adventureDirty = true;
}

static void adventureRevealPopSound() {
  sfxPlay(adventureRevealEntry[adventureRevealIdx].bonus ? SFX_EXPEDITION_FOUND : SFX_EXPEDITION_CLAIM);
  adventureRevealPopped = true;
}

// One frame of the chest reveal: the closed chest, the lid opening, the item popping up.
static void drawAdventureReveal(uint32_t now, uint32_t el) {
  const AdvRect *R = ADV_RECTS_REVEAL;
  const AdvRevealEntry &e = adventureRevealEntry[adventureRevealIdx];
  gNight = isVisualNight(sceneHour(), pet.sleeping);
  drawScene(adventureRevealBiome, now, gNight);

  if (!e.bonus) {
    drawAdventureRibbon(R[ADV_R_TITLE], adventureRevealSite);
  } else {
    drawSettingsCell(R[ADV_R_TITLE].x, R[ADV_R_TITLE].y, R[ADV_R_TITLE].w, R[ADV_R_TITLE].h, UI_BAR_WARN);
    drawSettingsLabel(R[ADV_R_TITLE].x, R[ADV_R_TITLE].y, R[ADV_R_TITLE].w, R[ADV_R_TITLE].h, T(S_EXP_WALK_EARNED), 2, UI_INK);
  }

  const int cx = R[ADV_R_CHEST].x + R[ADV_R_CHEST].w / 2, cy = R[ADV_R_CHEST].y + 14;
  uint8_t lid = adventureRevealLid(el);
  if (el > ADV_REVEAL_CLOSED_MS) {  // light rays from the opening chest
    int len = 36 + (int)(70UL * (el < ADV_REVEAL_POP_MS ? el - ADV_REVEAL_CLOSED_MS : ADV_REVEAL_POP_MS - ADV_REVEAL_CLOSED_MS) /
                         (ADV_REVEAL_POP_MS - ADV_REVEAL_CLOSED_MS));
    uint16_t ray = lerp565(UI_BAR_WARN, UI_WHITE, 1, 3);
    for (int k = 0; k < 10; k++) {
      float a = -3.1415927f + k * 0.34906585f + 0.17f;  // upper half-plane fan
      int ex = cx + (int)(cosf(a) * len), ey = cy + (int)(sinf(a) * len);
      gfx->drawLine(cx, cy, ex, ey, ray);
      gfx->drawLine(cx + 1, cy, ex + 1, ey, ray);
    }
  }
  gfx->fillRoundRect(R[ADV_R_CHEST].x - 8, R[ADV_R_CHEST].y + R[ADV_R_CHEST].h, R[ADV_R_CHEST].w + 16, 10, 5, C565(0x6a, 0x60, 0x48));
  int shake = el < ADV_REVEAL_CLOSED_MS ? (((el / 45) % 2) ? 2 : -2) : 0;  // the closed chest rattles
  drawAdventureChest(R[ADV_R_CHEST].x + shake, R[ADV_R_CHEST].y, ADV_REVEAL_CHEST_SCALE, lid);

  uint16_t pop = adventureRevealPop(el);
  if (pop) {
    int rise = (int)(80UL * (pop > 1000 ? 1000 : pop) / 1000UL);
    int r = (int)(36UL * pop / 1000UL), iy = R[ADV_R_CHEST].y - rise;
    gfx->fillCircle(cx, iy, r + 5, UI_WHITE);
    gfx->drawCircle(cx, iy, r + 5, UI_INK);
    drawAdventureItemIcon(cx, iy, e.item, r, false);
    for (int k = 0; k < 4; k++) {  // sparkles around the item
      if (((el / 110) + k) % 3 == 0) continue;
      int sx = cx + (k & 1 ? 56 : -56) + (k & 2 ? 6 : -6), sy = iy - 34 + (k >> 1) * 48;
      gfx->fillRect(sx - 1, sy - 6, 3, 13, UI_BAR_WARN);
      gfx->fillRect(sx - 6, sy - 1, 13, 3, UI_BAR_WARN);
    }
    char label[28];
    if (e.kind == ADV_BONUS_ENERGY) snprintf(label, sizeof(label), "+%u %s", ADV_BONUS_ENERGY_GAIN, T(S_BAR_ENE));
    else snprintf(label, sizeof(label), T(S_FOUND_ITEM_FMT), T(expeditionItemText((ExpeditionItem)e.item)));
    drawAdventurePlate(R[ADV_R_LABEL], UI_INK);
    drawAdventurePlateText(R[ADV_R_LABEL], label, UI_INK);
  }
}

void renderAdventure() {
  if (adventureRevealOn) {
    uint32_t now = millis(), el = now - adventureRevealT0;
    if (!adventureRevealPopped && el >= ADV_REVEAL_OPEN_MS) adventureRevealPopSound();
    if (adventureRevealDone(el)) adventureRevealNext();
    if (adventureRevealOn) {
      drawAdventureReveal(now, millis() - adventureRevealT0);
      flushStampedFrame();
      return;
    }
  }
  adventureDirty = false;
  uint32_t epoch = expeditionNowEpoch();
  bool trip = adventureTripVisible(pet, epoch);
  uint8_t count = adventurePageCount(trip);
  if (adventurePage >= count) adventurePage = count - 1;
  AdvPage pg = adventurePageAt(trip, adventurePage);
  gNight = isVisualNight(sceneHour(), pet.sleeping);
  bool scene = pg.kind == ADV_PAGE_DEST || pg.kind == ADV_PAGE_TRIP;
  if (pg.kind == ADV_PAGE_DEST) drawAdventureDestPage(adventureDest(pg.site), epoch);
  else if (pg.kind == ADV_PAGE_TRIP) drawAdventureTripPage(epoch);
  else if (pg.kind == ADV_PAGE_BAG) drawAdventureBagPage();
  else drawAdventureJournalPage();
  if (pg.kind == ADV_PAGE_BAG && expeditionTrainChoiceOpen) renderExpeditionTrainChoice();
  if (scene) gfx->fillRoundRect(CX - count * 10 - 6, ADV_DOTS_Y - 9, count * 20 + 12, 18, 9, UI_WHITE);  // dots over the scenery
  drawPagerNav(adventurePage, count, "X", UI_WHITE, UI_INK);
  drawSwipeHints(SWIPE_UP, false);
  flushStampedFrame();
}

// Keeps the selected page when the TRIP page appears or disappears.
static void adventureSyncTrip() {
  bool trip = adventureTripVisible(pet, expeditionNowEpoch());
  if (trip == adventureTripWas) return;
  adventurePage = adventureRemapPage(adventurePage, adventureTripWas, trip);
  if (adventureLastPage != ADV_PAGE_NONE) adventureLastPage = adventureRemapPage(adventureLastPage, adventureTripWas, trip);
  adventureTripWas = trip;
  adventureDirty = true;
}

// Called from loop(): follows the trip state and redraws the TRIP page about once a second.
void adventureTick(uint32_t now) {
  static uint32_t lastTick = 0;
  if (now - lastTick < 500UL) return;
  lastTick = now;
  adventureSyncTrip();
  if (!adventureOpen) return;
  static uint32_t lastEpoch = 0;
  uint32_t epoch = expeditionNowEpoch();
  if (epoch != lastEpoch) {
    lastEpoch = epoch;
    if (adventurePageAt(adventureTripWas, adventurePage).kind == ADV_PAGE_TRIP) adventureDirty = true;
  }
}

void openAdventure() {
  adventureTripWas = adventureTripVisible(pet, expeditionNowEpoch());
  adventurePage = adventureOpenPage(adventureLastPage, adventureTripWas);
  adventureOpen = true;
  adventureDirty = true;
  expeditionTrainChoiceOpen = false;
  lockTouchBrief();
  sfxPlay(SFX_MENU);
}

void closeAdventure() {
  if (adventureRevealOn) return;
  adventureLastPage = adventurePage;
  adventureOpen = false;
  expeditionTrainChoiceOpen = false;
  markUiDirty();
  lockTouchBrief();
  sfxPlay(SFX_TAP);
}

void adventureGoPage(int dir) {
  if (adventureRevealOn) return;
  uint8_t np = pagerStep(adventurePage, dir, adventurePageCount(adventureTripWas));
  if (np == adventurePage) return;
  adventurePage = np;
  adventureLastPage = np;
  expeditionTrainChoiceOpen = false;
  adventureDirty = true;
  sfxPlay(SFX_MENU);
}

void adventureTap(int16_t x, int16_t y) {
  if (adventureRevealOn) {  // a tap skips the opening that is playing
    if (adventureRevealSkippable(millis() - adventureRevealT0)) {
      if (!adventureRevealPopped) adventureRevealPopSound();
      adventureRevealNext();
    }
    return;
  }
  if (expeditionTrainChoiceOpen) {
    expeditionTrainChoiceTap(x, y);
    return;
  }
  int nav = pagerNavHit(x, y);
  if (nav == 0) { closeAdventure(); return; }
  if (nav != 2) { adventureGoPage(nav); return; }

  uint32_t epoch = expeditionNowEpoch();
  AdvPage pg = adventurePageAt(adventureTripWas, adventurePage);
  if (pg.kind == ADV_PAGE_DEST) {
    const AdvRect *R = ADV_RECTS_DEST;
    uint8_t mask = adventureChipMask(pet, epoch);
    for (uint8_t i = 0; i < ADV_CHIP_COUNT; i++) {
      if (!advRectHit(R[ADV_D_CHIP0 + i], x, y)) continue;
      if (mask & (1 << i)) {
        adventureChip = i;
        adventureDirty = true;
        sfxPlay(SFX_TAP);
      } else {
        sfxPlay(SFX_DENY);
      }
      return;
    }
    if (advRectHit(R[ADV_D_GO], x, y)) {
      uint8_t minutes = ADV_CHIP_MINUTES[adventureChip];
      if (adventureGoReason(pet, minutes, epoch) == ADV_GO_OK &&
          pet.startExpedition(minutes, epoch, (uint8_t)random(100), (uint8_t)random(4), (ExpeditionSite)pg.site, (uint8_t)random(100))) {
        sfxPlay(SFX_EXPEDITION_START);
        adventureSyncTrip();
        adventurePage = adventureTripPageIndex(true);
        adventureLastPage = adventurePage;
        lockTouchBrief();
      } else {
        sfxPlay(SFX_DENY);
      }
      adventureDirty = true;
    }
  } else if (pg.kind == ADV_PAGE_TRIP) {
    if (pet.expeditionReady(epoch) && advRectHit(ADV_RECTS_TRIP[ADV_T_CLAIM], x, y)) {
      if (pet.expeditionClaimBlocked()) {  // the page shows why (bag full); nothing changes
        sfxPlay(SFX_DENY);
        return;
      }
      uint8_t before[EXP_ITEM_COUNT];
      for (uint8_t i = 0; i < EXP_ITEM_COUNT; i++) before[i] = pet.itemCounts[i];
      bool bonusEarned = pet.expeditionWalkBonusEarned();
      uint8_t bonusItem = pet.expeditionBonusItem;
      uint8_t site = pet.expeditionSite < EXPEDITION_SITE_COUNT ? pet.expeditionSite : EXP_SITE_COAST;
      ExpeditionItem item = pet.claimExpedition(epoch);
      if (item == EXP_ITEM_NONE) {
        sfxPlay(SFX_DENY);
      } else {
        uint8_t outcome = adventureBonusOutcome(bonusEarned, bonusItem, item, before, pet.itemCounts);
        adventureRevealCount = adventureRevealEntries(item, outcome, bonusItem, adventureRevealEntry);
        adventureRevealIdx = 0;
        adventureRevealSite = site;
        adventureRevealBiome = adventureDest(site).biome;
        adventureRevealPopped = false;
        adventureRevealT0 = millis();
        adventureRevealOn = true;
      }
      adventureSyncTrip();
      adventureDirty = true;
      lockTouchBrief();
    }
  } else if (pg.kind == ADV_PAGE_BAG) {
    for (uint8_t i = 0; i < EXP_ITEM_COUNT; i++) {
      if (!advRectHit(ADV_RECTS_BAG[ADV_B_TILE0 + i], x, y)) continue;
      if (pet.itemCounts[i] == 0) {
        sfxPlay(SFX_DENY);
      } else if (i == EXP_ITEM_TRAIN) {
        expeditionTrainChoiceOpen = true;
        adventureDirty = true;
        sfxPlay(SFX_MENU);
      } else if (pet.useExpeditionItem((ExpeditionItem)i)) {
        adventureDirty = true;
        sfxPlay(SFX_ITEM_USE);
        lockTouchBrief();
      }
      return;
    }
  }
}

void closeCards() {
  cardOpen = false;
  markUiDirty();
  lockTouchBrief();
  sfxPlay(SFX_TAP);
}

void cardGoPage(int dir) {
  uint8_t np = pagerStep(cardPage, dir, CARD_COUNT);
  if (np == cardPage) return;
  cardPage = np;
  cardDirty = true;
  sfxPlay(SFX_MENU);
}

void renderCard() {
  cardDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  if (cardPage == 0) renderCardProfile();
  else if (cardPage == 1) renderCardPersonality();
  else if (cardPage == 2) renderCardDaily();
  else if (cardPage == 3) renderCardBox();
  else if (cardPage == 4) renderCardStats();
  else if (cardPage == 5) renderCardMedals();
  else renderCardProgress();

  drawPagerNav(cardPage, CARD_COUNT, "X", UI_WHITE, UI_INK);  // same pager as settings and Adventure
  drawSwipeHints(cardSwipeHints(cardPage, CARD_COUNT), false);
  flushStampedFrame();
}

// ---------- teclado para renombrar ----------

static const char KB_KEYS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ.-";  // 28 + DEL + OK = 30
#define KB_COLS 6
#define KB_X 53                // 6 x 5 keys, all corners inside the round panel
#define KB_Y 134
#define KB_W 60
#define KB_H 50
#define KB_CANCEL_X 292        // cancel chip in the title row (drawn 72x28)
#define KB_CANCEL_Y 44
#define KB_CANCEL_W 72
#define KB_CANCEL_H 28

void openKeyboard() {
  kbOpen = true;
  keyboardDirty = true;
  lockTouchBrief();
  strncpy(nameBuf, pet.nick, sizeof(nameBuf) - 1);
  nameBuf[sizeof(nameBuf) - 1] = 0;
  nameLen = strlen(nameBuf);
  sfxPlay(SFX_MENU);
}

void renderKeyboard() {
  keyboardDirty = false;
  gfx->fillScreen(UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(T(S_NAME)) * 6, 56);
  gfx->print(T(S_NAME));
  drawSettingsCell(KB_CANCEL_X, KB_CANCEL_Y, KB_CANCEL_W, KB_CANCEL_H, UI_WHITE);  // discard the edit
  drawSettingsLabel(KB_CANCEL_X, KB_CANCEL_Y, KB_CANCEL_W, KB_CANCEL_H, "X", 2, UI_INK);
  // buffer actual
  gfx->fillRoundRect(83, 84, 300, 40, 8, UI_WHITE);
  gfx->drawRoundRect(83, 84, 300, 40, 8, UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(95, 94);
  gfx->print(nameLen ? nameBuf : "_");

  for (int i = 0; i < 30; i++) {
    int x = KB_X + (i % KB_COLS) * KB_W, y = KB_Y + (i / KB_COLS) * KB_H;
    bool special = (i >= 28);
    gfx->fillRoundRect(x, y, KB_W - 6, KB_H - 6, 6, special ? UI_BAR_WARN : UI_WHITE);
    gfx->drawRoundRect(x, y, KB_W - 6, KB_H - 6, 6, UI_INK);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    if (i < 28) {
      gfx->setCursor(x + KB_W / 2 - 9, y + KB_H / 2 - 10);
      gfx->print(KB_KEYS[i]);
    } else {
      const char *lab = (i == 28) ? "<-" : "OK";
      gfx->setCursor(x + KB_W / 2 - 15, y + KB_H / 2 - 10);
      gfx->print(lab);
    }
  }
  flushStampedFrame();
}

void keyboardTap(int16_t x, int16_t y) {
  if (x >= KB_CANCEL_X - 20 && x < KB_CANCEL_X + KB_CANCEL_W + 16 && y >= 30 && y < 82) {  // cancel: back to the card, nothing renamed
    sfxPlay(SFX_TAP);
    kbOpen = false;
    cardDirty = true;
    lockTouchBrief();
    return;
  }
  if (x < KB_X || y < KB_Y) return;  // integer division would otherwise map the strip above the keys to row 0
  int col = (x - KB_X) / KB_W, row = (y - KB_Y) / KB_H;
  if (col < 0 || col >= KB_COLS || row < 0 || row >= 5) return;
  int i = row * KB_COLS + col;
  if (i >= 30) return;
  sfxPlay(SFX_TAP);
  if (i == 28) {  // borrar
    if (nameLen) nameBuf[--nameLen] = 0;
    keyboardDirty = true;
  } else if (i == 29) {  // OK
    pet.rename(nameBuf);
    kbOpen = false;
    cardDirty = true;
    lockTouchBrief();
  } else if (nameLen < sizeof(nameBuf) - 1) {
    nameBuf[nameLen++] = KB_KEYS[i];
    nameBuf[nameLen] = 0;
    keyboardDirty = true;
  }
}

// ---------- galeria pokedex ----------


bool galleryDexVisible(int16_t dex) {
  if (dex < 1 || dex > DEX_COUNT) return false;
  if (galleryRegion == 1 && dex > 151) return false;
  if (galleryRegion == 2 && (dex < 152 || dex > 251)) return false;
  if (galleryRegion == 3 && dex < 252) return false;
  if (galleryFilter == 1) return pet.isRegistered(dex);
  if (galleryFilter == 2) return pet.isCaught(dex);
  if (galleryFilter == 3) return pet.isShinyRegistered(dex);
  return true;
}

uint16_t galleryFilteredCount() {
  if (galleryFilter == 0) return DEX_COUNT;
  uint16_t count = 0;
  for (int16_t dex = 1; dex <= DEX_COUNT; dex++)
    if (galleryDexVisible(dex)) count++;
  return count;
}

int galleryPageCount() {
  uint16_t count = galleryFilteredCount();
  int pages = (count + 15) / 16;
  return pages > 0 ? pages : 1;
}

int16_t galleryDexAt(uint16_t index) {
  for (int16_t dex = 1; dex <= DEX_COUNT; dex++) {
    if (!galleryDexVisible(dex)) continue;
    if (index == 0) return dex;
    index--;
  }
  return 0;
}

// dibuja una miniatura centrada en su celda; sil=true la pinta en tinta
void drawThumb(const uint8_t *b, int x, int y, int s, bool sil, int cell) {
  uint8_t w = b[0], h = b[1], n = b[2];
  const uint8_t *pal = b + 3;
  const uint8_t *d = pal + n * 2;
  int ox = x + (cell - w * s) / 2;
  int oy = y + (cell - h * s) / 2;
  for (int r = 0; r < h; r++) {
    for (int c = 0; c < w; c++) {
      uint8_t idx = d[r * w + c];
      if (idx == 0xFF) continue;
      uint16_t col = sil ? INK_K : (uint16_t)(pal[idx * 2] | (pal[idx * 2 + 1] << 8));
      gfx->fillRect(ox + c * s, oy + r * s, s, s, col);
    }
  }
}

void renderGallery() {
  if (galleryDetail) {  // vista detalle: se redibuja siempre (animada)
    gfx->fillScreen(UI_BG_DAY);
    const DexEntry &d = DEX_TBL[galleryDetail];
    bool reg = pet.isRegistered(galleryDetail);
    bool caught = pet.isCaught(galleryDetail);
    bool known = reg || caught;
    char head[24];
    snprintf(head, sizeof(head), "N.%03d %s%s", galleryDetail,
             pet.isShinyRegistered(galleryDetail) ? "*" : "", known ? dexName(galleryDetail) : "???");
    gfx->setTextColor(known ? d.accent : UI_INK);
    int glen = strlen(head);
    int gts = (glen <= 13) ? 3 : 2;  // auto-encoge nombres largos (no caben a t3)
    gfx->setTextSize(gts);
    gfx->setCursor(CX - glen * (gts == 3 ? 9 : 6), gts == 3 ? 56 : 60);
    gfx->print(head);
    if (known) {
      char types[24];
      typeText(types, sizeof(types), d);
      gfx->setTextColor(battleTypeColor(d.type1));
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(types) * 6, 94);
      gfx->print(types);
    }
    if (galleryPmd.loaded) {
      // animado y a color si se conoce; silueta estatica si no (estilo "?")
      drawPmdActM(galleryPmd, PMD_IDLE, CX, 300, known ? millis() : 0, true, !known, 6);
    } else {
      const uint8_t *t = thumbs.get(galleryDetail);
      if (t) drawThumb(t, CX - THUMB_CELL_REF / 2, 135, 4, !known, THUMB_CELL_REF);
    }
    if (reg) {
      const char *mark = T(S_RAISED_MARK);
      gfx->setTextColor(UI_BAR_OK);
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(mark) * 6, caught ? 354 : 366);
      gfx->print(mark);
    }
    if (caught) {
      const char *mark = T(S_CAUGHT_MARK);
      gfx->setTextColor(UI_BAR_WARN);
      gfx->setTextSize(2);
      gfx->setCursor(CX - strlen(mark) * 6, reg ? 376 : 366);
      gfx->print(mark);
    }
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    gfx->setCursor(CX - strlen(T(S_DETAIL_BACK)) * 6, 408);
    gfx->print(T(S_DETAIL_BACK));
    flushStampedFrame();
    return;
  }

  if (!galleryDirty) return;  // la rejilla es estatica
  galleryDirty = false;

  gfx->fillScreen(UI_BG_DAY);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(3);
  gfx->setCursor(CX - 7 * 9, 24);
  gfx->print("POKEDEX");

  char head[28];
  snprintf(head, sizeof(head), T(S_RAISED_CAUGHT_FMT), pet.registeredCount(), pet.caughtCount());
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(head) * 6, 49);
  gfx->print(head);

  const char *regions[4] = { T(S_FILTER_ALL), "KANTO", "JOHTO", "HOENN" };
  const char *filters[4] = { T(S_FILTER_ALL), T(S_RAISED_MARK), T(S_CAUGHT_MARK), "SHINY" };
  for (int i = 0; i < 4; i++) {
    int fx = 73 + i * 80;
    uint16_t fill = (galleryRegion == i) ? UI_INK : UI_WHITE;
    uint16_t text = (galleryRegion == i) ? UI_BG_DAY : UI_INK;
    gfx->fillRoundRect(fx, 68, 76, 18, 5, fill);
    gfx->drawRoundRect(fx, 68, 76, 18, 5, UI_INK);
    gfx->setTextColor(text); gfx->setTextSize(1);
    gfx->setCursor(fx + (76 - (int)strlen(regions[i]) * 6) / 2, 73); gfx->print(regions[i]);
    fill = (galleryFilter == i) ? UI_INK : UI_WHITE;
    text = (galleryFilter == i) ? UI_BG_DAY : UI_INK;
    gfx->fillRoundRect(fx, 88, 76, 18, 5, fill);
    gfx->drawRoundRect(fx, 88, 76, 18, 5, UI_INK);
    gfx->setTextColor(text); gfx->setTextSize(1);
    gfx->setCursor(fx + (76 - (int)strlen(filters[i]) * 6) / 2, 93); gfx->print(filters[i]);
  }
/*
  for (int i = 0; i < 3; i++) {
    int fx = 74 + i * 106;
    uint16_t fill = (galleryFilter == i) ? UI_INK : UI_WHITE;
    uint16_t text = (galleryFilter == i) ? UI_BG_DAY : UI_INK;
    gfx->fillRoundRect(fx, 74, 96, 18, 6, fill);
    gfx->drawRoundRect(fx, 74, 96, 18, 6, UI_INK);
    gfx->setTextColor(text);
    gfx->setTextSize(1);
    gfx->setCursor(fx + (96 - (int)strlen(filters[i]) * 6) / 2, 80);
    gfx->print(filters[i]);
  }
*/

  for (int r = 0; r < 4; r++) {
    for (int c = 0; c < 4; c++) {
      int16_t dex = galleryDexAt(galleryPage * 16 + r * 4 + c);
      if (dex <= 0) continue;
      int x = GAL_X + c * GAL_CELL, y = GAL_Y + r * GAL_CELL;
      const uint8_t *t = thumbs.get(dex);
      if (t) {
        bool reg = pet.isRegistered(dex);
        bool caught = pet.isCaught(dex);
        bool known = reg || caught;
        // 2x only while the sprite fits the cell with a margin; bigger ones are drawn 1x so
        // no thumbnail ever touches a neighbouring cell
        drawThumb(t, x, y, galleryThumbScale(t[0], t[1]), !known, GAL_CELL);
        if (pet.isShinyRegistered(dex)) {
          gfx->setTextColor(UI_BAR_WARN);
          gfx->setTextSize(2);
          gfx->setCursor(x + 52, y + 4);
          gfx->print("*");
        } else if (caught && !reg) {
          gfx->setTextColor(UI_BAR_WARN);
          gfx->setTextSize(1);
          gfx->setCursor(x + 50, y + 6);
          gfx->print("C");
        }
      } else {
        char num[6];
        snprintf(num, sizeof(num), "%d", dex);
        gfx->setTextColor(UI_TRACK);
        gfx->setTextSize(2);
        gfx->setCursor(x + 19, y + 25);
        gfx->print(num);
      }
    }
  }
  drawPagerNav(galleryPage, galleryPageCount(), "X", UI_WHITE, UI_INK);  // same pager as settings and Adventure
  drawSwipeHints(gallerySwipeHints(galleryPage, galleryPageCount()), false);
  flushStampedFrame();
}

void galleryGoPage(int dir) {
  int np = galleryPage + dir;
  if (np < 0 || np >= galleryPageCount()) return;
  galleryPage = np;
  galleryDirty = true;
  sfxPlay(SFX_MENU);
}

// One level back: detail -> grid (or the Box card it was opened from), grid -> main screen.
void galleryBackStep() {
  uint8_t target = galleryBackTarget(galleryDetail != 0, galleryFromBox);
  galleryPmd.unload();
  galleryDetail = 0;
  if (target == GALLERY_BACK_TO_GRID) {
    galleryDirty = true;
  } else if (target == GALLERY_BACK_TO_CARD) {
    galleryFromBox = false;
    galleryOpen = false;
    cardOpen = true;
    cardPage = 3;
    cardDirty = true;
  } else {
    galleryFromBox = false;
    galleryOpen = false;
    markUiDirty();
  }
  lockTouchBrief();
  sfxPlay(SFX_TAP);
}

void galleryTap(int16_t x, int16_t y) {
  if (galleryDetail) {  // back to the grid, or to the Box card it was opened from
    galleryBackStep();
    return;
  }
  int nav = pagerNavHit(x, y);
  if (y < 46 || nav == 0) {  // header or close button = leave
    galleryBackStep();
    return;
  }
  if (nav != 2) {  // previous / next page (nothing at the ends)
    galleryGoPage(nav);
    return;
  }
  if (y >= 68 && y < GAL_Y) {
    int f = (x - 73) / 80;
    if (f >= 0 && f < 4 && x >= 73 + f * 80 && x <= 149 + f * 80) {
      if (y < 86) galleryRegion = (uint8_t)f;
      else {
      galleryFilter = (uint8_t)f;
      }
      galleryPage = 0;
      galleryDirty = true;
      sfxPlay(SFX_TAP);
      return;
    }
  }
  if (x < GAL_X || y < GAL_Y) return;
  int c = (x - GAL_X) / GAL_CELL, r = (y - GAL_Y) / GAL_CELL;
  if (c < 0 || c > 3 || r < 0 || r > 3) return;
  int16_t dex = galleryDexAt(galleryPage * 16 + r * 4 + c);
  if (dex <= 0) return;
  galleryDetail = dex;
  galleryPmd.load(dex, pet.isShinyRegistered(dex));
  sfxPlay(SFX_MENU);
  if (pet.isRegistered(dex) || pet.isCaught(dex)) speciesChirpPlay(dex);
}

void drawBattery() {
  int pc = batPercent();
  if (pc < 0) return;  // sin bateria conectada
  int x = CX - 14, y = 12, w = 24, h = 11;
  bool charging = batCharging();
  uint16_t col = charging ? UI_BAR_OK
                 : (pc >= 40) ? inkColor()
                 : (pc >= 15) ? UI_BAR_WARN
                              : UI_BAR_BAD;
  gfx->drawRoundRect(x, y, w, h, 2, col);
  gfx->fillRect(x + w, y + 3, 3, 5, col);  // borne
  if (charging) {
    // rayo de carga (zigzag) en vez de la barra de nivel
    uint16_t bolt = C565(0xff, 0xd9, 0x4a);
    int bx = x + w / 2;
    gfx->fillTriangle(bx + 3, y + 1, bx - 4, y + 6, bx + 1, y + 6, bolt);
    gfx->fillTriangle(bx - 1, y + 5, bx + 4, y + 5, bx - 3, y + 10, bolt);
  } else {
    int fw = (w - 4) * pc / 100;
    if (fw > 0) gfx->fillRect(x + 2, y + 2, fw, h - 4, col);
  }
}

void drawHeader(const char *name, uint16_t nameColor, const char *msg) {
  drawBattery();
  gfx->setTextSize(3);
  int x = CX - strlen(name) * 9;
  uint16_t brightness = ((nameColor >> 11) & 31) * 299 / 31
                      + ((nameColor >> 5) & 63) * 587 / 63
                      + (nameColor & 31) * 114 / 31;
  gfx->setTextColor(brightness >= 500 ? INK_K : UI_WHITE);
  gfx->setCursor(x - 1, 52); gfx->print(name);
  gfx->setCursor(x + 1, 52); gfx->print(name);
  gfx->setCursor(x, 51); gfx->print(name);
  gfx->setCursor(x, 53); gfx->print(name);
  gfx->setTextColor(nameColor);
  gfx->setCursor(x, 52);
  gfx->print(name);
  gfx->setTextColor(inkColor());
  gfx->setTextSize(2);
  gfx->setCursor(CX - strlen(msg) * 6, 90);
  gfx->print(msg);
}

// animacion de la ceremonia (10s): despedida = reverencia con corazones y se
// aleja caminando; escapada = se asusta y sale corriendo. Sustituye al idle.
void drawCeremony() {
  if (!pmd.loaded) { drawPet(); return; }  // respaldo si no hay sprite PMD
  uint32_t now = millis();
  float t = pet.ceremonyT();               // 0..1 a lo largo de los 10s
  bool panic = (pet.ceremony == CER_RUNAWAY);
  int x = CX, y = PET_GROUND;
  uint8_t act = PMD_IDLE;

  if (panic) {
    // final triste: penumbra azulada + lluvia
    for (int i = 0; i < 46; i++) {
      int rx = (i * 47 + now / 3) % 466;
      int ry = (i * 91 + now / 2) % 470;
      gfx->drawLine(rx, ry, rx - 3, ry + 12, C565(0x6a, 0x84, 0xb0));
    }
    bool fade = false;
    if (t < 0.30f) {                       // cabizbajo, temblando
      act = pmd.has(PMD_HURT) ? PMD_HURT : PMD_IDLE;
      x = CX + (int)(4 * sinf(now * 0.04f));
    } else {                               // se aleja despacio y se desvanece
      act = pmd.has(PMD_WALKL) ? PMD_WALKL : PMD_IDLE;
      x = CX - (int)(((t - 0.30f) / 0.70f) * (CX + 120));
      fade = (t > 0.6f) && ((now / 160) % 2 == 0);  // parpadea hacia la silueta
    }
    drawPmdAct(act, x, y, now, true, fade, 5);  // fade=silueta: se difumina al irse
    // lagrima cayendo del bicho
    if (t < 0.55f) {
      int ty = y - 150 + (int)((now / 6) % 40);
      gfx->fillRect(x + 6, ty, 3, 6, C565(0x9a, 0xc4, 0xe8));
    }
    return;
  }

  // despedida epica: halo dorado pulsante + chispas y corazones que ascienden
  int gcy = PET_GROUND - 96;
  for (int k = 0; k < 4; k++) {
    int r = 60 + k * 34 + (int)(10 * sinf(now * 0.02f));
    gfx->drawCircle(CX, gcy, r, C565(0xff, 0xdf, 0x8a));
  }
  for (int i = 0; i < 16; i++) {
    int px = (i * 71 + 28) % 466;
    int py = 410 - (int)((now / 8 + i * 70) % 360);   // suben y reaparecen abajo
    if (py < 30) continue;
    if (i % 4 == 0) drawMap(SPR_HEART, 32, px - 8, py - 8, 1, false);  // corazoncito
    else gfx->fillRect(px, py, 4, 4, (i % 2) ? C565(0xff, 0xe7, 0x9f) : C565(0xff, 0x9a, 0xc0));
  }

  if (t < 0.45f) {                         // reverencia / pose de despedida
    act = pmd.has(PMD_POSE) ? PMD_POSE : (pmd.has(PMD_NOD) ? PMD_NOD : PMD_IDLE);
  } else {                                 // se aleja por la derecha
    act = pmd.has(PMD_WALKR) ? PMD_WALKR : PMD_IDLE;
    x = CX + (int)(((t - 0.45f) / 0.55f) * (CX + 140));
  }
  drawPmdAct(act, x, y, now, true, false, 5);
  if (pet.showHeart())                     // corazon grande siguiendo al bicho
    drawMap(SPR_HEART, 32, x + 50, y - 190, 2, false);
}

// dialogo de decision (2 botones apilados): evolucionar/mantener o despedirse/quedaros
void drawChoiceDialog() {
  if (choiceKind == 3) {
    gfx->fillRoundRect(52, 96, 356, 350, 18, UI_WHITE);
    gfx->drawRoundRect(52, 96, 356, 350, 18, UI_INK);
    gfx->setTextColor(UI_INK);
    gfx->setTextSize(2);
    const char *title = T(S_EVO_Q);
    gfx->setCursor(CX - (int)strlen(title) * 6, 116);
    gfx->print(title);
    uint8_t options = pet.evolutionOptionCount();
    for (uint8_t i = 0; i < options; i++) {
      int16_t target = pet.evolutionOption(i);
      int y = EVOCH_ROW_Y0 + i * EVOCH_ROW_STEP;
      gfx->fillRoundRect(EVOCH_ROW_X, y, EVOCH_ROW_W, EVOCH_ROW_H, 10, UI_BAR_OK);
      gfx->setTextColor(UI_WHITE);
      const char *name = dexName(target);
      gfx->setCursor(CX - (int)strlen(name) * 6, y + 11);
      gfx->print(name);
    }
    gfx->fillRoundRect(EVOCH_CANCEL_X, EVOCH_CANCEL_Y, EVOCH_CANCEL_W, EVOCH_CANCEL_H, 10, UI_TRACK);
    gfx->setTextColor(UI_INK);
    const char *cancel = T(S_EVO_KEEP);
    gfx->setCursor(CX - (int)strlen(cancel) * 6, EVOCH_CANCEL_Y + 12);
    gfx->print(cancel);
    return;
  }
  const char *q, *o1, *o2;
  uint16_t c1, c2, t1, t2;
  if (choiceKind == 1) {  // evolucion
    q = T(S_EVO_Q); o1 = T(S_EVO_TAP); o2 = T(S_EVO_KEEP);
    c1 = UI_BAR_BAD; t1 = UI_WHITE; c2 = UI_TRACK; t2 = UI_INK;
  } else {                // despedida
    q = T(S_FAR_Q); o1 = T(S_FAR_GO); o2 = T(S_FAR_STAY);
    c1 = UI_BAR_WARN; t1 = UI_INK; c2 = UI_BAR_OK; t2 = UI_WHITE;
  }
  gfx->fillRoundRect(73, 156, 320, 188, 16, UI_WHITE);
  gfx->drawRoundRect(73, 156, 320, 188, 16, UI_INK);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(q) * 6, 176);
  gfx->print(q);
  gfx->fillRoundRect(93, 206, 280, 52, 12, c1);     // boton accion
  gfx->setTextColor(t1);
  gfx->setCursor(CX - (int)strlen(o1) * 6, 224);
  gfx->print(o1);
  gfx->fillRoundRect(93, 268, 280, 52, 12, c2);     // boton mantener/quedaros
  gfx->setTextColor(t2);
  gfx->setCursor(CX - (int)strlen(o2) * 6, 286);
  gfx->print(o2);
}

// boton-CTA rojo y grande para evolucionar (pulsa para llamar la atencion)
void drawEvolveButton() {
  uint32_t now = millis();
  int p = (int)(5 * sinf(now * 0.006f));  // late: -5..5
  int x = EVO_BTN_X - p, y = EVO_BTN_Y - p, w = EVO_BTN_W + 2 * p, h = EVO_BTN_H + 2 * p;
  gfx->fillRoundRect(x, y, w, h, 18, UI_BAR_BAD);
  gfx->drawRoundRect(x, y, w, h, 18, UI_WHITE);
  gfx->drawRoundRect(x + 2, y + 2, w - 4, h - 4, 16, UI_WHITE);
  gfx->setTextColor(UI_WHITE);
  gfx->setTextSize(3);
  const char *t = T(S_EVO_TAP);
  gfx->setCursor(CX - (int)strlen(t) * 9, y + h / 2 - 11);
  gfx->print(t);
}

// boton-CTA dorado de despedida: "<nombre> quiere decirte algo..."
void drawFarewellButton() {
  uint32_t now = millis();
  int p = (int)(4 * sinf(now * 0.005f));
  int x = FAR_BTN_X - p, y = FAR_BTN_Y - p, w = FAR_BTN_W + 2 * p, h = FAR_BTN_H + 2 * p;
  gfx->fillRoundRect(x, y, w, h, 16, UI_BAR_WARN);
  gfx->drawRoundRect(x, y, w, h, 16, UI_INK);
  char buf[52];
  const char *nm = pet.nick[0] ? pet.nick : dexName(pet.speciesId);
  snprintf(buf, sizeof(buf), T(S_FAREWELL_BTN), nm);
  gfx->setTextColor(UI_INK);
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(buf) * 6, y + h / 2 - 8);
  gfx->print(buf);
}

// boton-CTA sombrio de escapada por abandono: "<nombre> se siente abandonado..."
// (final triste: azul-gris oscuro, latido lento y apagado)
void drawRunawayButton() {
  uint32_t now = millis();
  int p = (int)(3 * sinf(now * 0.003f));
  int x = FAR_BTN_X - p, y = FAR_BTN_Y - p, w = FAR_BTN_W + 2 * p, h = FAR_BTN_H + 2 * p;
  gfx->fillRoundRect(x, y, w, h, 16, C565(0x3a, 0x44, 0x5a));
  gfx->drawRoundRect(x, y, w, h, 16, C565(0x70, 0x80, 0x98));
  char buf[52];
  const char *nm = pet.nick[0] ? pet.nick : dexName(pet.speciesId);
  snprintf(buf, sizeof(buf), T(S_RUNAWAY_BTN), nm);
  gfx->setTextColor(C565(0xc8, 0xd2, 0xe0));
  gfx->setTextSize(2);
  gfx->setCursor(CX - (int)strlen(buf) * 6, y + h / 2 - 8);
  gfx->print(buf);
}

// animacion epica de evolucion: halo radial + rayos giratorios + parpadeo del
// sprite acelerando + chispas que salen disparadas + fogonazo final
void drawEvolveFX(uint32_t now) {
  float t = pet.evolveT();          // 0..1
  int cx = CX, cy = PET_GROUND - 96;

  // halo radial que crece y pulsa
  int halo = 36 + (int)(t * 150) + (int)(8 * sinf(now * 0.02f));
  for (int k = 0; k < 4; k++) {
    int r = halo - k * 7;
    if (r > 0) gfx->drawCircle(cx, cy, r, UI_WHITE);
  }
  // rayos giratorios desde el centro del bicho
  float base = now * 0.004f;
  for (int i = 0; i < 12; i++) {
    float a = base + i * (float)(PI / 6);
    int len = 90 + (int)(70 * (0.5f + 0.5f * sinf(now * 0.012f + i)));
    gfx->drawLine(cx, cy, cx + (int)(cosf(a) * len), cy + (int)(sinf(a) * len), UI_WHITE);
  }
  // parpadeo entre la forma ANTERIOR y la NUEVA (siluetas), acelerando; al
  // final (t>0.9) se queda fija en la nueva para el fogonazo de revelado
  int period = 60 + (int)(220 * (1.0f - t));
  bool showOld = t < 0.9f && evoPmd.loaded && ((now / period) % 2) == 0;
  if (showOld) drawPmdActM(evoPmd, PMD_IDLE, cx, PET_GROUND, 0, true, true, 5);
  else drawPmdAct(PMD_IDLE, cx, PET_GROUND, 0, true, true, 5);
  // chispas que salen disparadas
  for (int i = 0; i < 10; i++) {
    float a = i * (float)(PI / 5) + t * 4.0f;
    int d = (int)((now / 14 + i * 33) % 200);
    int sx = cx + (int)(cosf(a) * d), sy = cy + (int)(sinf(a) * d);
    gfx->fillRect(sx - 2, sy - 2, 5, 5, (i & 1) ? C565(0xff, 0xe0, 0x70) : UI_WHITE);
  }
  // fogonazo final antes de revelar la forma nueva
  if (t > 0.9f) gfx->fillCircle(cx, cy, (int)(300 * (t - 0.9f) / 0.1f), UI_WHITE);
}

void drawPet() {
  if (pmd.loaded) {
    drawPetPMD();
    return;
  }
  if (mon.loaded) {
    drawPetSD();
    return;
  }
  int fi = flashIdxForDex(pet.speciesId);
  if (fi < 0) {
    // sin SD y sin sprite de flash: aviso claro de que faltan sprites
    gfx->setTextColor(inkColor());
    gfx->setTextSize(6);
    gfx->setCursor(CX - 18, PET_CY - 80);
    gfx->print("?");
    gfx->setTextSize(2);
    const char *l1 = T(S_NO_SPRITES);
    gfx->setCursor(CX - (int)strlen(l1) * 6, PET_CY - 4);
    gfx->print(l1);
    const char *l2 = T(S_LOAD_SPRITES);
    gfx->setCursor(CX - (int)strlen(l2) * 6, PET_CY + 20);
    gfx->print(l2);
    return;
  }
  const Species &sp = SPECIES[fi];
  int s = sp.scale;
  int x = CX - 16 * s;
  int y = PET_CY - 16 * s;

  // animacion de evolucion: alterna la silueta de la forma anterior y la nueva
  if (pet.evolving()) {
    bool flash = (millis() / 300) % 2;
    int16_t showDex = (flash && pet.prevSpeciesId >= 0) ? pet.prevSpeciesId : pet.speciesId;
    int sfi = flashIdxForDex(showDex);
    if (sfi >= 0) {
      const Species &show = SPECIES[sfi];
      drawMap(show.sprite, SPRITE_H, CX - 16 * show.scale, PET_CY - 16 * show.scale, show.scale, flash);
    }
    return;
  }

  PetMood m = pet.mood();
  if (m == MOOD_HAPPY && (millis() / 500) % 2) y -= 6;  // saltito

  drawMap(sp.sprite, SPRITE_H, x, y, s, false);

  // expresiones superpuestas usando las anclas de la especie
  bool blink = (millis() % 3500 < 300);
  if (m == MOOD_SLEEPING || blink) {
    overlayEye(sp, x, y, s, sp.eyeColL);
    overlayEye(sp, x, y, s, sp.eyeColR);
  }
  if (m == MOOD_EATING) overlayMouth(sp, x, y, s, true);
  else if (m == MOOD_SAD) overlayMouth(sp, x, y, s, false);

  if (pet.showHeart()) drawMap(SPR_HEART, 32, x + 20 * s, y - 2 * s, 2, false);
}

// ---------- escena de bano ----------

void startBath() {
  if (pet.isEgg() || pet.sleeping || pet.ceremony || bathUntil) return;
  bathUntil = millis() + 3000;
  bathPending = true;
  sfxPlay(SFX_EVENT_SPARKLE);
  int cx = (int)beh.x;
  for (auto &b : bubbles) {
    b.x = cx - 70 + random(140);
    b.y = PET_GROUND - random(150);
    b.r = 8 + random(16);
    b.ph = random(64);
  }
}

void drawBath() {
  if (!bathUntil) return;
  uint32_t now = millis();
  if (deadlineReached(now, bathUntil)) {
    bathUntil = 0;
    if (bathPending) {
      bathPending = false;
      pet.clean();
      scheduleMoodCue(SFX_PET_PURR, 500);
      // pose de alegria al quedar limpio
      if (pmd.has(PMD_POSE)) {
        beh.mode = 2;
        beh.act = PMD_POSE;
        beh.t0 = now;
        beh.until = now + pmdActTotalMs(pmd.acts[PMD_POSE]) * 2;
      }
    }
    return;
  }
  uint32_t left = bathUntil - now;
  if (left > 800) {
    // espuma: pompas meciendose y subiendo poco a poco
    float t = now / 220.0f;
    for (auto &b : bubbles) {
      int bx = b.x + (int)(sinf(t + b.ph) * 6);
      int by = b.y - (int)((3000 - left) / 90);
      gfx->fillCircle(bx, by, b.r, UI_WHITE);
      gfx->drawCircle(bx, by, b.r, 0x7E3D);
      gfx->fillCircle(bx - b.r / 3, by - b.r / 3, b.r / 4, UI_BG_DAY);
    }
  } else {
    // las pompas revientan: destellos
    for (int i = 0; i < 8; i++) {
      auto &b = bubbles[i];
      int sx = b.x + (i % 3) * 6 - 6, sy = b.y - 18;
      uint16_t col = (i % 2) ? UI_BAR_WARN : UI_WHITE;
      gfx->fillRect(sx - 6, sy - 1, 13, 3, col);
      gfx->fillRect(sx - 1, sy - 6, 3, 13, col);
    }
  }
}

// ---------- mascota PMD: comportamiento ----------

uint32_t pmdActTotalMs(const PmdAct &a) {
  uint32_t t = 0;
  for (uint8_t i = 0; i < a.frames; i++) t += a.ms[i];
  return t ? t : 100;
}

uint8_t pmdFrameAt(const PmdAct &a, uint32_t t, bool loop) {
  uint32_t total = pmdActTotalMs(a);
  if (!loop && t >= total) return a.frames - 1;
  t %= total;
  uint8_t i = 0;
  while (t >= a.ms[i]) {
    t -= a.ms[i];
    i = (i + 1) % a.frames;
  }
  return i;
}

// dibuja una accion anclada por la base (centro-x, suelo) y devuelve su escala
// dibuja una accion de un PmdMon concreto (m); drawPmdAct usa el global pmd
void drawPmdActM(PmdMon &m, uint8_t actId, int cx, int groundY, uint32_t t, bool loop, bool sil, uint8_t maxS) {
  const PmdAct &a = m.acts[actId];
  if (!a.frames) return;
  uint8_t s = (actId == PMD_HOP) ? pmdHopScale(m.acts[PMD_IDLE].h, a.reach, a.base, a.top, maxS, cx, groundY)
                                 : pmdActScale(m.acts[PMD_IDLE].h, a.h, maxS);
  uint8_t fi = pmdFrameAt(a, t, loop);
  const uint8_t *fr = a.data + (uint32_t)fi * a.w * a.h;
  // anclar por los pies (a.base), no por el alto del lienzo: asi las acciones
  // con padding distinto (Hurt, Eat...) quedan todas a la misma altura de suelo
  int x0 = cx - a.w * s / 2, y0 = groundY - (a.base ? a.base : a.h) * s;
  for (int r = 0; r < a.h; r++) {
    const uint8_t *row = fr + r * a.w;
    for (int c = 0; c < a.w; c++) {
      uint8_t idx = row[c];
      if (idx == 0xFF) continue;
      gfx->fillRect(x0 + c * s, y0 + r * s, s, s, sil ? INK_K : m.pal[idx]);
    }
  }
}
void drawPmdAct(uint8_t actId, int cx, int groundY, uint32_t t, bool loop, bool sil, uint8_t maxS) {
  drawPmdActM(pmd, actId, cx, groundY, t, loop, sil, maxS);
}

// picks the pet's next idle behaviour (idlepick.h)
void behNext() {
  uint32_t now = millis();
  beh.t0 = now;
  uint16_t mask = 0;
  if (pmd.has(PMD_WALKL) || pmd.has(PMD_WALKR)) mask |= IDLE_WALK_BIT;
  for (uint8_t a = PMD_POSE; a <= PMD_SIT; a++)
    if (pmd.has(a)) mask |= 1u << a;
  bool exploring = adventureAway(pet, expeditionNowEpoch());
  IdleInput in = { pet.fullness, pet.joy, pet.energy, pet.hygiene, currentDayPhase() == 3, exploring };
  IdlePick p = idlePick(in, mask, (uint32_t)random(0x3fffffff) ^ (now << 5));
  beh.speed = p.slow ? 2.0f : 3.0f;
  if (p.kind == IDLE_WALK) {
    beh.mode = 1;
    beh.targetX = exploring ? 110 + random(246) : 150 + random(176);
    beh.until = now + 15000;
  } else if (p.kind == IDLE_GESTURE) {
    beh.mode = 2;
    beh.act = p.act;
    beh.until = now + pmdActTotalMs(pmd.acts[p.act]) + random(600);
  } else {
    beh.mode = 0;
    beh.until = now + p.holdMs;
  }
}

// shape-drawn emote: never while sleeping or over menus; left of the head so it
// does not collide with the heart or the expedition HUD (right side)
void drawEmote(uint32_t now, int cx) {
  bool blocked = pet.sleeping || pet.showHeart() || bathUntil || feedMenuUntil || confirmUntil ||
                 choiceKind || petEventUntil || wildPromptUntil || gameMenuOpen || morningUntil;
  if (emoteKind && deadlineReached(now, emoteUntil)) emoteKind = VOICE_NONE;
  if (blocked) return;
  bool away = adventureAway(pet, expeditionNowEpoch());
  static bool wasAway = false;
  if (away != wasAway) {  // a trip starts or ends: the first emote comes soon, or the rhythm resets
    wasAway = away;
    nextEmoteAt = now + (away ? 2500 + random(2500) : 8000 + random(8000));
  }
  if (!emoteKind) {
    if (!nextEmoteAt) nextEmoteAt = now + 8000 + random(8000);
    if (!deadlineReached(now, nextEmoteAt)) return;
    PetVoice cue = pet.voiceCue();
    bool need = cue == VOICE_HUNGRY || cue == VOICE_SAD || cue == VOICE_SLEEPY;
    if (away && !need) {  // exploring: ?, ! and sparkles; a real need still wins
      emoteKind = adventureEmoteKind(random(3));
      emoteUntil = now + 2200;
      nextEmoteAt = now + adventureEmoteDelayMs(random(6000));
    } else {
      triggerEmote(cue);
    }
    if (!emoteKind) {
      nextEmoteAt = now + 10000 + random(10000);
      return;
    }
  }
  int bx = cx - 108;
  if (bx < 44) bx = 44;
  int by = 126 + (int)(sinf(now * 0.004f) * 3);
  uint16_t ink = UI_INK;
  if (emoteKind == VOICE_SLEEPY) {  // sweat drop sliding down
    int dy = (now / 70) % 20;
    gfx->fillTriangle(bx + 20, by + dy, bx + 14, by + dy + 12, bx + 26, by + dy + 12, C565(0x6f, 0xb6, 0xe8));
    gfx->fillCircle(bx + 20, by + dy + 13, 6, C565(0x6f, 0xb6, 0xe8));
    return;
  }
  gfx->fillRoundRect(bx, by, 44, 40, 12, UI_WHITE);
  gfx->drawRoundRect(bx, by, 44, 40, 12, ink);
  gfx->fillTriangle(bx + 30, by + 38, bx + 40, by + 38, bx + 44, by + 50, UI_WHITE);
  gfx->drawLine(bx + 40, by + 39, bx + 44, by + 50, ink);
  gfx->drawLine(bx + 30, by + 39, bx + 44, by + 50, ink);
  if (emoteKind == VOICE_HUNGRY) {
    drawMap(SPR_ICON_FOOD, 16, bx + 6, by + 4, 2, false);
  } else if (emoteKind == VOICE_SAD) {
    for (int i = 0; i < 3; i++)
      gfx->fillCircle(bx + 12 + i * 10, by + 20 + (((now / 250) + i) % 3 == 0 ? -3 : 0), 3, ink);
  } else if (emoteKind == EMOTE_QUESTION) {
    gfx->setTextColor(0x4C98);
    gfx->setTextSize(3);
    gfx->setCursor(bx + 13, by + 8);
    gfx->print("?");
  } else if (emoteKind == EMOTE_EXCLAIM) {
    gfx->fillRoundRect(bx + 19, by + 6, 6, 18, 3, UI_BAR_BAD);
    gfx->fillCircle(bx + 22, by + 30, 3, UI_BAR_BAD);
  } else if (emoteKind == EMOTE_SPARKLE) {
    int sx = bx + 22, sy = by + 20, big = ((now / 180) % 2) ? 13 : 10;  // twinkles between two sizes
    gfx->fillTriangle(sx, sy - big, sx - 4, sy, sx + 4, sy, UI_BAR_WARN);
    gfx->fillTriangle(sx, sy + big, sx - 4, sy, sx + 4, sy, UI_BAR_WARN);
    gfx->fillTriangle(sx - big, sy, sx, sy - 4, sx, sy + 4, UI_BAR_WARN);
    gfx->fillTriangle(sx + big, sy, sx, sy - 4, sx, sy + 4, UI_BAR_WARN);
    gfx->fillRect(sx + 10, sy - 14, 3, 3, UI_BAR_WARN);
  } else {  // music notes: the pet sings
    for (int i = 0; i < 2; i++) {
      int nx = bx + 11 + i * 16, ny = by + 28 - i * 4;
      gfx->fillCircle(nx, ny, 4, ink);
      gfx->fillRect(nx + 3, ny - 16, 2, 16, ink);
      gfx->fillRect(nx + 3, ny - 16, 7, 3, ink);
    }
  }
}

// Near the end of a trip the icon of the item the pet found floats up beside it, once.
void drawAdventurePickup(uint32_t now, int petX) {
  static uint32_t shownForEnd = 0, startedAt = 0;
  static bool running = false;
  if (pet.sleeping) return;
  if (!running && shownForEnd != pet.expeditionEndEpoch && adventurePickupDue(pet, expeditionNowEpoch())) {
    shownForEnd = pet.expeditionEndEpoch;
    startedAt = now;
    running = true;
  }
  if (!running) return;
  uint32_t elapsed = now - startedAt;
  if (elapsed >= ADV_PICKUP_MS) { running = false; return; }
  int x = petX + 44, y = PET_GROUND - 78 - adventurePickupRise(elapsed);
  gfx->fillCircle(x, y, 17, UI_WHITE);
  gfx->drawCircle(x, y, 17, UI_INK);
  drawAdventureItemIcon(x, y, pet.expeditionRewardItem, 12, false);
  if ((elapsed / 120) % 2 == 0) {  // sparkle beside the icon
    gfx->fillRect(x + 18, y - 20, 3, 9, UI_BAR_WARN);
    gfx->fillRect(x + 15, y - 17, 9, 3, UI_BAR_WARN);
  }
}

void drawPetPMD() {
  uint32_t now = millis();

  if (pet.evolving()) {
    drawEvolveFX(now);
    return;
  }
  if (evoPmd.loaded) evoPmd.unload();  // termino la evolucion: libera la forma anterior

  PetMood m = pet.mood();
  uint8_t act;
  bool loop = true;
  if (m == MOOD_SLEEPING && pmd.has(PMD_SLEEP)) {
    act = PMD_SLEEP;
    beh.mode = 0;
  } else if (m == MOOD_EATING && pmd.has(PMD_EAT)) {
    act = PMD_EAT;
    beh.t0 = 0;
  } else if (m == MOOD_SAD && pmd.has(PMD_HURT)) {
    act = PMD_HURT;
  } else {
    // contento: el planificador decide (idle / paseo / gesto)
    if (beh.until == 0 || deadlineReached(now, beh.until)) behNext();  // until 0 = not planned yet (deadlineReached never fires for 0)
    if (beh.mode == 1) {
      float d = beh.targetX - beh.x;
      if (fabsf(d) < 4) {
        behNext();
        act = PMD_IDLE;
      } else {
        beh.x += (d > 0 ? beh.speed : -beh.speed);
        act = (d > 0) ? PMD_WALKR : PMD_WALKL;
      }
    } else {
      act = (beh.mode == 2) ? beh.act : PMD_IDLE;
      loop = false;
    }
    if (!pmd.has(act)) act = PMD_IDLE;
  }

  drawPmdAct(act, (int)beh.x, PET_GROUND, now - beh.t0, loop || act == PMD_IDLE, false, 5);

  if (pet.showHeart()) drawMap(SPR_HEART, 32, (int)beh.x + 50, PET_GROUND - 190, 2, false);
  drawEmote(now, (int)beh.x);
  drawAdventurePickup(now, (int)beh.x);
}

// sprite animado desde la SD: zoom entero por pixel, frames a su ritmo
void drawPetSD() {
  int s = mon.scale;
  int w = mon.w * s, h = mon.h * s;
  int x = CX - w / 2;
  int y = PET_CY - h / 2;

  bool sil = false;
  if (pet.evolving()) {
    sil = (millis() / 300) % 2;
  } else if (pet.mood() == MOOD_HAPPY && (millis() / 500) % 2) {
    y -= 6;  // saltito
  }

  uint16_t fm = mon.frameMs ? mon.frameMs : 100;
  uint16_t fi = pet.sleeping ? 0 : (millis() / fm) % mon.frames;
  const uint8_t *fr = mon.data + (uint32_t)fi * mon.w * mon.h;
  for (int r = 0; r < mon.h; r++) {
    const uint8_t *row = fr + r * mon.w;
    for (int c = 0; c < mon.w; c++) {
      uint8_t idx = row[c];
      if (idx == 0xFF) continue;
      gfx->fillRect(x + c * s, y + r * s, s, s, sil ? INK_K : mon.pal[idx]);
    }
  }

  // emotes en vez de expresiones (los sprites importados no tienen anclas)
  if (pet.showHeart()) drawMap(SPR_HEART, 32, x + w - 30, y - 50, 2, false);
}

// ojo cerrado: borra el ojo 3x4 y dibuja el parpado
void overlayEye(const Species &sp, int x, int y, int s, int col) {
  gfx->fillRect(x + col * s, y + sp.eyeRow * s, 3 * s, 4 * s, sp.bodyColor);
  gfx->fillRect(x + col * s, y + (sp.eyeRow + 2) * s, 3 * s, s, INK_K);
}

// borra la sonrisa base y pinta boca abierta (comer) o ceno (triste)
void overlayMouth(const Species &sp, int x, int y, int s, bool open) {
  int mc = sp.mouthCol, mr = sp.mouthRow;
  gfx->fillRect(x + (mc - 3) * s, y + mr * s, 7 * s, 2 * s, sp.bodyColor);
  if (open) {
    gfx->fillRect(x + (mc - 2) * s, y + mr * s, 5 * s, 2 * s, INK_K);
  } else {
    gfx->fillRect(x + (mc - 2) * s, y + mr * s, 5 * s, s, INK_K);
    gfx->fillRect(x + (mc - 3) * s, y + (mr + 1) * s, s, s, INK_K);
    gfx->fillRect(x + (mc + 3) * s, y + (mr + 1) * s, s, s, INK_K);
  }
}

void drawPoops() {
  for (int i = 0; i < pet.poops; i++) {
    drawMap(SPR_POOP, 32, 36 + i * 46, 244, 2, false);
  }
}

void drawBars() {
  drawBar(78, 318, T(S_BAR_FOOD), pet.fullness);
  drawBar(244, 318, T(S_BAR_JOY), pet.joy);
  drawBar(78, 346, T(S_BAR_ENE), pet.energy);
  drawBar(244, 346, T(S_BAR_HYG), pet.hygiene);
}

void drawBar(int x, int y, const char *label, uint8_t val) {
  gfx->setTextColor(inkColor());
  gfx->setTextSize(2);
  gfx->setCursor(x, y);
  gfx->print(label);
  int bx = x + 48, bw = 100, bh = 15;  // +48: deja sitio a etiquetas de 4 letras (EN)
  uint16_t fill = (val >= 50) ? UI_BAR_OK : (val >= 25) ? UI_BAR_WARN : UI_BAR_BAD;
  gfx->fillRoundRect(bx, y, bw, bh, 4, UI_TRACK);
  int fw = (bw - 4) * val / 100;
  if (fw > 0) gfx->fillRoundRect(bx + 2, y + 2, fw, bh - 4, 3, fill);
}

void drawButtons() {
  for (int i = 0; i < 4; i++) {
    bool off = pet.sleeping && i != 2;  // durmiendo solo funciona LUZ
    int bx = buttons[i].cx - BTN_HALF, by = buttons[i].cy - BTN_HALF;
    if (!pet.sleeping) gfx->fillRoundRect(bx, by, 2 * BTN_HALF, 2 * BTN_HALF, 14, UI_WHITE);
    gfx->drawRoundRect(bx, by, 2 * BTN_HALF, 2 * BTN_HALF, 14, inkColor());
    if (!off) drawMap(buttons[i].icon, 16, buttons[i].cx - 16, buttons[i].cy - 16, 2, false);
  }
}

const char *eggMsg() {
  switch (pet.eggCracks()) {
    case 0: return T(S_EGG_TOUCH);
    case 1: return T(S_EGG_MOVES);
    default: return T(S_EGG_ALMOST);
  }
}

const char *statusMsg() {
  if (pet.evolving()) return T(S_EVOLVING);
  if (bathUntil) return "Splish splash!";  // onomatopeya universal
  if (pet.sleeping) return "Zzz...";
  if (pet.eating()) return T(S_EATING);
  if (pet.showHeart()) return T(S_LIKES);
  if (pet.fullness < 25) return T(S_HUNGRY);
  if (pet.hygiene < 25) return T(S_NEEDS_BATH);
  if (pet.energy < 25) return T(S_EXHAUSTED);
  if (pet.joy < 25) return T(S_SAD);
  if (pet.weight > 60) return T(S_CHUBBY);
  if (pet.shiny && pet.ageMinutes < 15) return T(S_IS_SHINY);
  return T(S_HAPPY);
}

// dibuja un mapa de n x n pixeles escalado; silhouette=true lo pinta en tinta
void drawMap(const char *const *map, int n, int x, int y, int s, bool silhouette) {
  for (int r = 0; r < n; r++) {
    for (int c = 0; c < n; c++) {
      char ch = map[r][c];
      if (ch == '.') continue;
      gfx->fillRect(x + c * s, y + r * s, s, s, silhouette ? INK_K : spriteColor(ch));
    }
  }
}
