/*
 * esp32_coproc_v12.ino — STM32 Studio : ESP32 « coprocesseur radio » de la carte STM32F746
 * Branché par son câble USB sur la prise USB OTG CN13 de la carte (la carte l'alimente et lui parle à 115200 bauds).
 * La carte choisit le mode par des lignes de commande commençant par '~' ; l'ESP32 répond par des lignes '#'.
 *
 *  ~MODE OBDWIFI [nom]          OBD par un adaptateur ELM327 WiFi (recherche auto « OBD », « ELM », « V-LINK »),
 *                               liaison TCP vers la passerelle:35000, puis pont transparent
 *  ~MODE OBDBT [nom|adresse] [code]  OBD par un ELM327 Bluetooth classique (recherche auto, code 1234 par défaut)
 *  ~MODE OBDBLE [nom]           OBD par un adaptateur Bluetooth basse consommation (Vgate iCar Pro BLE, OBDLink CX…)
 *  ~MODE NET nom|motdepasse     rejoint un WiFi (box, partage de connexion du téléphone) et donne l'heure Internet
 *  ~MODE OFF                    radio coupée
 *  ~SCAN WIFI | ~SCAN BT | ~SCAN BLE   liste les réseaux / appareils autour
 *  ~STATUS                      état actuel
 *  ~SAVE                        garde le mode actuel : l'ESP32 redémarre dedans (voiture sans studio)
 *  ~NET nom|motdepasse          mémorise le WiFi Internet (sans changer de mode)
 *
 * Réponses : #ESP32 …, #MODE …, #WIFI …, #BT …, #BLE …, #TCP …, #SCAN …, #NET ip, #TIME <secondes depuis 1970>, #ERR …
 * Dans les modes OBD, tout le reste passe tel quel entre la carte et l'ELM327.
 *
 * v12 : formules Renault corrigées (ventilateur déclenché à ~95 C) : eau 21A2[13] x 0,625 - 40, air 21A2[14] x 0,625 - 40,
 *       tension 8 + 21A2[15] / 32.
 * v11 : mesures Renault décodées (Symbol 2011, relevés de Code) : régime 21A2 octets 7-8, eau 21A2[11]-40,
 *       air 21A2[12]-40, pression collecteur 21A0 octets 12-13 / 16 (mbar), tension 21A2[15] x 0,08 (à confirmer).
 * v10 : VIN lu dans le bloc Renault 2181, identification 2180 en hexadécimal, blocs affichés par 8 octets numérotés,
 *       boutons « Figer » (compare à une photo des valeurs) et « Copier » (texte à coller dans la discussion).
 * v9 : si le calculateur refuse l'OBD standard (réponse 7F 01 xx), passage en mode Renault (KWP2000 constructeur,
 *      calculateur 7A) : session 10C0, identification 2180, recherche des blocs de mesures 21xx, affichage des octets
 *      (ceux qui bougent en couleur), défauts par 17FF00 / 1800FF00, effacement 14FF00. En-têtes affichés (ATH1).
 * v8 : profils de connexion repris des applis Torque et MotorData : en plus des protocoles standard, profil
 *      Renault / Dacia (KWP rapide, calculateur moteur à l'adresse 7A : ATSH 817AF1, ATIB 10, ATST 32, ATSW 00,
 *      session 10C0) et Sagem (ATSH 8110F1). Si le calculateur Renault répond mais refuse l'OBD standard, son
 *      identification (2180) est lue et affichée.
 * v7 : connexion au calculateur fiable sur K-line (Renault…) : protocole essayé un par un (auto, KWP rapide,
 *      KWP 5 bauds, ISO 9141) jusqu'à ce que « 0100 » réponde, puis protocole FIXÉ (plus de « SEARCHING… » à
 *      chaque demande) ; seules les valeurs que le calculateur annonce (0100 / 0120 / 0140) sont demandées ;
 *      réinitialisation si le calculateur ne répond plus ; 120 ms entre deux demandes.
 * v6 : la page montre les derniers échanges brutes avec l'adaptateur (diagnostic) ; une valeur dont la réponse
 *      n'est pas comprise 3 fois de suite est marquée « - » avec la réponse reçue.
 * v5 : ANALYSE OBD AUTONOME (~MODE ANALYSE, mode par défaut) : l'ESP32 seul, sans la carte, rejoint l'adaptateur
 *      ELM327 WiFi, lit le véhicule (protocole, VIN, tension, défauts, régime, vitesse, températures, charge,
 *      papillon, débit d'air, correcteurs d'injection…), signale ce qui sort de la normale, et montre tout sur la
 *      page http://192.168.4.1 (WiFi STM32-Studio). Lecture / effacement des codes défaut depuis la page.
 * v4 : la page du téléphone tourne dans sa propre tâche : elle répond même pendant une recherche WiFi /
 *      Bluetooth ou une tentative de connexion à l'adaptateur (qui bloquent la boucle plusieurs secondes).
 * v3 : TÉLÉPHONE — l'ESP32 crée le WiFi « STM32-Studio » (mot de passe stm32studio) ; sur le téléphone, ouvrir
 *      http://192.168.4.1 : journal de la carte en direct, boutons (applis, son, modes de l'ESP32), commande libre.
 *      ~AP OFF / ~AP ON coupe / remet ce WiFi (gardé au démarrage).
 * v2 : démarrage doux pour le 5 V de CN13 (puissance WiFi réduite, radio lancée après 2 s, détecteur de
 *      sous-tension désactivé) : la v1 redémarrait en boucle à l'allumage du WiFi quand la carte était alimentée par un PC.
 *
 * Arduino IDE : cœur « esp32 » d'Espressif (3.x), carte « ESP32 Dev Module »,
 * Partition Scheme : « Huge APP (3MB No OTA/1MB SPIFFS) » (Bluetooth + BLE + WiFi ne tiennent pas dans 1,2 Mo).
 */
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include "BluetoothSerial.h"
#include <BLEDevice.h>
#include <time.h>
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"
#include "esp_gap_bt_api.h"
// code d'appairage utilisé par BluetoothSerial (variables globales de la bibliothèque)
extern esp_bt_pin_code_t _pin_code;
extern uint8_t _pin_code_len;

enum Mode { M_OFF, M_OBDWIFI, M_OBDBT, M_OBDBLE, M_NET, M_ANALYSE };
static const char *const MNAME[] = {"OFF", "OBDWIFI", "OBDBT", "OBDBLE", "NET", "ANALYSE"};

static Mode mode = M_OFF;
static String arg1, arg2;                    // paramètres du mode (nom, code / mot de passe)
static Preferences prefs;
static WebServer web(80);
static bool apOn = true, phone = false; static uint32_t tWeb = 0;
static String logs[80]; static uint32_t logN = 0;     // journal de la carte pour le téléphone
static SemaphoreHandle_t mtx;                           // partagé entre la boucle et la tâche de la page
static String webCmd;                                   // commande pour l'ESP venue de la page (traitée par la boucle)
void logPush(const String &l) { xSemaphoreTake(mtx, portMAX_DELAY); logs[logN % 80] = l; logN++; xSemaphoreGive(mtx); }
void apStart();
void webSetup();
static WiFiClient elm;
static BluetoothSerial bt;
static bool btOn = false, bleOn = false, wifiSaid = false, timeSent = false;
static uint32_t tTry = 0, tTcp = 0;
static String line; static bool inCmd = false, atLineStart = true;

// ---- BLE ----
static BLEClient *bleCli = nullptr;
static BLERemoteCharacteristic *bleTx = nullptr, *bleRx = nullptr;   // tx : on écrit vers l'ELM ; rx : notifications
static volatile bool bleLinked = false;
static uint8_t bleBuf[512]; static volatile uint16_t bleH = 0, bleT = 0;

void etat(const String &m);
void setMode(Mode m, const String &a, const String &b);
void handleCmd(String c);
bool obdName(String n);
void bleNotify(BLERemoteCharacteristic *c, uint8_t *d, size_t n, bool isNotify);
bool bleConnect();
void scanWifi();
void scanBt();
void scanBle();
void radiosOff();
void anReset();
static bool anWantDtc = true, anClear = false;
void anPoll(uint32_t now);
String anJson();

void etat(const String &m) { Serial.print('#'); Serial.println(m); }

