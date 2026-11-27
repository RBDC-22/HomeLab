/*
 * Telecommande Home Assistant - LILYGO T-Pico 2350
 *
 *   Une page par defaut (Allumer / Eteindre). Avec UNE_PAGE a 0, trois pages au balayage :
 *     1. Allumage    : allumer / eteindre les lampes du salon, etat affiche
 *     2. Luminosite  : curseur de 1 a 100 %
 *     3. Presets     : 5 %, 50 %, 75 %
 *
 *   Le Wi-Fi passe par l'ESP32-C6 (firmware AT, bibliotheque WiFiEspAT), comme la station.
 *
 *   Deux sens, choisis pour ne jamais lire de longue reponse (WiFiEspAT perd les donnees
 *   au-dela de quelques dizaines d'octets avec le firmware de l'ESP32-C6) :
 *     - telecommande -> HA : requete POST sur l'API REST, envoyee sans attendre la reponse,
 *       avec un jeton d'acces longue duree (Profil -> Securite -> Jetons d'acces longue duree) ;
 *     - HA -> telecommande : a chaque changement des lampes, une automatisation de HA appelle
 *       http://<IP de la telecommande>/etat?s=on&b=128 (rest_command). Voir le README.
 *
 *   Le jeton est dans config.h, qui n'est jamais publie (voir .gitignore).
 */

#define VERSION "TC-9"

// ---- Reglages personnels : Wi-Fi, adresse de Home Assistant, jeton, dans config.h ----
// (copie de config.example.h, jamais publiee : le jeton donne acces a Home Assistant)
#include "config.h"
#define HA_AUTOMATISATION "automation.telecommande_etat"  // renvoie l'etat a la demande

// ---- Reglages ----
#define UNE_PAGE         1                       // 1 : seulement la page Allumer/Eteindre ; 0 : les 3 pages au balayage
#define PRESET_1         5                       // pourcentages de la page Presets
#define PRESET_2         50
#define PRESET_3         75
#define DEBUG_HA         1                       // 1 = journal sur le moniteur serie (115200)
#define VEILLE_MS        60000UL                 // ecran eteint apres 1 min sans toucher (0 = jamais)
#define LUM_ECRAN        12                      // retroeclairage de 1 a 16
#define WATCHDOG         1
#define WATCHDOG_MS      8000

#define TOUCH_INVERSER_X 0
#define TOUCH_INVERSER_Y 1
#define DIST_BALAYAGE    60

#include <Wire.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPowersLib.h>
#include <WiFiEspAT.h>
#include "TouchDrvCSTXXX.hpp"

// ---- Brochage T-Pico 2350 (repris de la station) ----
#define BOARD_I2C_SDA    0
#define BOARD_I2C_SCL    1
#define BOARD_WIFI_TX    28
#define BOARD_WIFI_RX    29
#define SerialAT         Serial1
#define XL9535_ADDR      0x24
#define XL_OUT0          0x02
#define XL_CFG0          0x06
#define EXPAND_TFT_RST   0
#define EXPAND_TFT_BL    1
#define EXPAND_TOUCH_RST 2
#define EXPAND_WIFI_EN   3

#define ACTIVER_CHARGE   1
#define TENSION_CIBLE_MV 4200
#define COURANT_CHARGE   320
#define COURANT_PRECHARGE 64
#define LIMITE_USB_MA    1000

#if defined(LOAD_FONT2)
  #define POLICE_TXT 2
#else
  #define POLICE_TXT 1
#endif
#if defined(LOAD_FONT4)
  #define POLICE_VAL 4
#else
  #define POLICE_VAL POLICE_TXT
#endif

#define LARG 480
#define HAUT 222

// ---- Couleurs (RGB565) ----
// teintes du theme sombre
#define C_FOND     0x0882      // fond
#define C_CARTE    0x10E4      // tuile
#define C_ETEINT   0x1946      // bouton au repos
#define C_BORD     0x2167      // traits discrets
#define C_TEXTE    0xEF9E
#define C_GRIS     0x8CD5
#define C_JAUNE    0xF528      // ambre : lampes allumees
#define C_JAUNE_F  0x20A0      // texte sur l'ambre
#define C_JAUNE_G  0x59E1      // texte secondaire sur l'ambre
#define C_ALERTE   0xF44E

