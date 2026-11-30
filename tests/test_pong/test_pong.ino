// =====================================================================
//  AngryStation – test Pong (v0.2: serviciu cu X / A)
//  ESP32 (NodeMCU-32S) + ST7735 128x160 + PS5 DualSense (Bluepad32)
//  Control: DualSense SAU joystick + butoane fizice (fallback)
// =====================================================================
#include <Bluepad32.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>

// ------------------------------ INPUT ---------------------------------
// Definit sus, inaintea oricarei functii (Arduino IDE genereaza prototipurile sus).
// Numele "Input" e deja ocupat in biblioteci, de aceea GameInput.
// Jocurile citesc doar structura asta, nu conteaza de unde vine comanda.
struct GameInput {
  float moveY;     // -1 = sus ... +1 = jos
  bool confirm;    // Cross / butonul A
  bool pause;      // Options / butonul HOME
};

// ----------------------------- PINI ----------------------------------
#define TFT_CS   5
#define TFT_DC   16
#define TFT_RST  17

const int BTN_A = 13, BTN_B = 14, BTN_X = 27, BTN_Y = 26;
const int BTN_HOME = 33, BTN_SYNC = 32;
const int JOY_X = 34, JOY_Y = 35;
const int LED_R = 21, LED_G = 22, LED_B = 2;

const bool JOY_INVERT_Y = false;   // pune true daca paleta merge invers cu joystick-ul fizic

// ------------------------- ECRAN + FRAMEBUFFER ------------------------
const int W = 160, H = 128;
Adafruit_ST7735 tft(TFT_CS, TFT_DC, TFT_RST);
GFXcanvas16 fb(W, H);              // 160*128*2 = 40 KB in RAM, desenam aici

const uint16_t BLACK    = ST77XX_BLACK;
const uint16_t WHITE    = ST77XX_WHITE;
const uint16_t CYAN     = ST77XX_CYAN;
const uint16_t RED      = ST77XX_RED;
const uint16_t YELLOW   = ST77XX_YELLOW;
const uint16_t GREY     = 0x7BEF;
const uint16_t DARKGREY = 0x39E7;

void pushFrame() {
  tft.drawRGBBitmap(0, 0, fb.getBuffer(), W, H);   // trimite tot cadrul dintr-o data
}

void centerText(const char* s, int y, int size, uint16_t color) {
  fb.setTextSize(size);
  fb.setTextColor(color);
  int w = strlen(s) * 6 * size;                    // font implicit: 6 px latime / caracter
  fb.setCursor((W - w) / 2, y);
  fb.print(s);
}

// ------------------------- CONTROLLER + SYNC --------------------------
ControllerPtr pad = nullptr;

enum SyncState { DECONECTAT, SYNC_MODE, CONECTAT };
SyncState syncState = DECONECTAT;
unsigned long syncStart = 0;
const unsigned long SYNC_TIMEOUT = 30000;
bool prevSyncBtn = false;

void setLed(bool r, bool g, bool b) {
  digitalWrite(LED_R, r); digitalWrite(LED_G, g); digitalWrite(LED_B, b);
}

void startSync() {
  syncState = SYNC_MODE;
  syncStart = millis();
  BP32.enableNewBluetoothConnections(true);
  Serial.println("SYNC: tine CREATE + PS pe controller");
}

void onConnected(ControllerPtr ctl) {
  if (pad == nullptr) {
    pad = ctl;
    syncState = CONECTAT;
    BP32.enableNewBluetoothConnections(false);
    ctl->setColorLED(0, 255, 255);                 // lightbar cyan
    Serial.println("Controller conectat");
  }
}

void onDisconnected(ControllerPtr ctl) {
  if (pad == ctl) {
    pad = nullptr;
    syncState = DECONECTAT;
    Serial.println("Controller deconectat");
  }
}

bool padOk() { return pad && pad->isConnected(); }

void updateSync() {
  bool btn = !digitalRead(BTN_SYNC);
  if (btn && !prevSyncBtn && syncState != CONECTAT) startSync();
  prevSyncBtn = btn;

  if (syncState == SYNC_MODE && millis() - syncStart > SYNC_TIMEOUT) {
    syncState = DECONECTAT;
    BP32.enableNewBluetoothConnections(false);
    Serial.println("SYNC expirat");
  }

  switch (syncState) {
    case DECONECTAT: setLed(1, 0, 0); break;                      // rosu
    case SYNC_MODE:  setLed(0, 0, (millis() / 250) % 2); break;   // albastru intermitent
    case CONECTAT:   setLed(0, 1, 1); break;                      // cyan
  }
}

// --------------------------- CITIRE INPUT -----------------------------
GameInput in = {0, false, false}, prevIn = {0, false, false};
int joyCenterY = 2048;

bool pressed(bool now, bool before) { return now && !before; }