bool obdName(String n) {
  n.toUpperCase();
  return n.indexOf("OBD") >= 0 || n.indexOf("ELM") >= 0 || n.indexOf("V-LINK") >= 0 || n.indexOf("VLINK") >= 0 ||
         n.indexOf("VGATE") >= 0 || n.indexOf("ICAR") >= 0 || n.indexOf("KONNWEI") >= 0;
}

void radiosOff() {
  if (elm.connected()) elm.stop();
  if (btOn) { bt.end(); btOn = false; }
  if (bleOn) { if (bleCli && bleCli->isConnected()) bleCli->disconnect(); bleLinked = false; bleTx = bleRx = nullptr; }
  WiFi.disconnect(false); WiFi.mode(apOn ? WIFI_AP : WIFI_OFF);
  if (apOn) apStart();
  wifiSaid = false; timeSent = false;
}
void apStart() {
  WiFi.softAP("STM32-Studio", "stm32studio");
  WiFi.setTxPower(WIFI_POWER_11dBm);
}

void setMode(Mode m, const String &a, const String &b) {
  radiosOff();
  mode = m; arg1 = a; arg2 = b; tTry = 0; tTcp = 0;
  etat(String("MODE ") + MNAME[m] + (a.length() ? " " + a : ""));
  if (m == M_OBDWIFI || m == M_NET || m == M_ANALYSE) { WiFi.mode(apOn ? WIFI_AP_STA : WIFI_STA); if (apOn) apStart(); WiFi.setTxPower(WIFI_POWER_11dBm); WiFi.setAutoReconnect(true); }   // pointes de courant plus faibles
  if (m == M_OBDBT) {
    btOn = bt.begin("STM32-OBD", true);                    // ESP32 = maître (il appelle l'ELM327)
    String pin = b.length() ? b : "1234";             // code d'appairage « ancien style » des ELM327
    _pin_code_len = (uint8_t)min((int)pin.length(), 16); memcpy(_pin_code, pin.c_str(), _pin_code_len);
    esp_bt_gap_set_pin(ESP_BT_PIN_TYPE_FIXED, _pin_code_len, _pin_code);
    if (!btOn) etat("ERR Bluetooth indisponible");
  }
  if (m == M_OBDBLE && !bleOn) { BLEDevice::init("STM32-OBD"); bleOn = true; }
}

// ---------------------------------------------------------------- scans
void scanWifi() {
  if (mode == M_OBDBT || mode == M_OBDBLE) { etat("ERR scan WiFi impossible en mode Bluetooth (~MODE OFF d'abord)"); return; }
  if (WiFi.getMode() == WIFI_OFF) { WiFi.mode(WIFI_STA); WiFi.setTxPower(WIFI_POWER_11dBm); }
  else if (WiFi.getMode() == WIFI_AP) WiFi.mode(WIFI_AP_STA);
  int n = WiFi.scanNetworks();
  etat("SCAN WIFI " + String(n));
  for (int i = 0; i < n; i++)
    etat("SCAN  " + WiFi.SSID(i) + "  " + String(WiFi.RSSI(i)) + " dBm  canal " + String(WiFi.channel(i)) +
         (WiFi.encryptionType(i) == WIFI_AUTH_OPEN ? "  ouvert" : "  mot de passe") + (obdName(WiFi.SSID(i)) ? "  <- OBD" : ""));
  etat("SCAN FIN");
}
void scanBt() {
  bool tmp = !btOn;
  if (tmp) btOn = bt.begin("STM32-OBD", true);
  BTScanResults *r = bt.discover(8000);
  int n = r ? r->getCount() : 0;
  etat("SCAN BT " + String(n));
  for (int i = 0; i < n; i++) {
    BTAdvertisedDevice *d = r->getDevice(i);
    etat("SCAN  " + String(d->haveName() ? d->getName().c_str() : "?") + "  " + d->getAddress().toString() +
         (d->haveRSSI() ? "  " + String(d->getRSSI()) + " dBm" : "") + (d->haveName() && obdName(d->getName().c_str()) ? "  <- OBD" : ""));
  }
  etat("SCAN FIN");
  if (tmp && mode != M_OBDBT) { bt.end(); btOn = false; }
}
void scanBle() {
  if (!bleOn) { BLEDevice::init("STM32-OBD"); bleOn = true; }
  BLEScan *s = BLEDevice::getScan(); s->setActiveScan(true);
  BLEScanResults *r = s->start(5, false);
  int n = r ? r->getCount() : 0;
  etat("SCAN BLE " + String(n));
  for (int i = 0; i < n; i++) {
    BLEAdvertisedDevice d = r->getDevice(i);
    String nm = d.haveName() ? String(d.getName().c_str()) : String("?");
    etat("SCAN  " + nm + "  " + String(d.getAddress().toString().c_str()) + "  " + String(d.getRSSI()) + " dBm" + (obdName(nm) ? "  <- OBD" : ""));
  }
  s->clearResults();
  etat("SCAN FIN");
}

// ---------------------------------------------------------------- BLE : liaison avec l'adaptateur
void bleNotify(BLERemoteCharacteristic *c, uint8_t *d, size_t n, bool isNotify) {
  (void)c; (void)isNotify;
  for (size_t i = 0; i < n; i++) { uint16_t nx = (bleH + 1) % sizeof bleBuf; if (nx != bleT) { bleBuf[bleH] = d[i]; bleH = nx; } }
}
bool bleConnect() {
  BLEScan *s = BLEDevice::getScan(); s->setActiveScan(true);
  etat("BLE recherche de l'adaptateur...");
  BLEScanResults *r = s->start(5, false);
  int best = -1, rssi = -999;
  for (int i = 0; r && i < r->getCount(); i++) {
    BLEAdvertisedDevice d = r->getDevice(i);
    String nm = d.haveName() ? String(d.getName().c_str()) : String("");
    bool ok = arg1.length() ? (nm.equalsIgnoreCase(arg1) || String(d.getAddress().toString().c_str()).equalsIgnoreCase(arg1)) : obdName(nm);
    if (ok && d.getRSSI() > rssi) { best = i; rssi = d.getRSSI(); }
  }
  if (best < 0) { s->clearResults(); etat("BLE aucun adaptateur OBD trouve (contact mis ?)"); return false; }
  BLEAdvertisedDevice dev = r->getDevice(best);
  s->clearResults();
  etat("BLE connexion a " + String(dev.getName().c_str()) + " " + String(dev.getAddress().toString().c_str()));
  if (!bleCli) bleCli = BLEDevice::createClient();
  if (!bleCli->connect(&dev)) { etat("BLE echec de connexion"); return false; }
  // services série connus des adaptateurs : FFF0 (FFF1 notif. / FFF2 écriture), FFE0 (FFE1), Nordic UART
  static const char *const SV[][3] = {
    {"0000fff0-0000-1000-8000-00805f9b34fb", "0000fff1-0000-1000-8000-00805f9b34fb", "0000fff2-0000-1000-8000-00805f9b34fb"},
    {"0000ffe0-0000-1000-8000-00805f9b34fb", "0000ffe1-0000-1000-8000-00805f9b34fb", "0000ffe1-0000-1000-8000-00805f9b34fb"},
    {"6e400001-b5a3-f393-e0a9-e50e24dcca9e", "6e400003-b5a3-f393-e0a9-e50e24dcca9e", "6e400002-b5a3-f393-e0a9-e50e24dcca9e"},
    {"e7810a71-73ae-499d-8c15-faa9aef0c3f2", "bef8d6c9-9c21-4c9e-b632-bd58c1009f9f", "bef8d6c9-9c21-4c9e-b632-bd58c1009f9f"}};
  for (auto &sv : SV) {
    BLERemoteService *srv = bleCli->getService(BLEUUID(sv[0]));
    if (!srv) continue;
    bleRx = srv->getCharacteristic(BLEUUID(sv[1])); bleTx = srv->getCharacteristic(BLEUUID(sv[2]));
    if (bleRx && bleTx && bleRx->canNotify()) {
      bleRx->registerForNotify(bleNotify);
      bleLinked = true;
      etat("BLE connecte (service " + String(sv[0]).substring(4, 8) + ")");
      return true;
    }
  }
  etat("BLE service serie inconnu sur cet adaptateur");
  bleCli->disconnect();
  return false;
}