TFT_eSPI tft = TFT_eSPI();
TFT_eSprite spr = TFT_eSprite(&tft);
TFT_eSPI *g = &tft;
bool spriteOk = false;

TouchDrvCSTXXX touch;
PowersSY6970 PMU;
WiFiServer serveur(80);         // recoit l'etat envoye par Home Assistant
void demanderEtat();

bool xlOk = false, touchOk = false, pmuOk = false;
bool wifiModule = false, wifiOk = false;
uint8_t xlSortie = 0xFF;
String wifiDiag = "";

// ---- Etat Home Assistant ----
bool haOk = false;              // HA a envoye l'etat / derniere commande partie
String haDiag = "connexion...";
bool haErreur = false;          // vrai seulement si une commande n'a pas pu partir
bool lampesOn = false;
int  pct = 0;                   // luminosite actuelle (0 a 100)
bool etatConnu = false;
unsigned long tDemande = 0;     // derniere demande d'etat a HA
String ipTexte = "-";

// ---- Interface ----
int  page = 0;                  // 0 allumage, 1 luminosite, 2 presets
bool aDessiner = true;
int  curseurPct = 50;           // valeur du curseur pendant qu'on le deplace
bool curseurActif = false;
int  boutonAppuye = -1;         // retour visuel du dernier bouton touche
unsigned long tBouton = 0;
bool ecranAllume = true;
unsigned long tToucher = 0;
int  lumActuelle = 16;

// ======================= Materiel =======================