GameInput readInput() {
  GameInput r = {0, false, false};

  // joystick fizic
  float j = (analogRead(JOY_Y) - joyCenterY) / 2048.0f;
  if (JOY_INVERT_Y) j = -j;
  if (fabs(j) > 0.25f) r.moveY = constrain(j, -1.0f, 1.0f);

  // butoane fizice
  if (!digitalRead(BTN_A))    r.confirm = true;
  if (!digitalRead(BTN_HOME)) r.pause = true;

  // DualSense (are prioritate la miscare daca e folosit)
  if (padOk() && pad->hasData()) {
    float a = pad->axisY() / 512.0f;
    if (fabs(a) > 0.15f) r.moveY = constrain(a, -1.0f, 1.0f);
    uint8_t d = pad->dpad();
    if (d & 0x01) r.moveY = -1;                    // D-pad sus
    if (d & 0x02) r.moveY =  1;                    // D-pad jos
    if (pad->a()) r.confirm = true;                // Cross
    if (pad->miscButtons() & 0x04) r.pause = true; // Options
  }
  return r;
}

void rumble(int ms, uint8_t weak, uint8_t strong) {
  if (padOk()) pad->playDualRumble(0, ms, weak, strong);
}

// ------------------------------- PONG ---------------------------------
enum GameState { TITLE, SERVE, PLAYING, PAUSED, GAME_OVER };   // SERVE = mingea asteapta la mijloc
GameState gs = TITLE;

const int   PW = 3, PH = 24;          // paleta
const int   P1X = 4, P2X = W - 4 - PW;
const int   BALL = 3;
const int   WIN_SCORE = 5;
const float PLAYER_SPEED = 3.0f;
const float AI_SPEED = 1.1f;          // mai mic = AI mai usor de batut
const float BALL_START = 1.8f;
const float BALL_MAX = 4.5f;

float p1y, p2y, bx, by, vx, vy;
int s1, s2;
bool playerWon;
int serveDir = 1;                     // in ce directie pleaca mingea la serviciu

// pune mingea la mijloc, oprita, si asteapta X / A
void resetBall(int dir) {
  bx = W / 2 - BALL / 2;
  by = H / 2 - BALL / 2;
  vx = vy = 0;
  serveDir = dir;
  gs = SERVE;
}

// lanseaza mingea (apelat la apasarea X / A)
void launchBall() {
  float ang = random(-35, 36) * DEG_TO_RAD;
  vx = serveDir * BALL_START * cos(ang);
  vy = BALL_START * sin(ang);
  gs = PLAYING;
}

void newGame() {
  s1 = s2 = 0;
  p1y = p2y = (H - PH) / 2.0f;
  resetBall(random(2) ? 1 : -1);
}

void hitPaddle(float py, int dir) {
  // unghiul depinde de unde loveste mingea paleta: centru = drept, margini = oblic
  float rel = ((by + BALL / 2.0f) - (py + PH / 2.0f)) / (PH / 2.0f);
  rel = constrain(rel, -1.0f, 1.0f);
  float sp = min(sqrtf(vx * vx + vy * vy) * 1.06f, BALL_MAX);   // accelereaza la fiecare lovitura
  float ang = rel * 55.0f * DEG_TO_RAD;
  vx = dir * sp * cos(ang);
  vy = sp * sin(ang);
}

void scored(bool player) {
  if (player) rumble(120, 0x60, 0x20);   // vibratie scurta: ai dat punct
  else        rumble(300, 0x40, 0xC0);   // vibratie mai puternica: ai luat punct

  if (s1 >= WIN_SCORE || s2 >= WIN_SCORE) {
    playerWon = s1 > s2;
    gs = GAME_OVER;
  } else {
    resetBall(player ? 1 : -1);          // serveste spre cel care a luat punct
  }
}

void updatePaddles() {
  // jucator (stanga)
  p1y = constrain(p1y + in.moveY * PLAYER_SPEED, 0.0f, (float)(H - PH));

  // AI (dreapta): urmareste mingea doar cand vine spre el, altfel revine la centru
  if (vx > 0) p2y += constrain(by - PH / 2.0f - p2y, -AI_SPEED, AI_SPEED);
  else        p2y += constrain((H - PH) / 2.0f - p2y, -0.6f, 0.6f);
  p2y = constrain(p2y, 0.0f, (float)(H - PH));
}

void updateGame() {
  updatePaddles();

  // minge
  bx += vx;
  by += vy;
  if (by <= 0)        { by = 0;        vy =  fabs(vy); }
  if (by >= H - BALL) { by = H - BALL; vy = -fabs(vy); }

  // coliziune paleta jucator
  if (vx < 0 && bx <= P1X + PW && bx + BALL >= P1X &&
      by + BALL >= p1y && by <= p1y + PH) {
    bx = P1X + PW;
    hitPaddle(p1y, +1);
    rumble(40, 0x30, 0x00);
  }
  // coliziune paleta AI
  if (vx > 0 && bx + BALL >= P2X && bx <= P2X + PW &&
      by + BALL >= p2y && by <= p2y + PH) {
    bx = P2X - BALL;
    hitPaddle(p2y, -1);
  }

  // punct
  if (bx < -BALL)  { s2++; scored(false); }
  else if (bx > W) { s1++; scored(true);  }
}

