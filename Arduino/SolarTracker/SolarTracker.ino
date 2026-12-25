// Solar Tracker 2 axes + monitoring (Arduino Uno/Nano)
// Arduino UNO. Libs: Servo, DHT sensor library, SoftwareWire
#include <SoftwareWire.h>
#include <Servo.h>
#include <DHT.h>
#include <EEPROM.h>

const uint8_t PIN_LDR[4] = {A0, A1, A2, A3};   // HG, HD, BG, BD
#define PIN_DHT 2
#define PIN_PV A4          // diviseur panneau
#define PIN_BAT A5         // diviseur batterie (2 en serie, max 6 V)
#define PIN_SDA 7          // I2C logiciel (INA219 pompe)
#define PIN_SCL 8
#define PIN_PUMP 6        // vers l'entree IN du module relais
#define RELAY_ACTIVE_LOW 1 // 1 = le relais colle quand IN est a LOW (cas de la plupart des modules). Mettre 0 sinon
#define PIN_PAN 9
#define PIN_TILT 10

// Reglages
const bool LDR_INVERT = true;   // module LDR: AO monte quand il fait sombre
const int NIGHT = 80;           // lumiere moyenne (0-1023) sous laquelle on considere qu'il fait nuit
// Suivi precis (erreur normalisee: ne depend pas de l'intensite du soleil)
const float DEADBAND = 0.03;    // erreur (-1..1) sous laquelle on ne bouge plus (3 % de desequilibre)
const float BIG_ERR = 0.12;     // au-dessus: saut direct vers la lumiere (mode rapide)
const float K_FAST = 70.0;      // mode rapide: degres de saut pour une erreur de 1 (ex: erreur 0,3 -> saut de 21 degres)
const float MAX_JUMP = 40.0;    // saut maximum en mode rapide (degres)
const float K_DEG = 20.0;       // mode fin (pres de la cible): gain precis. Trop haut = oscille
const float MAX_STEP = 3.0;     // mode fin: degres max par cycle
const float SMOOTH_LDR = 0.6;   // lissage des LDR: 0,1 = tres stable, 1 = brut (0,6 = reactif)
const unsigned MS_PER_DEG = 5;  // temps d'attente du servo apres un saut (ms par degre) avant de relire les LDR
unsigned long tSettle = 0;
const int PAN_MIN = 10, PAN_MAX = 170, TILT_MIN = 20, TILT_MAX = 150;
const int PAN_DIR = 1, TILT_DIR = 1;   // mettre -1 si le panneau tourne a l'envers
const int PAN_PARK = 90, TILT_PARK = 90;
// (VREF supprime: le 5 V reel est mesure automatiquement par readVcc())
const float DIV_BAT = 1.47;            // 4,7k (haut) + 10k (bas): (4,7+10)/10. Batterie 2 en serie, max 6 V -> 4,08 V sur A5
const float DIV_PV = 5.7;              // 47k (haut) + 10k (bas): panneau 12 V (Voc max ~22 V -> 3,9 V). Voc/DIV_PV doit rester < 5 V
float tempPump = 35.0;                 // pompe auto si T > seuil

SoftwareWire sw(PIN_SDA, PIN_SCL);   // INA219 pompe, adresse 0x40
DHT dht(PIN_DHT, DHT11);   // capteur DHT11 (mettre DHT22 si tu reviens au DHT22)
Servo sPan, sTilt;
int pan = PAN_PARK, tilt = TILT_PARK;      // affichage (degres entiers)
float panF = PAN_PARK, tiltF = TILT_PARK;  // position reelle (precision 0,1 degre)
float ldrF[4], ldrGain[4] = {1, 1, 1, 1};  // LDR filtres + etalonnage
bool ldrInit = false, night = false;
bool autoMode = true, pumpAuto = true, pumpOn = false;
int ldr[4];
unsigned long tTrack = 0, tTelem = 0;

// Mesure le vrai 5 V de l'Arduino (reference interne 1,1 V). Evite que la lecture bouge
// quand les servos ou la pompe font chuter l'alimentation USB.
float readVcc() {
  ADMUX = _BV(REFS0) | _BV(MUX3) | _BV(MUX2) | _BV(MUX1);
  delay(3);
  long s = 0;
  for (int i = 0; i < 16; i++) {
    ADCSRA |= _BV(ADSC);
    while (bit_is_set(ADCSRA, ADSC));
    s += ADC;
  }
  return 1125.3 / (s / 16.0);   // volts (1125.3 = ref interne 1,1 V x 1023 / 1000, a calibrer)
}

