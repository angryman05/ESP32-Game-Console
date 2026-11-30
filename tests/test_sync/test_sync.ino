#include <Bluepad32.h>

const int BTN_SYNC = 32;
const int LED_R = 21, LED_G = 22, LED_B = 2;
const unsigned long SYNC_TIMEOUT = 30000;   // 30 secunde

enum Stare { DECONECTAT, SYNC_MODE, CONECTAT };
Stare stare = DECONECTAT;
ControllerPtr pad = nullptr;
unsigned long syncStart = 0;
bool prevBtn = false;

void setLed(bool r, bool g, bool b) {
  digitalWrite(LED_R, r); digitalWrite(LED_G, g); digitalWrite(LED_B, b);
}

void intraInSync() {
  stare = SYNC_MODE;
  syncStart = millis();
  BP32.enableNewBluetoothConnections(true);
  Serial.println("SYNC: tine CREATE + PS pe controller");
}

void iesiDinSync() {
  BP32.enableNewBluetoothConnections(false);
}

void onConnected(ControllerPtr ctl) {
  if (pad == nullptr) {
    pad = ctl;
    stare = CONECTAT;
    iesiDinSync();
    ctl->setColorLED(0, 255, 255);          // lightbar cyan, ca LED-ul
    Serial.println("Controller conectat");
  }
}

void onDisconnected(ControllerPtr ctl) {
  if (pad == ctl) {
    pad = nullptr;
    stare = DECONECTAT;
    Serial.println("Controller deconectat");
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(BTN_SYNC, INPUT_PULLUP);
  pinMode(LED_R, OUTPUT); pinMode(LED_G, OUTPUT); pinMode(LED_B, OUTPUT);

  BP32.setup(&onConnected, &onDisconnected);
  BP32.enableNewBluetoothConnections(false);   // la pornire: doar controllere cunoscute
}

void loop() {
  BP32.update();

  // butonul SYNC, detectat la apăsare
  bool btn = !digitalRead(BTN_SYNC);
  if (btn && !prevBtn && stare != CONECTAT) intraInSync();
  prevBtn = btn;

  // ieșire din sync după 30s fără conectare
  if (stare == SYNC_MODE && millis() - syncStart > SYNC_TIMEOUT) {
    stare = DECONECTAT;
    iesiDinSync();
    Serial.println("SYNC expirat");
  }

  // LED-ul
  switch (stare) {
    case DECONECTAT: setLed(1, 0, 0); break;                     // roșu
    case SYNC_MODE:  setLed(0, 0, (millis() / 250) % 2); break;  // albastru intermitent
    case CONECTAT:   setLed(0, 1, 1); break;                     // cyan
  }

  delay(10);
}