// ---------------------------------------------------------------- commandes de la carte
void handleCmd(String c) {
  c.trim();
  String u = c; u.toUpperCase();
  int sp = c.indexOf(' ');
  String rest = sp > 0 ? c.substring(sp + 1) : "";
  if (u.startsWith("MODE ")) {
    String m = rest; int s2 = m.indexOf(' '); String p = s2 > 0 ? m.substring(s2 + 1) : ""; m = s2 > 0 ? m.substring(0, s2) : m; m.toUpperCase();
    if (m == "OBDWIFI") setMode(M_OBDWIFI, p, "");
    else if (m == "ANALYSE") setMode(M_ANALYSE, p, "");
    else if (m == "OBDBT") { int s3 = p.lastIndexOf(' '); String pin = ""; if (s3 > 0 && p.substring(s3 + 1).length() <= 8 && isDigit(p[s3 + 1])) { pin = p.substring(s3 + 1); p = p.substring(0, s3); } setMode(M_OBDBT, p, pin); }
    else if (m == "OBDBLE") setMode(M_OBDBLE, p, "");
    else if (m == "NET") { int b = p.indexOf('|'); String ss = b >= 0 ? p.substring(0, b) : p, pw = b >= 0 ? p.substring(b + 1) : "";
      if (!ss.length()) { ss = prefs.getString("netssid", ""); pw = prefs.getString("netpass", ""); }
      if (!ss.length()) { etat("ERR pas de WiFi Internet memorise (~MODE NET nom|motdepasse)"); return; }
      setMode(M_NET, ss, pw); }
    else if (m == "OFF") setMode(M_OFF, "", "");
    else etat("ERR mode inconnu : " + m);
  } else if (u.startsWith("NET ")) {
    int b = rest.indexOf('|'); prefs.putString("netssid", b >= 0 ? rest.substring(0, b) : rest); prefs.putString("netpass", b >= 0 ? rest.substring(b + 1) : "");
    etat("NET memorise : " + (b >= 0 ? rest.substring(0, b) : rest));
  } else if (u.startsWith("LOG ")) logPush(c.substring(4));        // ligne du journal de la carte (pour le téléphone)
  else if (u == "AP OFF" || u == "AP ON") {
    apOn = u == "AP ON"; prefs.putBool("ap", apOn);
    setMode(mode, arg1, arg2);
    etat(apOn ? "AP WiFi STM32-Studio actif (telephone : http://192.168.4.1)" : "AP WiFi coupe");
  }
  else if (u == "DTC") { anWantDtc = true; etat("ANALYSE lecture des codes defaut demandee"); }
  else if (u == "CLEAR") { anClear = true; etat("ANALYSE effacement des codes defaut demande"); }
  else if (u == "SCAN WIFI") scanWifi();
  else if (u == "SCAN BT") scanBt();
  else if (u == "SCAN BLE") scanBle();
  else if (u == "SAVE") { prefs.putUChar("mode", mode); prefs.putString("a1", arg1); prefs.putString("a2", arg2); etat(String("SAVE mode ") + MNAME[mode] + " garde au demarrage"); }
  else if (u == "STATUS") {
    String s = String("ETAT ") + MNAME[mode];
    if (mode == M_OBDWIFI || mode == M_NET || mode == M_ANALYSE) s += WiFi.status() == WL_CONNECTED ? "  WiFi " + WiFi.SSID() + " " + WiFi.localIP().toString() : "  WiFi non connecte";
    if (mode == M_OBDWIFI || mode == M_ANALYSE) s += elm.connected() ? "  TCP ok" : "  TCP non";
    if (mode == M_OBDBT) s += bt.connected() ? "  Bluetooth connecte" : "  Bluetooth non connecte";
    if (mode == M_OBDBLE) s += bleLinked ? "  BLE connecte" : "  BLE non connecte";
    etat(s);
  } else etat("ERR commande inconnue : " + c);
}

// ---------------------------------------------------------------- démarrage et boucle
void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);              // pas de redémarrage sur une chute brève du 5 V (pointes du WiFi)
  setCpuFrequencyMhz(160);                                // un peu moins de courant
  Serial.setRxBufferSize(2048);
  Serial.begin(115200);
  mtx = xSemaphoreCreateMutex();
  prefs.begin("coproc", false);
  apOn = prefs.getBool("ap", true);
  delay(200);
  etat("ESP32 coproc v12 (WiFi, Bluetooth, BLE, telephone, analyse OBD)");
  delay(2000);                                            // laisse le 5 V se stabiliser avant d'allumer la radio
  Mode m = (Mode)prefs.getUChar("mode", M_ANALYSE);
  setMode(m, prefs.getString("a1", ""), prefs.getString("a2", ""));
  webSetup();
  if (apOn) etat("AP WiFi STM32-Studio (mot de passe stm32studio) : telephone sur http://192.168.4.1");
}

static String jsonEsc(const String &s);

// ---------------------------------------------------------------- analyse OBD autonome (mode ANALYSE)
struct Pid { const char *cmd, *nom, *unite; int nb; float v; uint32_t t; bool ok, absent; int fails; };
static Pid PIDS[] = {
  {"010C", "Regime", "tr/min", 2}, {"010D", "Vitesse", "km/h", 1}, {"0105", "Eau moteur", "C", 1},
  {"0104", "Charge moteur", "%", 1}, {"0111", "Papillon", "%", 1}, {"010F", "Air admission", "C", 1},
  {"0110", "Debit d'air", "g/s", 2}, {"010B", "Pression admission", "kPa", 1}, {"0106", "Correcteur court", "%", 1},
  {"0107", "Correcteur long", "%", 1}, {"010E", "Avance allumage", "deg", 1}, {"012F", "Niveau carburant", "%", 1},
  {"015C", "Huile moteur", "C", 1}, {"0142", "Tension calculateur", "V", 2}, {"011F", "Moteur tourne depuis", "s", 2},
  {"0121", "Km avec voyant", "km", 2}, {"0131", "Km depuis effacement", "km", 2}};
static const int NP = sizeof PIDS / sizeof PIDS[0];
static int anSt = 0, anPid = 0, anNoData = 0; static uint32_t anT = 0, anTmo = 0;
static String anBuf, anLast, anProto = "?", anVin = "", anVolt = "", anDtc = "", anMsg = "en attente de l'adaptateur";
static bool anIsCan = false;
static uint32_t anCycles = 0;
static const int NRAW = 12; static String anRaw[NRAW]; static uint32_t anRawN = 0;     // derniers échanges bruts (diagnostic)
static String rawClean(const String &r) { String o; for (char c : r) { if (c == '\r' || c == '\n') { if (o.length() && o[o.length() - 1] != '|') o += '|'; } else if (c >= 32 && c < 127) o += c; } return o.length() > 96 ? o.substring(0, 96) : o; }
/* initialisation : 0..5 réglages, 6 ATSPx, 7 « 0100 » (réponse ?), 8 ATDPN, 9 protocole fixé, 10 0120, 11 0140, 12 ATRV, 13 0902 */
static const char *const SETUP[] = {"ATZ", "ATE0", "ATL0", "ATS0", "ATH1", "ATAT1"};
/* profils de connexion (essayés dans l'ordre jusqu'à ce que « 0100 » réponde) — Renault / Dacia et Sagem : réglages
   des applis Torque (« Dacia Logan », « Renault Scenic », « Renault Kangoo DCM12 », « Sagem 2000 ») et MotorData */
struct Prof { const char *nom, *cmds; };
static const Prof PROFS[] = {
  {"automatique", "ATSP0"},
  {"KWP rapide (OBD standard)", "ATSP5"},
  {"Renault / Dacia KWP (calculateur 7A)", "ATSP5|ATIB10|ATSH817AF1|ATST32|ATSW00"},
  {"Renault KWP + session diagnostic", "ATSP5|ATIB10|ATSH817AF1|ATST32|ATSW00|ATFI|10C0"},
  {"Sagem (calculateur 10)", "ATSP5|ATSH8110F1|ATFI|3E"},
  {"KWP 5 bauds", "ATSP4"},
  {"ISO 9141-2", "ATSP3"},
  {"CAN 11 bits 500k", "ATSP6"},
  {"CAN 11 bits 250k", "ATSP8"}};
