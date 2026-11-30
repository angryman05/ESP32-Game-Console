const int BTN_A = 13, BTN_B = 14, BTN_X = 27, BTN_Y = 26, BTN_HOME = 33;
const int JOY_X = 34, JOY_Y = 35;

void setup() {
  Serial.begin(115200);
  int butoane[] = {BTN_A, BTN_B, BTN_X, BTN_Y, BTN_HOME};
  for (int p : butoane) pinMode(p, INPUT_PULLUP);   // apasat = LOW
}

void loop() {
  Serial.printf("A:%d B:%d X:%d Y:%d HOME:%d | JOY x:%4d y:%4d\n",
    !digitalRead(BTN_A), !digitalRead(BTN_B), !digitalRead(BTN_X),
    !digitalRead(BTN_Y), !digitalRead(BTN_HOME),
    analogRead(JOY_X), analogRead(JOY_Y));
  delay(100);
}