bool xlEcrire(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(XL9535_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

void xlBroche(uint8_t bit, bool haut) {
  if (haut) xlSortie |= (uint8_t)(1 << bit);
  else      xlSortie &= (uint8_t)~(1 << bit);
  xlEcrire(XL_OUT0, xlSortie);
}

void preparerEcran() {
  xlOk = xlEcrire(XL_OUT0, xlSortie);
  if (!xlOk) return;
  xlEcrire(XL_CFG0, 0xF0);
  xlBroche(EXPAND_TFT_RST, false);
  delay(100);
  xlBroche(EXPAND_TFT_RST, true);
  xlBroche(EXPAND_TFT_BL, false);
  delay(500);
  xlBroche(EXPAND_TFT_BL, true);
}

// Retroeclairage : 16 niveaux, une impulsion BAS/HAUT fait descendre d'un niveau
void setLuminosite(int v) {
  if (!xlOk) return;
  if (v < 0) v = 0;
  if (v > 16) v = 16;
  if (v == 0) {
    if (lumActuelle != 0) { xlBroche(EXPAND_TFT_BL, false); delay(3); lumActuelle = 0; }
    return;
  }
  int niveau = lumActuelle;
  if (niveau == 0) { xlBroche(EXPAND_TFT_BL, true); niveau = 16; delayMicroseconds(30); }
  int n = (16 + (16 - v) - (16 - niveau)) % 16;
  for (int i = 0; i < n; i++) { xlBroche(EXPAND_TFT_BL, false); xlBroche(EXPAND_TFT_BL, true); }
  lumActuelle = v;
}

void fixerEcran(bool allume) {
  if (allume == ecranAllume) return;
  ecranAllume = allume;
  setLuminosite(allume ? LUM_ECRAN : 0);
  if (allume) aDessiner = true;
}

// ======================= Wi-Fi =======================

void preparerWiFi() {
  if (strlen(WIFI_SSID) == 0) { wifiDiag = "Wi-Fi non renseigne"; return; }
  if (xlOk) xlBroche(EXPAND_WIFI_EN, true);
  delay(200);
  SerialAT.setRX(BOARD_WIFI_RX);
  SerialAT.setTX(BOARD_WIFI_TX);
  SerialAT.begin(115200);
  if (!WiFi.init(SerialAT) || WiFi.status() == WL_NO_MODULE) { wifiDiag = "module Wi-Fi muet"; return; }
  wifiModule = true;
  WiFi.disconnect();
  WiFi.setPersistent();
  WiFi.endAP();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long debut = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - debut < 15000) delay(300);
  wifiOk = (WiFi.status() == WL_CONNECTED);
  wifiDiag = wifiOk ? "" : "Wi-Fi non connecte";
  if (wifiOk) ipTexte = WiFi.localIP().toString();
}

void surveillerWiFi() {
  static unsigned long t = 0;
  if (!wifiModule || millis() - t < 5000) return;
  t = millis();
  bool co = (WiFi.status() == WL_CONNECTED);
  if (co != wifiOk) {
    wifiOk = co; wifiDiag = co ? "" : "Wi-Fi perdu"; aDessiner = true;
    if (co) { ipTexte = WiFi.localIP().toString(); serveur.begin(4); demanderEtat(); }
  }
}

// ======================= Home Assistant =======================

WiFiClient cmd;                 // commande en cours d'envoi vers HA
bool cmdEnCours = false;
unsigned long tCmd = 0;

// Envoie une requete POST en UNE seule ecriture (le module AT est lent : un print = une commande)
// et rend la main tout de suite : la reponse n'est pas lue (suivreCommande() ferme la connexion).
bool envoyerPost(const String &chemin, const String &corps) {
  if (!wifiOk) { haOk = false; haDiag = wifiDiag.length() ? wifiDiag : "pas de Wi-Fi"; aDessiner = true; return false; }
  if (cmdEnCours) { cmd.stop(); cmdEnCours = false; }     // la precedente est deja partie
  rp2040.wdt_reset();
  if (!cmd.connect(HA_HOTE, HA_PORT)) {
    haOk = false; haErreur = true; haDiag = "Home Assistant injoignable"; aDessiner = true;
#if DEBUG_HA
    Serial.printf("[HA] POST %s : connexion impossible\n", chemin.c_str());
#endif
    return false;
  }
  String req = String("POST ") + chemin + " HTTP/1.1\r\n"
             + "Host: " + HA_HOTE + "\r\n"
             + "Authorization: Bearer " + HA_JETON + "\r\n"
             + "Content-Type: application/json\r\n"
             + "Connection: close\r\n"
             + "Content-Length: " + String(corps.length()) + "\r\n\r\n"
             + corps;
  cmd.write((const uint8_t *)req.c_str(), req.length());
  cmd.flush();
  if (haErreur) { haErreur = false; aDessiner = true; }
  cmdEnCours = true;
  tCmd = millis();
#if DEBUG_HA
  Serial.printf("[HA] POST %s %s\n", chemin.c_str(), corps.c_str());
#endif
  return true;
}

// Appelee dans loop() : ferme la commande quand HA a repondu, ou au bout de 10 s
// (HA ne repond qu'une fois les ampoules commandees). Rien n'est bloque en attendant.
void suivreCommande() {
  static unsigned long tVerif = 0;
  if (!cmdEnCours || millis() - tVerif < 250) return;
  tVerif = millis();
  if (cmd.available() > 0 || millis() - tCmd > 10000) {
    cmd.stop();
    cmdEnCours = false;
  }
}

// service "turn_on" ou "turn_off" ; pctVoulu < 0 = sans luminosite
void commander(const char *service, int pctVoulu) {
  String corps = String("{\"entity_id\":\"") + HA_ENTITE + "\"";
  if (pctVoulu >= 0) corps += String(",\"brightness_pct\":") + pctVoulu;
  corps += "}";
  if (!envoyerPost(String("/api/services/light/") + service, corps)) return;
  lampesOn = (strcmp(service, "turn_on") == 0);   // affichage immediat ; HA confirmera par /etat
  if (pctVoulu >= 0) pct = pctVoulu;
  else if (!lampesOn) pct = 0;
  etatConnu = true;
  aDessiner = true;
}

// Demande a HA de renvoyer l'etat (au demarrage, puis tant qu'il n'est pas connu)
void demanderEtat() {
  tDemande = millis();
  envoyerPost("/api/services/automation/trigger", String("{\"entity_id\":\"") + HA_AUTOMATISATION + "\"}");
}

// "GET /etat?s=on&b=128 HTTP/1.1" -> etat des lampes
bool traiterEtat(const String &req) {
  if (req.indexOf("/etat") < 0) return false;
  int i = req.indexOf("s=");
  if (i < 0) return false;
  bool on = req.substring(i + 2, i + 4) == "on";
  int j = req.indexOf("b=");
  int b = (j >= 0) ? req.substring(j + 2).toInt() : 0;
  lampesOn = on;
  pct = on ? (b * 100 + 127) / 255 : 0;
  if (on && pct == 0) pct = 1;
  if (on && !curseurActif) curseurPct = pct;
  etatConnu = true;
  haOk = true;
  haErreur = false;
  haDiag = "";
  aDessiner = true;
  return true;
}

// Petit serveur web : meme methode que la station (V44), qui marchait avec HA
void servirWeb() {
  if (!wifiOk) return;
  WiFiClient client = serveur.available();
  if (!client) return;
  String requete;
  unsigned long debut = millis(), dernier = millis();
  while (millis() - debut < 1500) {
    rp2040.wdt_reset();
    if (!client.available()) {
      if (requete.length() && millis() - dernier > 150) break;
      if (!client.connected() && millis() - debut > 600) break;   // connected() est faux juste apres l'accept
      continue;
    }
    dernier = millis();
    String ligne = client.readStringUntil('\n');
    ligne.trim();
    if (ligne.length() != 0) { if (requete.length() == 0) requete = ligne; continue; }
    if (requete.length() != 0) break;
  }
  bool ok = traiterEtat(requete);
#if DEBUG_HA
  Serial.printf("[HA] recu : %s -> %s\n", requete.c_str(), ok ? "etat mis a jour" : "ignore");
#endif
  String corps = ok ? "OK" : "?";
  String r = String("HTTP/1.1 ") + (ok ? "200 OK" : "404 Not Found") + "\r\n"
           + "Content-Type: text/plain\r\n"
           + "Content-Length: " + String(corps.length()) + "\r\n"
           + "Connection: close\r\n\r\n" + corps;
  client.write((const uint8_t *)r.c_str(), r.length());
  client.flush();
  delay(10);
  client.stop();
}

// ======================= Dessin =======================
// Style : fond noir, tuiles sans bordure, ambre pour ce qui est allume.
// Aucun message d'attente : seul un point en haut a droite signale un vrai probleme (Wi-Fi ou HA injoignable).

#define RAYON     18
#define BT_ON_X   216
#define BT_ON_Y   14
#define BT_W      250
#define BT_H      92
#define BT_OFF_Y  112
#define CUR_X     30
#define CUR_Y     112
#define CUR_W     420
#define CUR_H     44
#define PRE_Y     14
#define PRE_W     140
#define PRE_H     190
const int PRE_X[3]   = { 16, 170, 324 };
const int PRE_VAL[3] = { PRESET_1, PRESET_2, PRESET_3 };
const char *PRE_NOM[3] = { "Veilleuse", "Moyen", "Fort" };

bool dedans(int x, int y, int bx, int by, int bw, int bh) {
  return x >= bx && x < bx + bw && y >= by && y < by + bh;
}

void tuile(int x, int y, int w, int h, uint16_t fond, bool appuye) {
  if (appuye) { x += 2; y += 2; w -= 4; h -= 4; }
  g->fillRoundRect(x, y, w, h, RAYON, fond);
}

void bouton(int x, int y, int w, int h, uint16_t fond, uint16_t texte, const char *txt, bool appuye) {
  tuile(x, y, w, h, fond, appuye);
  g->setTextDatum(MC_DATUM);
  g->setTextColor(texte);
  g->setTextSize(1);
  g->drawString(txt, x + w / 2, y + h / 2, POLICE_VAL);
}

void etiquette(const char *txt, int x, int y) {       // petit titre gris, comme "SALON" dans l'interface
  g->setTextDatum(TL_DATUM);
  g->setTextSize(1);
  g->setTextColor(C_GRIS);
  g->drawString(txt, x, y, POLICE_TXT);
}

// rond avec une ampoule, comme le bouton principal de l'interface
void rondAmpoule(int cx, int cy, bool allumee) {
  g->fillCircle(cx, cy, 30, allumee ? C_JAUNE : C_ETEINT);
  uint16_t c = allumee ? C_TEXTE : C_GRIS;
  g->fillCircle(cx, cy - 4, 11, c);
  g->fillRect(cx - 5, cy + 5, 11, 5, c);
  g->fillRoundRect(cx - 5, cy + 12, 11, 3, 1, c);
}

// barre de niveau arrondie : remplie en ambre jusqu'a v %, avec un trait blanc au bout
void barre(int x, int y, int w, int h, int v, bool active) {
  g->fillRoundRect(x, y, w, h, 14, C_ETEINT);
  int plein = w * v / 100;
  if (active && plein > 0) {
    if (plein < 28) plein = 28;
    g->fillRoundRect(x, y, plein, h, 14, C_JAUNE);
    if (plein < w - 14) g->fillRect(x + plein - 14, y, 14, h, C_JAUNE);        // bord droit net
    int tx = x + plein - 10;
    if (tx > x + w - 14) tx = x + w - 14;
    g->fillRoundRect(tx, y + (h - h * 2 / 3) / 2, 5, h * 2 / 3, 2, C_TEXTE);
  }
}

void pointsPages() {
  for (int i = 0; i < 3; i++)
    g->fillCircle(LARG / 2 - 14 + i * 14, HAUT - 6, i == page ? 3 : 2, i == page ? C_TEXTE : C_BORD);
}

// Pas de texte : un simple point si le Wi-Fi est coupe ou si une commande n'est pas partie
void dessinerAlerte() {
  if (wifiOk && !haErreur) return;
  g->fillCircle(LARG - 12, 12, 4, C_ALERTE);
}

void pageAllumage() {
  etiquette("SALON", 18, 12);
  rondAmpoule(48, 72, lampesOn);
  g->setTextDatum(ML_DATUM);
  g->setTextSize(1);
  g->setTextColor(C_TEXTE);
  g->drawString("Lumieres", 92, 62, POLICE_VAL);
  g->setTextColor(C_GRIS);
  String etat = lampesOn ? String("Allumees a ") + pct + " %" : String("Eteintes");
  g->drawString(etat, 92, 88, POLICE_TXT);
  barre(18, 126, 182, 26, lampesOn ? pct : 0, lampesOn);
  bouton(BT_ON_X, BT_ON_Y, BT_W, BT_H, lampesOn ? C_JAUNE : C_ETEINT, lampesOn ? C_JAUNE_F : C_TEXTE,
         "Allumer", boutonAppuye == 0);
  bouton(BT_ON_X, BT_OFF_Y, BT_W, BT_H, C_CARTE, C_TEXTE, "Eteindre", boutonAppuye == 1);
}

void pageLuminosite() {
  int v = curseurActif ? curseurPct : (lampesOn ? pct : curseurPct);
  bool actif = lampesOn || curseurActif;
  etiquette("LUMINOSITE", 18, 12);
  g->setTextDatum(MC_DATUM);
  g->setTextColor(actif ? C_TEXTE : C_GRIS);
  g->setTextSize(2);
  g->drawString(String(v) + " %", LARG / 2, 64, POLICE_VAL);
  g->setTextSize(1);
  barre(CUR_X, CUR_Y, CUR_W, CUR_H, v, true);
  g->setTextColor(C_GRIS);
  g->setTextDatum(ML_DATUM);
  g->drawString("1 %", CUR_X, CUR_Y + CUR_H + 20, POLICE_TXT);
  g->setTextDatum(MR_DATUM);
  g->drawString("100 %", CUR_X + CUR_W, CUR_Y + CUR_H + 20, POLICE_TXT);
}

void pagePresets() {
  for (int i = 0; i < 3; i++) {
    bool actif = lampesOn && abs(pct - PRE_VAL[i]) <= 3;
    int x = PRE_X[i], w = PRE_W;
    tuile(x, PRE_Y, w, PRE_H, actif ? C_JAUNE : C_ETEINT, boutonAppuye == 10 + i);
    g->setTextDatum(MC_DATUM);
    g->setTextColor(actif ? C_JAUNE_F : C_TEXTE);
    g->setTextSize(2);
    g->drawString(String(PRE_VAL[i]) + " %", x + w / 2, PRE_Y + PRE_H / 2 - 12, POLICE_VAL);
    g->setTextSize(1);
    g->setTextColor(actif ? C_JAUNE_G : C_GRIS);
    g->drawString(PRE_NOM[i], x + w / 2, PRE_Y + PRE_H - 26, POLICE_TXT);
  }
}

void dessinerTout() {
  if (spriteOk) spr.fillSprite(C_FOND); else tft.fillScreen(C_FOND);
  if (page == 0)      pageAllumage();
  else if (page == 1) pageLuminosite();
  else                pagePresets();
  if (!UNE_PAGE) pointsPages();
  dessinerAlerte();
  if (spriteOk) spr.pushSprite(0, 0);
  aDessiner = false;
}

// ======================= Tactile =======================

bool doigtPose = false;
bool axeLongX = false;
int  xDebut = 0, yDebut = 0, xAct = 0, yAct = 0;
unsigned long tDebut = 0;
bool ignorerToucher = false;

int pctCurseur(int x) {
  int v = (x - CUR_X) * 100 / CUR_W;
  if (v < 1) v = 1;
  if (v > 100) v = 100;
  return v;
}

void appuiCourt(int x, int y) {
  if (page == 0) {
    if (dedans(x, y, BT_ON_X, BT_ON_Y, BT_W, BT_H)) {
      boutonAppuye = 0; tBouton = millis(); dessinerTout();
      commander("turn_on", -1);
    } else if (dedans(x, y, BT_ON_X, BT_OFF_Y, BT_W, BT_H)) {
      boutonAppuye = 1; tBouton = millis(); dessinerTout();
      commander("turn_off", -1);
    }
  } else if (page == 2) {
    for (int i = 0; i < 3; i++) {
      if (dedans(x, y, PRE_X[i], PRE_Y, PRE_W, PRE_H)) {
        boutonAppuye = 10 + i; tBouton = millis(); dessinerTout();
        commander("turn_on", PRE_VAL[i]);
      }
    }
  }
}

void lireTactile() {
  if (!touchOk) return;
  int16_t bx[1], by[1];
  bool doigt = touch.getPoint(bx, by, 1) > 0;

  if (doigt) {
    if (bx[0] > 300) axeLongX = true;
    if (by[0] > 300) axeLongX = false;
    int tx = axeLongX ? bx[0] : by[0];
    int ty = axeLongX ? by[0] : bx[0];
    if (TOUCH_INVERSER_X) tx = LARG - 1 - tx;
    if (TOUCH_INVERSER_Y) ty = HAUT - 1 - ty;
    xAct = tx; yAct = ty;
    tToucher = millis();
    if (!doigtPose) {
      doigtPose = true;
      xDebut = tx; yDebut = ty; tDebut = millis();
      if (!ecranAllume) { ignorerToucher = true; fixerEcran(true); return; }
      // curseur : on le prend si le doigt se pose dessus (marge genereuse)
      if (page == 1 && dedans(tx, ty, CUR_X - 20, CUR_Y - 18, CUR_W + 40, CUR_H + 36)) {   // zone du curseur : au-dessus, on peut balayer
        curseurActif = true;
      }
    }
    if (curseurActif && !ignorerToucher) {
      int v = pctCurseur(tx);
      if (v != curseurPct) { curseurPct = v; aDessiner = true; }
    }
    return;
  }

  if (!doigtPose) return;
  doigtPose = false;
  if (ignorerToucher) { ignorerToucher = false; curseurActif = false; return; }

  if (curseurActif) {                              // curseur relache : on applique
    curseurActif = false;
    aDessiner = true;
    commander("turn_on", curseurPct);
    return;
  }
  int dx = xAct - xDebut;
  unsigned long duree = millis() - tDebut;
  if (UNE_PAGE && duree < 1200 && abs(dx) > DIST_BALAYAGE) return;   // TC-9 : une seule page, balayage ignore
  if (duree < 1200 && abs(dx) > DIST_BALAYAGE) {   // balayage : page voisine
    page = (page + (dx < 0 ? 1 : 2)) % 3;
    aDessiner = true;
    return;
  }
  if (duree < 800) appuiCourt(xDebut, yDebut);
}

// ======================= Programme =======================

void setup() {
  Serial.begin(115200);

  Wire.setSDA(BOARD_I2C_SDA);
  Wire.setSCL(BOARD_I2C_SCL);
  Wire.begin();
  preparerEcran();

  tft.begin();
  tft.setRotation(1);
  tft.fillScreen(C_FOND);
  spr.setColorDepth(16);
  spriteOk = (spr.createSprite(LARG, HAUT) != nullptr);
  if (spriteOk) g = &spr;

  pmuOk = PMU.init(Wire, BOARD_I2C_SDA, BOARD_I2C_SCL, SY6970_SLAVE_ADDRESS);
  if (pmuOk) {
    PMU.enableADCMeasure();
    PMU.setInputCurrentLimit(LIMITE_USB_MA);
    PMU.setChargeTargetVoltage(TENSION_CIBLE_MV);
    PMU.setPrechargeCurr(COURANT_PRECHARGE);
    PMU.setChargerConstantCurr(COURANT_CHARGE);
    PMU.disableOTG();
    PMU.enableStatLed();
#if ACTIVER_CHARGE
    PMU.enableCharge();
#else
    PMU.disableCharge();
#endif
  }

  if (xlOk) {
    xlBroche(EXPAND_TOUCH_RST, false);
    delay(30);
    xlBroche(EXPAND_TOUCH_RST, true);
    delay(50);
  }
  touchOk = touch.begin(Wire, CST226SE_SLAVE_ADDRESS, BOARD_I2C_SDA, BOARD_I2C_SCL);

  haDiag = "connexion Wi-Fi...";
  dessinerTout();
  preparerWiFi();
  if (!wifiOk) haDiag = wifiDiag;
  else {
    serveur.begin(4);
    haDiag = "en attente de l'etat de HA";
    demanderEtat();
  }
  setLuminosite(LUM_ECRAN);
  tToucher = millis();
  dessinerTout();
#if WATCHDOG
  rp2040.wdt_begin(WATCHDOG_MS);
#endif
}

void loop() {
  lireTactile();
  surveillerWiFi();
  servirWeb();
  suivreCommande();

  // tant que HA n'a pas envoye l'etat : on le redemande toutes les 30 s
  if (wifiOk && !etatConnu && !cmdEnCours && millis() - tDemande > 30000UL) {
    demanderEtat();                       // en silence : rien ne s'affiche pendant l'attente
  }

  if (boutonAppuye >= 0 && millis() - tBouton > 200) { boutonAppuye = -1; aDessiner = true; }

#if VEILLE_MS
  if (ecranAllume && !doigtPose && millis() - tToucher > VEILLE_MS) fixerEcran(false);
#endif

  if (aDessiner && ecranAllume) dessinerTout();

#if WATCHDOG
  rp2040.wdt_reset();
#endif
  delay(ecranAllume ? 10 : 50);
}