static const int NPROF = sizeof PROFS / sizeof PROFS[0];
static int anSub = 0; static bool anRenaultAlive = false, anEcuTried = false; static String anEcu = "";
static const int NINIT = 14;
static int anTry = 0, anBad = 0; static String anProf; static bool anOk0100 = false; static char anFixed = 0;
static uint8_t anSup[12];
/* mode Renault (KWP2000 constructeur) */
static bool anRen = false; static int anRefus = 0, anRst = 0, anRscan = 0;
struct Lid { uint8_t id; String d, prev; uint32_t chg[24]; uint32_t t; };
static Lid LIDS[16]; static int NL = 0, anLid = 0;
static const uint8_t RSCAN[] = {0x80, 0x81, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11, 0x12,
  0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x30, 0x31, 0x32, 0x40, 0x41, 0x42,
  0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xB0, 0xB1, 0xB2, 0xC0, 0xC1, 0xD0, 0xD1, 0xE0, 0xE1, 0xF0};
static const char *const RINIT[] = {"ATSP5", "ATIB10", "ATSH817AF1", "ATST32", "ATSW00", "ATFI", "10C0", "2180", "0100"};
static const int NRINIT = sizeof RINIT / sizeof RINIT[0];
static String anRdtc = "17FF00"; static bool anBack = false;
static bool supported(int pid) { if (pid == 0) return true; int i = pid - 1; return i < 96 && (anSup[i / 8] & (0x80 >> (i % 8))); }
static bool supKnown() { for (int i = 0; i < 12; i++) if (anSup[i]) return true; return false; }

void anReset() { anSt = 0; anPid = 0; anBuf = ""; anT = 0; anTry = 0; anSub = 0; anRenaultAlive = false; anEcuTried = false; anEcu = ""; anRen = false; anRefus = 0; anRst = 0; anRscan = 0; NL = 0; anLid = 0; anBad = 0; anFixed = 0; memset(anSup, 0, sizeof anSup); anMsg = "initialisation de l'adaptateur"; anWantDtc = true; for (auto &p : PIDS) { p.ok = false; p.absent = false; p.fails = 0; } }
static void anSend(const String &c, uint32_t tmo) { elm.print(c + "\r"); anBuf = ""; anT = millis(); anTmo = tmo; anLast = c; }
static String hexOnly(const String &r) { String o; for (char c : r) if (isxdigit(c)) o += (char)toupper(c); return o; }
static int hb(const String &h, int i) { return (int)strtol(h.substring(i, i + 2).c_str(), nullptr, 16); }
/* données utiles d'une réponse (en-têtes affichés par ATH1) : K-line « fmt cible source [long] données… somme »,
   CAN « 7E8 long données… » ; les lignes sont mises bout à bout */
