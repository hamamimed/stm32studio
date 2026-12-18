/*
 * obd_esp8266_pont_v3.ino — pont WiFi <-> série entre un adaptateur OBD ELM327 WiFi et la carte STM32F746
 * (STM32 Studio, firmware 3.4 : bloc « Mesure OBD-II », liaison « ELM327 par ESP8266 »)
 *
 * L'ESP8266 se connecte au WiFi de l'adaptateur (comme le téléphone avec l'appli), ouvre la liaison TCP
 * vers lui (192.168.0.10:35000 en général) et recopie tout dans les deux sens sur son port série.
 * Les messages d'état envoyés à la carte commencent par '#'.
 * La liste des réseaux WiFi trouvés s'affiche dans le Journal de l'écran de la carte, dans l'onglet
 * « Console série » du studio (lignes « @I OBD ESP8266 : … ») et dans le Moniteur série Arduino (115200 bauds).
 *
 * Deux branchements possibles (réglage LIAISON_USB ci-dessous) :
 *
 *  LIAISON_USB 1 (par défaut) — UN SEUL CÂBLE, sans soudure :
 *     prise micro-USB de l'ESP8266  <->  câble OTG  <->  prise USB OTG CN13 de la carte F746
 *     La carte alimente l'ESP8266 et lui parle par sa puce USB-série (CH340 ou CP2102).
 *     (Pas de clé USB en même temps : CN13 n'a qu'une prise.)
 *
 *  LIAISON_USB 0 — par fils, le port série est « échangé » sur D7/D8 :
 *     ESP8266 D8 (GPIO15, TX)  ->  carte F746 D0 (PC7, RX)
 *     ESP8266 D7 (GPIO13, RX)  <-  carte F746 D1 (PC6, TX)
 *     ESP8266 GND              --  carte F746 GND
 *     Alimentation : USB de l'ESP8266, ou 5V de la carte F746 -> broche 5V / VIN de l'ESP8266
 *
 * Arduino IDE : carte « LOLIN(WEMOS) D1 R2 & mini » ou « NodeMCU 1.0 (ESP-12E Module) ».
 */
#include <ESP8266WiFi.h>

// ---- réglages ----
#define LIAISON_USB 1              // 1 = câble USB vers CN13 de la carte F746 ; 0 = fils D7/D8 vers D0/D1
const char *WIFI_NOM  = "";        // vide = cherche tout seul un réseau dont le nom contient "OBD", "ELM", "V-LINK" ou "WIFI_OBD"
const char *WIFI_MDP  = "";        // la plupart des adaptateurs n'ont pas de mot de passe
IPAddress   ELM_IP(0, 0, 0, 0);    // 0.0.0.0 = l'adresse de la passerelle du WiFi OBD (192.168.0.10 en général)
const uint16_t ELM_PORT = 35000;

WiFiClient elm;
uint32_t tWifi = 0, tTcp = 0;
bool wifiAnnonce = false;
String reseau;

void etat(const String &m) { Serial.print('#'); Serial.println(m); }

/* même message aussi sur la prise USB de l'ESP8266 (Moniteur série Arduino) : on rebascule le port
 * série sur ses broches d'origine le temps d'écrire, quand aucune liaison avec l'ELM327 n'est en cours */
#if LIAISON_USB
void annonce(const String &m) { etat(m); }     // tout passe déjà par l'USB
#else
void etatUSB(const String &m) {
  Serial.flush(); Serial.swap();
  Serial.println(m);
  Serial.flush(); Serial.swap();
}
void annonce(const String &m) { etat(m); etatUSB(m); }
#endif

bool nomOBD(String n) {
  n.toUpperCase();
  return n.indexOf("OBD") >= 0 || n.indexOf("ELM") >= 0 || n.indexOf("V-LINK") >= 0 || n.indexOf("VLINK") >= 0;
}

void connecterWifi() {
  reseau = WIFI_NOM;
  if (reseau.length() == 0) {                       // recherche automatique : le plus fort des réseaux « OBD »
    int n = WiFi.scanNetworks();
    int meilleur = -1;
    annonce("SCAN " + String(n) + " reseau(x) WiFi :");
    for (int i = 0; i < n; i++) {
      bool obd = nomOBD(WiFi.SSID(i));
      annonce("  " + WiFi.SSID(i) + "  " + String(WiFi.RSSI(i)) + " dBm  canal " + String(WiFi.channel(i)) +
              (WiFi.encryptionType(i) == ENC_TYPE_NONE ? "  ouvert" : "  mot de passe") + (obd ? "  <- OBD" : ""));
      if (obd && (meilleur < 0 || WiFi.RSSI(i) > WiFi.RSSI(meilleur))) meilleur = i;
    }
    if (meilleur < 0) { annonce("WIFI aucun reseau OBD trouve (adaptateur branche, contact mis ?)"); return; }
    reseau = WiFi.SSID(meilleur);
  }
  annonce("WIFI connexion a " + reseau);
  WiFi.begin(reseau.c_str(), WIFI_MDP);
}

void setup() {
  Serial.begin(115200);
#if !LIAISON_USB
  Serial.swap();                                    // RX = GPIO13 (D7), TX = GPIO15 (D8)
#endif
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  delay(200);
  annonce(LIAISON_USB ? "ESP8266 pont OBD v3 (liaison USB)" : "ESP8266 pont OBD v3 (liaison D7/D8)");
}

void loop() {
  uint32_t now = millis();

  // 1) WiFi de l'adaptateur
  if (WiFi.status() != WL_CONNECTED) {
    if (wifiAnnonce) { etat("WIFI perdu"); wifiAnnonce = false; elm.stop(); }
    if (tWifi == 0 || now - tWifi > 15000) { tWifi = now; connecterWifi(); }
    while (Serial.available()) Serial.read();       // rien à transmettre tant qu'on n'est pas connecté
    delay(10);
    return;
  }
  if (!wifiAnnonce) {
    wifiAnnonce = true;
    annonce("WIFI " + WiFi.SSID() + " " + WiFi.localIP().toString() + "  passerelle " + WiFi.gatewayIP().toString());
  }

  // 2) liaison TCP avec l'ELM327
  if (!elm.connected()) {
    if (now - tTcp > 2000) {
      tTcp = now;
      IPAddress ip = (ELM_IP == IPAddress(0, 0, 0, 0)) ? WiFi.gatewayIP() : ELM_IP;
      if (elm.connect(ip, ELM_PORT)) {
        elm.setNoDelay(true);
        annonce("TCP connecte " + ip.toString() + ":" + String(ELM_PORT));
      } else {
        annonce("TCP echec " + ip.toString() + ":" + String(ELM_PORT));
      }
    }
    while (Serial.available()) Serial.read();
    return;
  }

  // 3) pont transparent
  uint8_t b[128];
  size_t n = 0;
  while (Serial.available() && n < sizeof b) b[n++] = Serial.read();
  if (n) elm.write(b, n);
  n = 0;
  while (elm.available() && n < sizeof b) b[n++] = elm.read();
  if (n) Serial.write(b, n);
}