// Lecture stable: lectures a vide apres changement de voie, 5 blocs de 32 mesures, mediane des blocs.
float readV(uint8_t pin, float div, float vcc) {
  analogRead(pin); delay(2); analogRead(pin);
  float m[5];
  for (int b = 0; b < 5; b++) {
    long s = 0;
    for (int i = 0; i < 32; i++) s += analogRead(pin);
    m[b] = s / 32.0;
  }
  for (int i = 1; i < 5; i++) { float x = m[i]; int j = i - 1; while (j >= 0 && m[j] > x) { m[j + 1] = m[j]; j--; } m[j + 1] = x; }
  return m[2] * vcc / 1023.0 * div;
}

// Lissage (moyenne glissante): 0,15 = tres stable, 0,5 = reactif
float smooth(float &f, float v, bool &init) {
  if (!init) { f = v; init = true; } else f += 0.15 * (v - f);
  return f;
}
float fBat, fPv; bool iBat = false, iPv = false;

uint16_t inaRead(uint8_t reg) {
  sw.beginTransmission(0x40); sw.write(reg); sw.endTransmission();
  sw.requestFrom((uint8_t)0x40, (uint8_t)2);
  uint16_t v = (uint16_t)sw.read() << 8;
  return v | sw.read();
}

// Lumiere d'un LDR (0 = noir, 1023 = tres lumineux), moyenne de 16 mesures
float lightRaw(int i) {
  analogRead(PIN_LDR[i]);
  long sum = 0;
  for (int k = 0; k < 16; k++) sum += analogRead(PIN_LDR[i]);
  float v = sum / 16.0;
  return LDR_INVERT ? 1023.0 - v : v;
}

void readLdr() {
  for (int i = 0; i < 4; i++) {
    float v = constrain(lightRaw(i) * ldrGain[i], 0, 1023);
    if (!ldrInit) ldrF[i] = v; else ldrF[i] += SMOOTH_LDR * (v - ldrF[i]);
    ldr[i] = (int)(ldrF[i] + 0.5);
  }
  ldrInit = true;
}

// Etalonnage: les 4 LDR ne sont jamais identiques. Sous une lumiere uniforme, on egalise leurs valeurs.
struct Cal { byte magic; float g[4]; };
void saveCal() { Cal c; c.magic = 0xA7; for (int i = 0; i < 4; i++) c.g[i] = ldrGain[i]; EEPROM.put(0, c); }
void loadCal() {
  Cal c; EEPROM.get(0, c);
  if (c.magic == 0xA7) for (int i = 0; i < 4; i++) if (c.g[i] > 0.3 && c.g[i] < 3) ldrGain[i] = c.g[i];
}
void calibrate() {
  float s[4] = {0, 0, 0, 0};
  for (int n = 0; n < 40; n++) { for (int i = 0; i < 4; i++) s[i] += lightRaw(i); delay(10); }
  float m = (s[0] + s[1] + s[2] + s[3]) / 4;
  if (m < 50) return;                                  // trop sombre pour etalonner
  for (int i = 0; i < 4; i++) ldrGain[i] = constrain(m / s[i], 0.5, 2.0);
  saveCal(); ldrInit = false;
}

void moveServos(bool force = false) {
  static float lp = -999, lt = -999;
  if (force || fabs(panF - lp) >= 0.25) { sPan.writeMicroseconds(544 + panF * (1856.0 / 180.0)); lp = panF; }
  if (force || fabs(tiltF - lt) >= 0.25) { sTilt.writeMicroseconds(544 + tiltF * (1856.0 / 180.0)); lt = tiltF; }
  pan = (int)(panF + 0.5); tilt = (int)(tiltF + 0.5);
}

// Correction a 2 vitesses: grand desequilibre = saut direct, petit = reglage fin
float ctl(float e) {
  float a = fabs(e), d;
  if (a < DEADBAND) return 0;
  if (a > BIG_ERR) d = constrain(K_FAST * a, 0, MAX_JUMP);
  else d = constrain(K_DEG * (a - DEADBAND), 0, MAX_STEP);
  return e < 0 ? -d : d;
}