static String anData(const String &r, String *from = nullptr) {
  String out; int st = 0;
  for (int i = 0; i <= (int)r.length(); i++) {
    if (i < (int)r.length() && r[i] != '\r' && r[i] != '\n') continue;
    String ln = r.substring(st, i); st = i + 1; ln.trim(); if (!ln.length()) continue;
    String h = hexOnly(ln); if (h.length() < 4 || ln.indexOf("SEARCHING") >= 0) continue;
    if (anIsCan) { int c = ln.indexOf(':'); if (c >= 0) { out += hexOnly(ln.substring(c + 1)); continue; }
      if (h.length() > 5) { if (from) *from = h.substring(0, 3); out += h.substring(5); } continue; }
    int f = hb(h, 0);
    if ((f & 0xC0) == 0x80 || (f & 0xC0) == 0xC0) {        // KWP : en-tête avec adresses
      int n = f & 0x3F, k = 6; if (!n && (int)h.length() >= 8) { n = hb(h, 6); k = 8; }
      if (from) *from = h.substring(4, 6);
      if ((int)h.length() >= k + 2 * n) { out += h.substring(k, k + 2 * n); continue; } }
    else if ((f == 0x48 || f == 0x68) && h.length() >= 8) { if (from) *from = h.substring(4, 6); out += h.substring(6, h.length() - 2); continue; }
    out += h;
  }
  return out;
}
static String dtcName(int a, int b) {
  static const char L[] = "PCBU"; char t[8];
  snprintf(t, sizeof t, "%c%d%X%02X", L[a >> 6], (a >> 4) & 3, a & 15, b); return String(t);
}
static void anDecode(const String &cmd, const String &resp) {
  anRaw[anRawN % NRAW] = cmd + " -> " + rawClean(resp); anRawN++;
  String r = resp; r.replace("SEARCHING...", ""); r.trim();
  if (cmd == "0100" || cmd == "0120" || cmd == "0140") {
    String h = anData(r), want = "41" + cmd.substring(2); int i = h.indexOf(want), base = cmd == "0100" ? 0 : cmd == "0120" ? 4 : 8;
    if (i >= 0 && (int)h.length() >= i + 12) { for (int k = 0; k < 4; k++) anSup[base + k] |= (uint8_t)hb(h, i + 4 + 2 * k); if (cmd == "0100") anOk0100 = true; }
    else if (cmd == "0100") anOk0100 = false;
    if (cmd == "0100" && anData(r).indexOf("7F01") == 0) anRefus++;
    return; }
  if (cmd == "ATDPN") { String p = r; p.replace("A", ""); p.trim(); anIsCan = p.length() && p[0] >= '6' && p[0] <= '9';
    static const char *const PN[] = {"auto", "SAE J1850 PWM", "SAE J1850 VPW", "ISO 9141-2", "ISO 14230-4 KWP (5 baud)", "ISO 14230-4 KWP (rapide)",
      "ISO 15765-4 CAN 11 bits 500k", "ISO 15765-4 CAN 29 bits 500k", "ISO 15765-4 CAN 11 bits 250k", "ISO 15765-4 CAN 29 bits 250k", "SAE J1939 CAN"};
    if (p.length() && isxdigit(p[0])) anFixed = p[0];
    int n = p.length() ? (p[0] >= 'A' ? p[0] - 'A' + 10 : p[0] - '0') : -1; anProto = (n >= 0 && n <= 10) ? PN[n] : r; etat("ANALYSE protocole du vehicule : " + anProto); return; }
  if (cmd == "ATRV") { anVolt = r; return; }
  if (cmd == "10C0" || cmd == "3E") { String h = anData(r); if (h.indexOf("50") == 0 || h.indexOf("7E") == 0) { anRenaultAlive = true; etat("ANALYSE le calculateur repond au diagnostic constructeur (" + cmd + ")"); } return; }
  if (cmd == "2180") { String h = anData(r), a; int i = h.indexOf("6180");
    if (i >= 0) for (int k = i + 4; k + 1 < (int)h.length() && k < i + 4 + 2 * 26; k += 2) { a += h.substring(k, k + 2); a += ' '; }
    a.trim(); if (a.length()) { anEcu = a; etat("ANALYSE identification du calculateur : " + a); } return; }
  if (cmd == "0902") {                                        // VIN : CAN (lignes « N: ») ou K-line (lignes « 49 02 nn … »)
    String v, all; bool can = r.indexOf(':') >= 0; int st = 0;
    for (int i = 0; i <= (int)r.length(); i++) {
      if (i < (int)r.length() && r[i] != '\r' && r[i] != '\n') continue;
      String ln = r.substring(st, i); st = i + 1; ln.trim();
      int c = ln.indexOf(':');
      if (can) { if (c >= 0) all += hexOnly(ln.substring(c + 1)); continue; }
      String h = anData(ln); if (h.indexOf("4902") == 0 && h.length() > 6) all += h.substring(6);
    }
    if (can) { int i = all.indexOf("4902"); all = i >= 0 ? all.substring(i + 6) : String(""); }
    for (int k = 0; k + 1 < (int)all.length(); k += 2) { int ch = hb(all, k); if ((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z')) v += (char)ch; }
    anVin = v.length() >= 11 ? v.substring(v.length() > 17 ? v.length() - 17 : 0) : (r.indexOf("NO DATA") >= 0 ? "non fourni" : "?"); return; }
  if (cmd == "03") {
    String h = anData(r); String list; int found = 0;
    if (r.indexOf("NO DATA") >= 0) { anDtc = "aucun"; return; }
    int i = 0;
    while ((i = h.indexOf("43", i)) >= 0) {
      int j = i + 2; if (anIsCan) j += 2;                     // CAN : un octet = nombre de codes
      for (int k = 0; k < (anIsCan ? 16 : 3) && j + 3 < (int)h.length(); k++, j += 4) {
        int a = hb(h, j), b = hb(h, j + 2); if (!a && !b) continue;
        String n = dtcName(a, b); if (list.indexOf(n) < 0) { list += (found ? ", " : "") + n; found++; }
      }
      i = j;
    }
    String nd = found ? list : String("aucun"); if (!(nd == anDtc)) etat("ANALYSE codes defaut : " + nd); anDtc = nd; return; }
  if (cmd == "04") { anDtc = "effaces"; etat("ANALYSE codes defaut effaces"); anWantDtc = true; return; }
  if (cmd.length() == 4 && cmd.startsWith("21")) {           // bloc de mesures Renault
    String h = anData(r); int id = hb(cmd, 2); char w[5]; snprintf(w, sizeof w, "61%02X", id);
    int i = h.indexOf(w); if (i < 0) { if (anRst >= 100) anBad++; return; }
    String d = h.substring(i + 4); anBad = 0;
    Lid *L = nullptr; for (int q = 0; q < NL; q++) if (LIDS[q].id == id) L = &LIDS[q];
    if (!L && NL < 16) { L = &LIDS[NL++]; L->id = id; L->d = ""; memset(L->chg, 0, sizeof L->chg); }
    if (!L) return;
    for (int b = 0; b < 24 && 2 * b + 1 < (int)d.length(); b++) if (2 * b + 1 < (int)L->d.length() && d.substring(2 * b, 2 * b + 2) != L->d.substring(2 * b, 2 * b + 2)) L->chg[b] = millis();
    L->d = d; L->t = millis();
    { auto B = [&](int k) { return 2 * k + 1 < (int)d.length() ? hb(d, 2 * k) : -1; };
      auto setP = [](const char *c, float v) { for (auto &p : PIDS) if (!strcmp(p.cmd, c)) { p.v = v; p.t = millis(); p.ok = true; p.absent = false; p.fails = 0; } };
      if (id == 0xA2 && B(15) >= 0) {                         // Symbol 2011 : régime, eau, air, tension
        setP("010C", B(7) * 256 + B(8)); setP("0105", B(13) * 0.625f - 40); setP("010F", B(14) * 0.625f - 40); setP("0142", 8 + B(15) / 32.0f); }
      if (id == 0xA0 && B(13) >= 0) setP("010B", (B(12) * 256 + B(13)) / 160.0f);   // kPa (mbar / 10)
    }
    if (id == 0x81) { String v; for (int k = 0; k + 1 < (int)d.length() && v.length() < 17; k += 2) { int ch = hb(d, k); if ((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z')) v += (char)ch; else break; }
      if (v.length() == 17 && !(v == anVin)) { anVin = v; etat("ANALYSE VIN : " + v); } }
    return; }
  if (cmd == "17FF00" || cmd == "1800FF00" || cmd == "1803FF00") {   // défauts Renault
    String h = anData(r); String want = cmd.substring(0, 1) == "1" && cmd[1] == '7' ? "57" : "58"; int i = h.indexOf(want);
    if (i < 0) { if (cmd == "17FF00") anRdtc = "1800FF00"; else anDtc = "? (" + rawClean(r) + ")"; anWantDtc = cmd == "17FF00"; return; }
    int n = hb(h, i + 2), j = i + 4, found = 0; String list;
    for (int k = 0; k < n && j + 5 < (int)h.length(); k++, j += 6) { int a = hb(h, j), b = hb(h, j + 2), stt = hb(h, j + 4);
      String nm = dtcName(a, b) + ((stt & 0x60) ? "" : " (memorise)"); list += (found ? ", " : "") + nm; found++; }
    String nd = found ? list : String("aucun"); if (!(nd == anDtc)) etat("ANALYSE codes defaut Renault : " + nd); anDtc = nd; return; }
  if (cmd == "14FF00") { String h = anData(r); anDtc = h.indexOf("54") == 0 ? "effaces" : "effacement refuse (" + rawClean(r) + ")"; anWantDtc = true; return; }
  for (auto &p : PIDS) if (cmd == p.cmd) {
    String h = anData(r), want = "4" + cmd.substring(1); int i = h.indexOf(want);
    if (h.indexOf("7F01") == 0) { anRefus++; p.fails++; p.absent = p.fails >= 3; p.ok = false; return; }
    if (r.indexOf("UNABLE") >= 0 || r.indexOf("BUS INIT") >= 0 || r.indexOf("ERROR") >= 0 || r.indexOf("STOPPED") >= 0) { anBad++; return; }
    if (i < 0 || (int)h.length() < i + 4 + 2 * p.nb) { p.fails++; p.absent = r.indexOf("NO DATA") >= 0 || p.absent || p.fails >= 3; p.ok = false; return; }
    int a = hb(h, i + 4), b = p.nb > 1 ? hb(h, i + 6) : 0; float v = 0;
    switch (strtol(cmd.substring(2).c_str(), nullptr, 16)) {
      case 0x0C: v = (a * 256 + b) / 4.0f; break;           case 0x0D: v = a; break;
      case 0x05: case 0x0F: case 0x5C: v = a - 40; break;    case 0x04: case 0x11: case 0x2F: v = a * 100.0f / 255; break;
      case 0x10: v = (a * 256 + b) / 100.0f; break;          case 0x0B: v = a; break;
      case 0x06: case 0x07: v = (a - 128) * 100.0f / 128; break; case 0x0E: v = a / 2.0f - 64; break;
      case 0x42: v = (a * 256 + b) / 1000.0f; break;         default: v = a * 256 + b; break;
    }
    p.v = v; p.t = millis(); p.ok = true; p.absent = false; p.fails = 0; anBad = 0; return; }
}
void anPoll(uint32_t now) {
  if (!elm.connected()) return;
  while (elm.available()) { char c = (char)elm.read(); if (c == '>') { anDecode(anLast, anBuf); anT = 0; anBuf = ""; break; } if (c != '\0') anBuf += c; if (anBuf.length() > 600) anBuf.remove(0, 300); }
  if (anT && now - anT < anTmo) return;                     // réponse attendue
  if (anT) { anMsg = "pas de reponse a " + anLast; anRaw[anRawN % NRAW] = anLast + " -> (rien en " + String(anTmo / 1000) + " s) " + rawClean(anBuf); anRawN++;
    for (auto &p : PIDS) if (anLast == p.cmd && ++p.fails >= 3) p.absent = true;
    { bool setupCmd = false; for (auto c : SETUP) if (anLast == c) setupCmd = true;
      if (anSt < NINIT && setupCmd && anSub == 0) anSt = 0; }   // réglage de base sans réponse : on recommence ; sinon on continue
    anT = 0; }
  static uint32_t tNext; if (now < tNext) return; tNext = now + 120;   // un peu d'air entre deux demandes (K-line)
  if (anSt < NINIT) {
    int st = anSt++;
    if (st < 6) { anMsg = String("initialisation : ") + SETUP[st]; anSend(SETUP[st], st == 0 ? 3000 : 2500); return; }
    if (st == 6) {                                             // commandes du profil, une par une
      String all = String(anTry ? "ATD|ATE0|ATL0|ATS0|ATH1|ATAT1|" : "") + PROFS[anTry].cmds;
      int k = 0, from = 0; String c;
      for (int i = 0; i <= (int)all.length(); i++) if (i == (int)all.length() || all[i] == '|') { if (k == anSub) { c = all.substring(from, i); break; } k++; from = i + 1; }
      if (!c.length()) { anSub = 0; anSt = 7; anOk0100 = false; tNext = 0; return; }
      anSub++; anSt = 6; anProf = PROFS[anTry].nom; anMsg = "essai : " + anProf + " (" + c + ")";
      anSend(c, (c == "ATFI" || c == "10C0" || c == "ATZ") ? 6000 : 2500); return;
    }
    if (st == 7) { anSend("0100", anTry == 0 ? 15000 : 8000); return; }
    if (st == 8) {                                             // le calculateur a-t-il répondu ?
      if (!anOk0100) {
        if (anRefus) { anSt = NINIT; anRefus = 4; return; }    // le calculateur a répondu « 7F 01 » : mode Renault
        if (anRenaultAlive && !anEcuTried) { anEcuTried = true; anSt = 8; anSend("2180", 5000); return; }   // au moins l'identification
        anTry++; anSub = 0;
        if (anTry >= NPROF) { anTry = 0; anMsg = "le calculateur ne repond a aucun protocole OBD (contact mis ? prise OBD ?)"; tNext = now + 5000; }
        anSt = 6; return;
      }
      anSend("ATDPN", 2500); return;
    }
    if (st == 9) { if (anTry == 0 && anFixed) { char c[8]; snprintf(c, sizeof c, "ATSP%c", anFixed); anSend(c, 2500); return; } anSt++; st++; }
    if (st == 10) { if (supported(0x20)) { anSend("0120", 4000); return; } anSt++; st++; }
    if (st == 11) { if (supported(0x40)) { anSend("0140", 4000); return; } anSt++; st++; }
    if (st == 12) { anSend("ATRV", 2500); return; }
    if (st == 13) { anSend("0902", 6000); anMsg = "lecture du vehicule"; return; }
    return;
  }
  bool anyOk = false; for (auto &p : PIDS) if (p.ok) anyOk = true;
  if (!anRen && anRefus >= 4 && !anyOk) {                    // « 7F 01 » : le calculateur refuse l'OBD standard
    for (auto &p : PIDS) { p.absent = false; p.fails = 0; }
    anRen = true; anRst = 0; anRefus = 0; anProf = "Renault constructeur (calculateur 7A)";
    anMsg = "OBD standard refuse : passage en diagnostic Renault"; etat("ANALYSE " + anMsg); return; }
  if (anRen) {
    if (anBad >= 6) { anBad = 0; anRst = 0; anMsg = "le calculateur ne repond plus : nouvelle connexion"; etat("ANALYSE " + anMsg); return; }
    if (anRst < NRINIT) {                                       // ouverture de la session Renault
      const char *c = RINIT[anRst++];
      if (!strcmp(c, "2180") && anEcu.length()) return;
      if (!strcmp(c, "0100") && anBack) return;                 // un dernier essai d'OBD standard dans la session (une fois)
      anMsg = String("diagnostic Renault : ") + c; anOk0100 = false; anSend(c, (!strcmp(c, "ATFI") || !strcmp(c, "10C0")) ? 6000 : 2500); return; }
    if (anRst == NRINIT) { anRst = NL ? 100 : 50;
      if (anOk0100 && !anBack) { anBack = true; anRen = false; anRefus = 0; anSt = 8; anMsg = "OBD standard accepte dans la session Renault"; etat("ANALYSE " + anMsg); return; } }
    if (anRst >= 50 && anRst < 100) {                           // recherche des blocs de mesures 21xx
      int k = anRst - 50; if (k >= (int)sizeof RSCAN) { anRst = 100; anMsg = String(NL) + " bloc(s) de mesures Renault trouves"; etat("ANALYSE " + anMsg); if (!NL) anRst = 0; return; }
      anRst++; char c[6]; snprintf(c, sizeof c, "21%02X", RSCAN[k]); anMsg = String("recherche des mesures Renault ") + c + " (" + (k + 1) + "/" + (int)sizeof RSCAN + ")";
      anSend(c, 1500); return; }
    if (anClear) { anClear = false; anSend("14FF00", 5000); return; }
    if (anWantDtc) { anWantDtc = false; anSend(anRdtc, 5000); return; }
    if (!NL) return;
    anLid = (anLid + 1) % NL; if (anLid == 0 && ++anCycles % 40 == 0) anWantDtc = true;
    char c[6]; snprintf(c, sizeof c, "21%02X", LIDS[anLid].id); anSend(c, 2000); anMsg = "lecture Renault en cours"; return;
  }
  if (anBad >= 6) { anBad = 0; anSt = 6; anSub = 0; anMsg = "le calculateur ne repond plus : nouvelle connexion"; etat("ANALYSE " + anMsg); return; }
  if (anClear) { anClear = false; anSend("04", 5000); return; }
  if (anWantDtc) { anWantDtc = false; anSend("03", 5000); return; }
  for (int k = 0; k < NP; k++) {                            // PID suivant (ceux que le véhicule n'a pas : 1 tour sur 20)
    anPid = (anPid + 1) % NP; if (anPid == 0) { anCycles++; if (anCycles % 30 == 0) anWantDtc = true; }
    int pid = (int)strtol(PIDS[anPid].cmd + 2, nullptr, 16);
    if (supKnown() && !supported(pid)) { PIDS[anPid].absent = true; continue; }   // le calculateur ne l'a pas
    if (!PIDS[anPid].absent || anCycles % 20 == 0) break;
  }
  anSend(PIDS[anPid].cmd, 2000);
  anMsg = "lecture en cours";
}
static void warnAdd(String &j, bool &first, const String &w) { j += (first ? "\"" : ",\"") + w + "\""; first = false; }
String anJson() {
  String j = "{\"etat\":\"" + jsonEsc(anMsg) + "\",\"wifi\":\"" + (WiFi.status() == WL_CONNECTED ? jsonEsc(WiFi.SSID()) : String("")) + "\",\"tcp\":" + (elm.connected() ? "1" : "0") +
             ",\"proto\":\"" + jsonEsc(anProto + (anProf.length() ? " / " + anProf : String(""))) + "\",\"ecu\":\"" + jsonEsc(anEcu) + "\",\"vin\":\"" + jsonEsc(anVin) + "\",\"volt\":\"" + jsonEsc(anVolt) + "\",\"dtc\":\"" + jsonEsc(anDtc) + "\",\"p\":[";
  bool f = true;
  for (auto &p : PIDS) { if (!p.ok && !p.absent) continue;
    char v[16]; if (p.ok) snprintf(v, sizeof v, p.v == (int)p.v ? "%.0f" : "%.1f", p.v); else strcpy(v, "-");
    j += String(f ? "" : ",") + "[\"" + p.nom + "\",\"" + v + "\",\"" + p.unite + "\"," + (p.ok ? (millis() - p.t < 10000 ? "1" : "2") : "0") + "]"; f = false; }
  j += "],\"w\":[";
  bool fw = true; auto P = [](const char *c) -> Pid * { for (auto &p : PIDS) if (!strcmp(p.cmd, c) && p.ok) return &p; return nullptr; };
  Pid *rpm = P("010C"), *eau = P("0105"), *st = P("0106"), *lt = P("0107"), *u = P("0142"), *huile = P("015C");
  float volt = anVolt.toFloat();
  if (anDtc.length() && anDtc != "aucun" && anDtc != "effaces" && anDtc[0] != '?') warnAdd(j, fw, "Codes defaut enregistres : " + anDtc);
  if (eau && eau->v >= 105) warnAdd(j, fw, "Eau moteur tres chaude (" + String((int)eau->v) + " C)");
  if (eau && rpm && rpm->v > 500 && eau->v < 70 && millis() > 900000) warnAdd(j, fw, "Moteur qui ne chauffe pas (thermostat ?)");
  if (huile && huile->v >= 130) warnAdd(j, fw, "Huile tres chaude");
  float uv = u ? u->v : volt;
  if (uv > 1 && rpm && rpm->v > 500 && uv < 13.2) warnAdd(j, fw, "Tension faible moteur tournant (" + String(uv, 1) + " V) : alternateur ?");
  if (uv > 1 && (!rpm || rpm->v < 300) && uv < 12.2) warnAdd(j, fw, "Batterie faible moteur arrete (" + String(uv, 1) + " V)");
  if (uv > 14.9) warnAdd(j, fw, "Tension trop haute (" + String(uv, 1) + " V) : regulateur ?");
  if (st && lt && fabsf(st->v + lt->v) > 15) warnAdd(j, fw, String("Melange ") + (st->v + lt->v > 0 ? "pauvre" : "riche") + " (correcteurs " + String(st->v + lt->v, 0) + " %) : prise d'air, injecteurs, sonde ?");
  if (rpm && rpm->v > 300 && rpm->v < 550) warnAdd(j, fw, "Ralenti bas / instable (" + String((int)rpm->v) + " tr/min)");
  j += "],\"ren\":[";
  for (int q = 0; q < NL; q++) { String m; for (int b = 0; b < 24; b++) m += (LIDS[q].chg[b] && millis() - LIDS[q].chg[b] < 5000) ? '1' : '0';
    char id[4]; snprintf(id, sizeof id, "%02X", LIDS[q].id);
    j += String(q ? "," : "") + "[\"21" + id + "\",\"" + LIDS[q].d + "\",\"" + m + "\"]"; }
  j += String("],\"rmode\":") + (anRen ? "1" : "0") + ",\"raw\":[";
  for (uint32_t i = anRawN > NRAW ? anRawN - NRAW : 0, f2 = 1; i < anRawN; i++, f2 = 0) j += String(f2 ? "" : ",") + "\"" + jsonEsc(anRaw[i % NRAW]) + "\"";
  j += "]}";
  return j;
}

// ---------------------------------------------------------------- page du téléphone
static const char PAGE[] PROGMEM = R"HTML(<!DOCTYPE html><html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>STM32 Studio</title>
<style>body{margin:0;font-family:system-ui,sans-serif;background:#12151b;color:#e0e0e0}h1{font-size:18px;margin:10px 12px}
.g{display:grid;grid-template-columns:repeat(3,1fr);gap:8px;padding:0 10px 8px}button{padding:12px 4px;border:0;border-radius:10px;background:#263238;color:#fff;font-size:15px}
.a{background:#1565c0}.r{background:#b71c1c}.e{background:#00695c}h2{font-size:13px;color:#9aa0ae;margin:10px 12px 6px;text-transform:uppercase}
#log{background:#000;margin:8px 10px;padding:8px;height:38vh;overflow:auto;font:12px monospace;border-radius:8px;white-space:pre-wrap}
.w{color:#ffb74d}.x{color:#ef5350}.i{color:#9ccc65}form{display:flex;gap:6px;margin:0 10px 12px}input{flex:1;padding:10px;border-radius:8px;border:1px solid #455a64;background:#1e222b;color:#fff}</style></head><body>
<h1>STM32 Studio <span id="st" style="font-size:12px;color:#9aa0ae"></span></h1>
<h2>Analyse du vehicule</h2>
<div id="an" style="margin:0 10px;background:#1b1f27;border-radius:10px;padding:10px;font-size:14px">...</div>
<div class="g" style="margin-top:8px"><button class="e" onclick="e('MODE ANALYSE')">Analyser</button><button onclick="e('DTC')">Lire defauts</button><button class="r" onclick="if(confirm('Effacer les codes defaut du calculateur ? (moteur arrete, contact mis)'))e('CLEAR')">Effacer defauts</button></div>
<h2>Applications de la carte</h2><div class="g">
<button class="a" onclick="b('@LOAD 1:/apps/menu.stp')">Menu</button><button class="a" onclick="b('@LOAD 1:/apps/voiture.stp')">Voiture</button><button class="a" onclick="b('@LOAD 1:/apps/mp3.stp')">MP3</button>
<button class="a" onclick="b('@LOAD 1:/apps/radio.stp')">Radio</button><button class="a" onclick="b('@LOAD 1:/apps/chrono.stp')">0-100</button><button class="a" onclick="b('@LOAD 1:/apps/conso.stp')">Conso</button>
<button class="a" onclick="b('@LOAD 1:/apps/horloge.stp')">Horloge</button><button class="a" onclick="b('@LOAD 1:/apps/esp32.stp')">ESP32</button><button class="r" onclick="b('@STOP')">Stop son</button></div>
<h2>Son</h2><div class="g"><button onclick="b('@VOL 30')">Vol 30</button><button onclick="b('@VOL 60')">Vol 60</button><button onclick="b('@VOL 90')">Vol 90</button></div>
<h2>Mode de l'ESP32</h2><div class="g">
<button class="e" onclick="e('MODE OBDWIFI')">OBD WiFi</button><button class="e" onclick="e('MODE OBDBT')">OBD BT</button><button class="e" onclick="e('MODE OBDBLE')">OBD BLE</button>
<button onclick="e('SCAN WIFI')">Scan WiFi</button><button onclick="e('SCAN BT')">Scan BT</button><button onclick="e('STATUS')">Etat</button></div>
<div id="log"></div>
<form onsubmit="b(c.value);c.value='';return false"><input id="c" placeholder="Commande (ex. @LOAD 1:/apps/demo.stp)"><button class="a">Envoyer</button></form>
<script>let n=0;const L=document.getElementById('log');
let REN=[],SNAP={};function fig(){SNAP={};for(const x of REN)SNAP[x[0]]=x[1]}
function cop(){const t=REN.map(x=>x[0]+' '+x[1].match(/../g).join(' ')).join('\n');const a=document.createElement('textarea');a.value=t;document.body.appendChild(a);a.select();let ok=false;try{ok=document.execCommand('copy')}catch(e){}document.body.removeChild(a);if(!ok&&navigator.clipboard)navigator.clipboard.writeText(t);setTimeout(()=>{const m=document.getElementById('cpm');if(m)m.textContent='copie : colle-le dans la discussion'},50)}
function b(x){fetch('/cmd?c='+encodeURIComponent(x))}function e(x){fetch('/esp?c='+encodeURIComponent(x))}
async function a(){try{const r=await fetch('/obd');const j=await r.json();let h='<b>'+j.etat+'</b><br><span style="color:#9aa0ae">WiFi OBD : '+(j.wifi||'non connecte')+(j.tcp?' / adaptateur OK':'')+'<br>Protocole : '+j.proto+'<br>VIN : '+(j.vin||'?')+' &nbsp; Batterie (ATRV) : '+(j.volt||'?')+'<br>Codes defaut : '+(j.dtc||'?')+(j.ecu?'<br>Calculateur : '+j.ecu:'')+'</span>';
if(j.w.length)h+='<div style="margin-top:8px">'+j.w.map(x=>'<div style="color:#ffb74d">&#9888; '+x+'</div>').join('')+'</div>';else if(j.tcp&&j.p.some(p=>p[3]==1))h+='<div style="color:#9ccc65;margin-top:8px">&#10004; Rien d\'anormal dans les valeurs lues</div>';
h+='<table style="width:100%;margin-top:8px;border-collapse:collapse">'+j.p.map(p=>'<tr style="border-top:1px solid #2c3340"><td>'+p[0]+'</td><td style="text-align:right;font-weight:600;color:'+(p[3]==1?'#fff':'#777')+'">'+p[1]+'</td><td style="color:#9aa0ae;padding-left:6px">'+p[2]+'</td></tr>').join('')+'</table>';
if(j.rmode){REN=j.ren||[];h+='<div style="margin-top:8px;color:#ffb74d">Diagnostic Renault : le calculateur refuse l\'OBD standard. Blocs de mesures en hexadecimal : <span style="color:#ff9800">orange</span> = change en ce moment, <u style="color:#4dd0e1">bleu souligne</u> = different de la photo (bouton Figer).</div>';
h+='<div style="font:13px monospace;margin-top:4px;overflow-wrap:anywhere">'+REN.map(x=>{const sn=SNAP[x[0]];let s='<div style="margin-top:6px"><b style="color:#fff">'+x[0]+'</b>';for(let i=0;i+1<x[1].length&&i<96;i+=2){if(i%16==0)s+='<br><span style="color:#556">'+('0'+(i/2)).slice(-2)+':</span> ';const by=x[1].substr(i,2),d=sn&&sn.substr(i,2)!=by;s+='<span style="color:'+(x[2][i/2]=='1'?'#ff9800':d?'#4dd0e1':'#cfd8dc')+(d?';text-decoration:underline':'')+'">'+by+'</span> '}return s+'</div>'}).join('')+'</div>';
h+='<div style="display:flex;gap:8px;margin-top:8px"><button onclick="fig()">Figer ('+(Object.keys(SNAP).length?'photo prise':'aucune photo')+')</button><button onclick="cop()">Copier les mesures</button></div><div id="cpm" style="color:#81c784"></div>';}
const dO=document.getElementById('dx');h+='<details id="dx"'+(dO&&dO.open?' open':'')+' style="margin-top:8px;color:#9aa0ae"><summary>Echanges avec l\'adaptateur</summary><div style="font:11px monospace;white-space:pre-wrap">'+(j.raw||[]).join('\n')+'</div></details>';
document.getElementById('an').innerHTML=h}catch(x){}setTimeout(a,1000)}a();
async function p(){try{const r=await fetch('/log?n='+n);const j=await r.json();n=j.n;document.getElementById('st').textContent=j.m;
for(const l of j.l){const d=document.createElement('div');d.textContent=l;d.className=l.startsWith('@W')?'w':l.startsWith('@ERR')?'x':l.startsWith('@OK')?'i':'';L.appendChild(d)}
while(L.childNodes.length>300)L.removeChild(L.firstChild);if(j.l.length)L.scrollTop=L.scrollHeight}catch(x){}setTimeout(p,600)}p()</script></body></html>)HTML";

static void seen() { tWeb = millis(); }
static String jsonEsc(const String &s) { String o; for (char ch : s) { if (ch == '"' || ch == '\\') o += '\\'; if ((uint8_t)ch >= 32) o += ch; } return o; }
void webSetup() {
  web.on("/", []() { seen(); web.send_P(200, "text/html; charset=utf-8", PAGE); });
  web.on("/cmd", []() { seen(); String c = web.arg("c"); c.replace("\n", " "); c.replace("\r", " "); String l = "#CMD " + c + "\r\n"; Serial.write((const uint8_t *)l.c_str(), l.length()); web.send(200, "text/plain", "ok"); });
  web.on("/esp", []() { seen(); xSemaphoreTake(mtx, portMAX_DELAY); webCmd = web.arg("c"); xSemaphoreGive(mtx); web.send(200, "text/plain", "ok"); });
  web.on("/obd", []() { seen(); xSemaphoreTake(mtx, portMAX_DELAY); String j = anJson(); xSemaphoreGive(mtx); web.send(200, "application/json", j); });
  web.on("/log", []() {
    seen();
    xSemaphoreTake(mtx, portMAX_DELAY);
    uint32_t from = web.arg("n").toInt();
    if (from > logN || logN - from > 80) from = logN > 80 ? logN - 80 : 0;
    String j = "{\"n\":" + String(logN) + ",\"m\":\"" + String(MNAME[mode]) + "\",\"l\":[";
    for (uint32_t i = from; i < logN; i++) { if (i > from) j += ","; j += "\"" + jsonEsc(logs[i % 80]) + "\""; }
    j += "]}";
    xSemaphoreGive(mtx);
    web.send(200, "application/json", j);
  });
  web.begin();
  xTaskCreatePinnedToCore([](void *) { for (;;) { web.handleClient(); vTaskDelay(2); } }, "page", 8192, nullptr, 1, nullptr, 0);
}

static void toObd(const uint8_t *b, size_t n) {
  if (mode == M_OBDWIFI && elm.connected()) elm.write(b, n);
  else if (mode == M_OBDBT && bt.connected()) bt.write(b, n);
  else if (mode == M_OBDBLE && bleLinked && bleTx) bleTx->writeValue((uint8_t *)b, n, bleTx->canWriteNoResponse() ? false : true);
}

void loop() {
  uint32_t now = millis();

  // 1) octets de la carte : commandes '~' en début de ligne, le reste va à l'ELM327
  uint8_t out[128]; size_t no = 0;
  while (Serial.available()) {
    char ch = (char)Serial.read();
    if (inCmd) {
      if (ch == '\n' || ch == '\r') { inCmd = false; atLineStart = true; handleCmd(line); line = ""; }
      else if (line.length() < 120) line += ch;
      continue;
    }
    if (atLineStart && ch == '~') { inCmd = true; line = ""; continue; }
    atLineStart = (ch == '\n' || ch == '\r');
    out[no++] = (uint8_t)ch;
    if (no == sizeof out) { toObd(out, no); no = 0; }
  }
  if (no) toObd(out, no);

  // 2) liaison selon le mode
  if (mode == M_OBDWIFI || mode == M_NET || mode == M_ANALYSE) {
    if (WiFi.status() != WL_CONNECTED) {
      if (wifiSaid) { etat("WIFI perdu"); wifiSaid = false; elm.stop(); }
      if (tTry == 0 || now - tTry > (phone ? 60000u : 15000u)) {   /* téléphone connecté : recherches plus rares */
        tTry = now;
        String ss = arg1;
        if ((mode == M_OBDWIFI || mode == M_ANALYSE) && !ss.length()) {               // recherche du WiFi de l'adaptateur
          int n = WiFi.scanNetworks(), best = -1;
          for (int i = 0; i < n; i++) if (obdName(WiFi.SSID(i)) && (best < 0 || WiFi.RSSI(i) > WiFi.RSSI(best))) best = i;
          if (best < 0) { etat("WIFI aucun reseau OBD trouve (" + String(n) + " reseaux, adaptateur branche, contact mis ?)"); return; }
          ss = WiFi.SSID(best);
        }
        etat("WIFI connexion a " + ss);
        WiFi.begin(ss.c_str(), mode == M_NET ? arg2.c_str() : "");
      }
    } else if (!wifiSaid) {
      wifiSaid = true;
      etat("WIFI " + WiFi.SSID() + " " + WiFi.localIP().toString() + "  passerelle " + WiFi.gatewayIP().toString());
      if (mode == M_NET) { etat("NET " + WiFi.localIP().toString()); configTime(0, 0, "pool.ntp.org", "time.google.com"); }
    }
    if (mode == M_NET && wifiSaid && !timeSent) {              // heure Internet pour la carte
      time_t t = time(nullptr);
      if (t > 1700000000) { etat("TIME " + String((uint32_t)t)); timeSent = true; }
    }
    if ((mode == M_OBDWIFI || mode == M_ANALYSE) && wifiSaid && !elm.connected() && now - tTcp > 2000) {
      tTcp = now;
      IPAddress ip = WiFi.gatewayIP();
      if (elm.connect(ip, 35000)) { elm.setNoDelay(true); etat("TCP connecte " + ip.toString() + ":35000"); anReset(); }
      else etat("TCP echec " + ip.toString() + ":35000");
    }
    if (mode == M_OBDWIFI && elm.connected()) { size_t n = 0; while (elm.available() && n < sizeof out) out[n++] = elm.read(); if (n) Serial.write(out, n); }
    if (mode == M_ANALYSE) { xSemaphoreTake(mtx, portMAX_DELAY); anPoll(now); xSemaphoreGive(mtx); }
  }

  if (mode == M_OBDBT && btOn) {
    if (!bt.connected()) {
      if (tTry == 0 || now - tTry > (phone ? 60000u : 15000u)) {   /* téléphone connecté : recherches plus rares */
        tTry = now;
        String target = arg1;
        if (!target.length()) {                                // recherche de l'ELM327
          etat("BT recherche de l'adaptateur...");
          BTScanResults *r = bt.discover(8000);
          int best = -1, rs = -999;
          for (int i = 0; r && i < r->getCount(); i++) {
            BTAdvertisedDevice *d = r->getDevice(i);
            if (d->haveName() && obdName(d->getName().c_str()) && (d->haveRSSI() ? d->getRSSI() : -100) > rs) { best = i; rs = d->haveRSSI() ? d->getRSSI() : -100; }
          }
          if (best < 0) { etat("BT aucun adaptateur OBD trouve (contact mis ? deja appaire a un telephone ?)"); return; }
          BTAdvertisedDevice *d = r->getDevice(best);
          etat("BT connexion a " + String(d->getName().c_str()) + " " + d->getAddress().toString());
          if (bt.connect(d->getAddress())) etat("BT connecte");
          else etat("BT echec (code " + (arg2.length() ? arg2 : String("1234")) + " ?)");
        } else {
          etat("BT connexion a " + target);
          bool ok = target.indexOf(':') > 0 ? bt.connect(BTAddress(target)) : bt.connect(target);
          etat(ok ? "BT connecte" : "BT echec");
        }
      }
    } else { size_t n = 0; while (bt.available() && n < sizeof out) out[n++] = bt.read(); if (n) Serial.write(out, n); }
  }

  if (mode == M_OBDBLE && bleOn) {
    if (!bleLinked || !bleCli || !bleCli->isConnected()) {
      if (bleLinked) { etat("BLE perdu"); bleLinked = false; }
      if (tTry == 0 || now - tTry > (phone ? 60000u : 15000u)) {   /* téléphone connecté : recherches plus rares */ tTry = now; bleConnect(); }
    }
    size_t n = 0; while (bleT != bleH && n < sizeof out) { out[n++] = bleBuf[bleT]; bleT = (bleT + 1) % sizeof bleBuf; }
    if (n) Serial.write(out, n);
  }
  // page du téléphone : présence, commandes pour l'ESP
  if (!phone && tWeb && millis() - tWeb < 3000) { phone = true; etat("PHONE 1"); }
  if (phone && millis() - tWeb > 10000) { phone = false; etat("PHONE 0"); }
  String wc; xSemaphoreTake(mtx, portMAX_DELAY); wc = webCmd; webCmd = ""; xSemaphoreGive(mtx);
  if (wc.length()) handleCmd(wc);
  delay(1);
}