// ------------------------------ DESEN ---------------------------------
void drawField() {
  fb.fillScreen(BLACK);
  for (int y = 0; y < H; y += 8) fb.fillRect(W / 2 - 1, y, 2, 4, DARKGREY);   // fileul

  char buf[4];
  fb.setTextSize(2);
  fb.setTextColor(GREY);
  snprintf(buf, sizeof(buf), "%d", s1);
  fb.setCursor(W / 2 - 12 - 12 * strlen(buf), 4); fb.print(buf);
  snprintf(buf, sizeof(buf), "%d", s2);
  fb.setCursor(W / 2 + 12, 4); fb.print(buf);

  fb.fillRect(P1X, (int)p1y, PW, PH, CYAN);
  fb.fillRect(P2X, (int)p2y, PW, PH, RED);
  fb.fillRect((int)bx, (int)by, BALL, BALL, WHITE);
}

void drawTitle() {
  fb.fillScreen(BLACK);
  centerText("ANGRY", 14, 3, RED);
  centerText("STATION", 40, 2, WHITE);
  centerText("- PONG -", 66, 1, CYAN);

  if ((millis() / 500) % 2) centerText("Apasa X / A", 86, 1, YELLOW);

  if (padOk())                     centerText("DualSense conectat", 110, 1, CYAN);
  else if (syncState == SYNC_MODE) centerText("SYNC: CREATE + PS", 110, 1, GREY);
  else                             centerText("Joystick fizic / SYNC", 110, 1, GREY);
}

void drawServe() {
  drawField();
  if ((millis() / 500) % 2) centerText("X / A = start", H - 16, 1, YELLOW);
}

void drawPause() {
  drawField();
  fb.fillRect(30, 44, 100, 40, BLACK);
  fb.drawRect(30, 44, 100, 40, WHITE);
  centerText("PAUZA", 52, 2, WHITE);
  centerText("X / A = continua", 72, 1, GREY);
}

void drawGameOver() {
  fb.fillScreen(BLACK);
  centerText(playerWon ? "AI CASTIGAT!" : "AI PIERDUT", 30, 2, playerWon ? CYAN : RED);
  char buf[12];
  snprintf(buf, sizeof(buf), "%d - %d", s1, s2);
  centerText(buf, 60, 2, WHITE);
  if ((millis() / 500) % 2) centerText("X / A = din nou", 96, 1, YELLOW);
}

// ------------------------------ SETUP ---------------------------------
unsigned long lastFrame = 0;
const unsigned long FRAME_MS = 20;    // ~50 cadre pe secunda

void setup() {
  Serial.begin(115200);

  int butoane[] = {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_HOME, BTN_SYNC};
  for (int p : butoane) pinMode(p, INPUT_PULLUP);
  pinMode(LED_R, OUTPUT); pinMode(LED_G, OUTPUT); pinMode(LED_B, OUTPUT);

  // calibrare joystick: la pornire nu-l atinge, citim centrul
  long sum = 0;
  for (int i = 0; i < 16; i++) { sum += analogRead(JOY_Y); delay(2); }
  joyCenterY = sum / 16;
  Serial.printf("Centru joystick Y: %d\n", joyCenterY);

  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);                 // 160 x 128, landscape
  tft.setSPISpeed(26000000);          // daca apar pixeli ciudati, scade la 16000000
  tft.fillScreen(BLACK);

  BP32.setup(&onConnected, &onDisconnected);
  BP32.enableVirtualDevice(false);    // fara mouse virtual din touchpad
  BP32.enableNewBluetoothConnections(false);   // doar controllere deja asociate
}

// ------------------------------- LOOP ---------------------------------
void loop() {
  BP32.update();
  updateSync();

  unsigned long now = millis();
  if (now - lastFrame < FRAME_MS) { delay(1); return; }
  lastFrame = now;

  prevIn = in;
  in = readInput();
  bool conf = pressed(in.confirm, prevIn.confirm);
  bool pau  = pressed(in.pause,   prevIn.pause);

  // logica
  switch (gs) {
    case TITLE:     if (conf) newGame(); break;
    case SERVE:     updatePaddles(); if (conf) launchBall(); break;
    case PLAYING:   if (pau) gs = PAUSED; else updateGame(); break;
    case PAUSED:    if (pau || conf) gs = PLAYING; break;
    case GAME_OVER: if (conf) newGame(); break;
  }

  // desen in framebuffer, apoi un singur transfer spre ecran
  switch (gs) {
    case TITLE:     drawTitle();    break;
    case SERVE:     drawServe();    break;
    case PLAYING:   drawField();    break;
    case PAUSED:    drawPause();    break;
    case GAME_OVER: drawGameOver(); break;
  }
  pushFrame();
}