void track() {
  if (millis() < tSettle) return;                                   // le servo n'a pas fini de bouger: on ne mesure pas
  readLdr();
  float hg = ldrF[0], hd = ldrF[1], bg = ldrF[2], bd = ldrF[3];   // A0 haut-gauche, A1 haut-droite, A2 bas-gauche, A3 bas-droite
  float avg = (hg + hd + bg + bd) / 4;
  night = night ? (avg < NIGHT + 15) : (avg < NIGHT);               // hysteresis jour/nuit
  float oP = panF, oT = tiltF;
  if (night) {                                                      // nuit: retour doux a la position de repos
    panF += constrain(PAN_PARK - panF, -0.5, 0.5);
    tiltF += constrain(TILT_PARK - tiltF, -0.5, 0.5);
  } else {
    float S = hg + hd + bg + bd + 1;
    float eP = ((hg + bg) - (hd + bd)) / S;                         // (gauche - droite) / total, de -1 a +1
    float eT = ((hg + hd) - (bg + bd)) / S;                         // (haut - bas) / total
    panF  += -ctl(eP) * PAN_DIR;
    tiltF +=  ctl(eT) * TILT_DIR;
  }
  panF = constrain(panF, PAN_MIN, PAN_MAX);
  tiltF = constrain(tiltF, TILT_MIN, TILT_MAX);
  moveServos();
  float jp = fabs(panF - oP), jt = fabs(tiltF - oT), jump = jp > jt ? jp : jt;
  if (jump > 4) { tSettle = millis() + 30 + (unsigned long)(jump * MS_PER_DEG); ldrInit = false; }
}

void handleCmd(String c) {
  c.trim();
  int p = c.indexOf(':');
  String k = p < 0 ? c : c.substring(0, p);
  int v = p < 0 ? 0 : c.substring(p + 1).toInt();
  if (k == "AUTO") autoMode = v;
  else if (k == "PAN") { autoMode = false; panF = constrain(v, PAN_MIN, PAN_MAX); moveServos(true); }
  else if (k == "TILT") { autoMode = false; tiltF = constrain(v, TILT_MIN, TILT_MAX); moveServos(true); }
  else if (k == "CAL") calibrate();
  else if (k == "CALRESET") { for (int i = 0; i < 4; i++) ldrGain[i] = 1; saveCal(); ldrInit = false; }
  else if (k == "PUMP") { pumpAuto = false; pumpOn = v; }
  else if (k == "PUMPAUTO") pumpAuto = v;
  else if (k == "TMAX") tempPump = v;
}

void jf(const char* n, float v, bool last = false) {
  Serial.print('"'); Serial.print(n); Serial.print("\":");
  if (isnan(v)) Serial.print("null"); else Serial.print(v, 3);
  if (!last) Serial.print(',');
}

void telemetry(float t, float h) {
  Serial.print('{');
  float vcc = readVcc();                                  // vrai 5 V de la carte
  jf("pv_v", round(smooth(fPv, readV(PIN_PV, DIV_PV, vcc), iPv) * 100) / 100.0);
  jf("ld_v", (inaRead(0x02) >> 3) * 0.004);              // V (bus INA219)
  jf("ld_i", (int16_t)inaRead(0x01) * 0.1);              // mA (shunt 0,1 ohm)
  jf("bat", round(smooth(fBat, readV(PIN_BAT, DIV_BAT, vcc), iBat) * 100) / 100.0);
  jf("t", t); jf("h", h);
  Serial.print("\"ldr\":["); for (int i = 0; i < 4; i++) { Serial.print(ldr[i]); if (i < 3) Serial.print(','); }
  Serial.print("],\"pan\":"); Serial.print(pan);
  Serial.print(",\"tilt\":"); Serial.print(tilt);
  Serial.print(",\"auto\":"); Serial.print(autoMode);
  Serial.print(",\"pump\":"); Serial.print(pumpOn);
  Serial.print(",\"pauto\":"); Serial.print(pumpAuto);
  Serial.println('}');
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(30);
  digitalWrite(PIN_PUMP, RELAY_ACTIVE_LOW ? HIGH : LOW);   // relais coupe des le demarrage
  pinMode(PIN_PUMP, OUTPUT);
  dht.begin(); sw.begin();
  sPan.attach(PIN_PAN); sTilt.attach(PIN_TILT);
  loadCal();
  sPan.writeMicroseconds(1500); sTilt.writeMicroseconds(1500);
  moveServos(true);
}

void loop() {
  unsigned long now = millis();
  if (Serial.available()) handleCmd(Serial.readStringUntil('\n'));
  if (autoMode && now - tTrack >= 30) { tTrack = now; track(); }
  if (now - tTelem >= 1000) {
    tTelem = now;
    if (!autoMode) for (int k = 0; k < 6; k++) readLdr();
    float t = dht.readTemperature(), h = dht.readHumidity();
    if (pumpAuto && !isnan(t)) pumpOn = (t > tempPump) || (pumpOn && t > tempPump - 2);  // hysteresis 2C
    digitalWrite(PIN_PUMP, (pumpOn ^ RELAY_ACTIVE_LOW) ? HIGH : LOW);
    telemetry(t, h);
  }
}
