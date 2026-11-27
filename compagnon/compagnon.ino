/*
 * Compagnon de bureau - LILYGO T-Pico 2350
 *
 *   Un petit ecran pose sur le bureau, toujours allume, facon panneau d'affichage de gare :
 *     - en haut   : l'heure en grosses LED, la date et, dessous, la meteo qui tourne
 *                   (temperature, pression, previsions des jours suivants)
 *     - au milieu : un bandeau lumineux qui defile avec les cours, et rien d'autre
 *     - en bas    : l'actualite : le monde en anglais (Google Actualites), puis franceinfo
 *   Une animation 3D passe dans le bandeau du milieu au plus toutes les ANIM_ECART_MIN minutes :
 *   pour une valeur qui bouge de SEUIL_ALERTE % ou plus (une fois par jour et par valeur), sinon
 *   pour une valeur au hasard. Le reste du panneau reste affiche ; a la fin, seule la valeur s'allume.
 *
 *   Toucher l'ecran : pages de detail (Accueil, Meteo, Bourse), retour au panneau tout seul.
 *   Appui long (2 s) : demonstration d'une animation.
 *
 *   Independant de Home Assistant : il va chercher lui-meme les donnees.
 *     - heure        : serveurs NTP, via le module Wi-Fi ESP32-C6 (fuseau de Paris, heure d'ete geree)
 *     - station      : http://<STATION_IP>/json, sur le reseau local
 *     - previsions   : api.open-meteo.com, gratuit, sans compte
 *     - bourse       : Yahoo Finance en direct (HTTPS, sans cle) : indices, actions de Paris et des
 *                      Etats-Unis, metaux, petrole, cryptos. En option : finnhub.io avec une cle (actions
 *                      americaines seulement), ou un relais sur le reseau local (BOURSE_RELAIS).
 *     - actualite    : flux RSS de Google Actualites (monde, en anglais) puis de franceinfo
 *
 *   Le reseau tourne sur le second coeur du RP2350 : le bandeau defile sans a-coups pendant
 *   les requetes, qui peuvent prendre plusieurs secondes.
 *
 *   Reglages personnels (Wi-Fi, adresse de la station, lieu, cle et valeurs suivies) : config.h,
 *   copie de config.example.h, jamais publiee.
 */

#define VERSION "CP-6.7"

#include "config.h"

// ---- Reglages ----
#define RETOUR_S         45          // une page de detail revient au panneau apres ce temps sans toucher
#define DEFIL_MS         16          // bandeau : une image toutes les 16 ms au plus...
#define DEFIL_PX         3           // ... qui avance de 3 pixels (environ 190 px/s, 4 caracteres par seconde).
                                     // Avancer d'une colonne de LED entiere (8 px) d'un coup faisait voir une
                                     // coupure en diagonale : l'ecran se rafraichit pendant l'envoi de l'image.
#define MESSAGE_S        6           // duree de chaque message de la ligne du bas
#define SEUIL_ALERTE     5.0f        // variation du jour (en %) qui declenche une animation
#define DUREE_ANIM_MS    8000
#define ALERTE_NUIT      0           // 1 : animations aussi la nuit
#define ANIM_ECART_MIN   30          // une animation toutes les 30 min au plus (alertes comprises)
#define INTERMEDE        1           // 1 : sans alerte, une valeur au hasard toutes les ANIM_ECART_MIN ; 0 = alertes seules
#define APPUI_LONG_MS    2000
#define LUM_JOUR         7           // retroeclairage de 1 a 16
#define LUM_NUIT         2
#define NUIT_DEBUT       2230        // heure de debut de l'attenuation (HHMM) ; NUIT_DEBUT = NUIT_FIN : jamais
#define NUIT_FIN         700
#define STATION_S        60          // frequence de lecture de la station (s)
#define METEO_S          1800        // previsions : toutes les 30 min
#define AVEC_INFOS       1           // titres de l'actualite dans la ligne du bas ; 0 = sans
// Deux flux a la suite dans la ligne du bas : l'actualite du monde en anglais (Google Actualites), puis
// les titres de franceinfo. Un flux qui ne repond pas garde ses titres precedents ; "" pour s'en passer.
//   Google, autres rubriques : remplacer WORLD par BUSINESS, TECHNOLOGY, SCIENCE...
//   franceinfo, autres flux : /monde.rss, /politique.rss, /sciences.rss, /culture.rss...
#define INFOS_HOTE       "news.google.com"
#define INFOS_CHEMIN     "/rss/headlines/section/topic/WORLD?hl=en-US&gl=US&ceid=US:en"
#define INFOS2_HOTE      "www.franceinfo.fr"
#define INFOS2_CHEMIN    "/titres.rss"
#define INFOS_S          900         // titres relus toutes les 15 min
#define NB_INFOS_FLUX    6           // titres gardes par flux
#define NB_INFOS         (2 * NB_INFOS_FLUX)
#ifndef EN_USD                       // peut aussi se regler dans config.h
#define EN_USD           0           // 0 : chaque cours dans sa devise (actions de Paris en euros, le reste en dollars)
#endif                               // 1 : cours en euros convertis en dollars (avec EURUSD=X) ; indices en points
#define BOURSE_S         10          // Finnhub : une valeur relue toutes les 10 s, chacune son tour (6 requetes/min)
#define BOURSE_YAHOO_S   4           // Yahoo : une valeur toutes les 4 s (20 valeurs : toutes relues en 80 s)
#define BOURSE_PAGE_S    6           // page Bourse : 10 valeurs par ecran, ecran suivant toutes les 6 s
#define RELAIS_S         30          // relais : toutes les valeurs d'un coup, toutes les 30 s
#define NTP_S            21600       // resynchronisation de l'heure toutes les 6 h
#define METEO_SSL        1           // 1 : Open-Meteo en HTTPS (sans repli en HTTP) ; 0 : HTTP simple
#define DEBUG_RESEAU     1           // 1 = journal sur le moniteur serie (115200) ; la cle Finnhub y est masquee
#define WATCHDOG         0           // 1 : chien de garde materiel (8 s) nourri par le coeur 0 ; le coeur 1 est
                                     //     surveille a part (COEUR1_MUET_S), ses requetes pouvant durer 30 s

#define TOUCH_INVERSER_X 0
#define DIST_BALAYAGE    60

#ifndef BOURSE_RELAIS                // config.h d'avant CP-5 : pas de relais
  #define BOURSE_RELAIS ""
#endif
#define AVEC_RELAIS (strlen(BOURSE_RELAIS) > 0 && !strchr(BOURSE_RELAIS, 'x'))
#ifndef BOURSE_CODES
  #define BOURSE_CODES ""
#endif
#ifndef BOURSE_NOMS
  #define BOURSE_NOMS ""
#endif
#ifndef FINNHUB_KEY                  // ancien config.h (CP-3) : pas encore de cle
  #define FINNHUB_KEY ""
#endif

#include <Wire.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <XPowersLib.h>
#include <WiFiEspAT.h>
#include <utility/EspAtDrv.h>
#include "TouchDrvCSTXXX.hpp"
#include <hardware/watchdog.h>
#include <pico/mutex.h>

// ---- Brochage T-Pico 2350 ----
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
#define C_FOND     0x0882      // pages de detail : memes teintes que la telecommande en sombre
#define C_CARTE    0x10E4
#define C_BORD     0x2167
#define C_TEXTE    0xEF9E
#define C_GRIS     0x8CD5
#define C_HAUSSE   0x4E31
#define C_BAISSE   0xF44E
#define C_NUAGE    0xDF3D
#define C_PLUIE    0x6D9B
#define C_SOLEIL   0xFE8F

// Panneau de gare : deux themes, choisis selon le soleil (lever et coucher donnes par Open-Meteo).
//   nuit : fond noir, LED eteintes a peine visibles, LED allumees vives
//   jour : fond beige uni (pas de LED eteintes), LED allumees foncees pour rester lisibles
// Indices des couleurs de LED allumees
enum { L_AMBRE, L_BLANC, L_VERT, L_ROUGE, L_AMBRE_S, L_BLEU, NB_TEINTES };
struct Theme { uint16_t fond, cadre, filet, ledOff; uint16_t teinte[NB_TEINTES]; };
const Theme THEME_NUIT = { 0x0000, 0x2105, 0x3165, 0x20A1, { 0xFE60, 0xFF99, 0x3FEB, 0xF9E5, 0xC440, 0x6D9F } };
const Theme THEME_JOUR = { 0xE6D7, 0xA48E, 0xB510, 0xE6D7, { 0x8A80, 0x0861, 0x0345, 0xB006, 0x6A85, 0x1192 } };
// contraste (WCAG) le jour sur le beige : ambre 4,7, rouge 5,1, vert 5,0, noir 15 ; ambre et rouge bien distincts
#define THEME_AUTO       1           // 1 : beige entre le lever et le coucher du soleil ; 0 : toujours noir
const Theme *theme = &THEME_NUIT;
#define C_PANNEAU  (theme->fond)
#define C_CADRE    (theme->cadre)
#define C_FILET    (theme->filet)
#define C_LED_OFF  (theme->ledOff)
#define TEINTE     (theme->teinte)

TFT_eSPI tft = TFT_eSPI();
TFT_eSprite spr = TFT_eSprite(&tft);
TFT_eSPI *g = &tft;
bool spriteOk = false;
TouchDrvCSTXXX touch;
PowersSY6970 PMU;

bool xlOk = false, touchOk = false;
volatile bool wifiModule = false, wifiOk = false;
volatile bool coeur0Pret = false;
volatile unsigned long battementCoeur1 = 0;
unsigned long tDerniereAnim = 0;               // debut de la derniere animation (demo comprise)   // millis() du dernier tour du coeur 1 (reseau)
#define COEUR1_MUET_S    300         // coeur 1 bloque plus de 5 min (une requete prend 30 s au plus) : redemarrage
uint8_t xlSortie = 0xFF;
int lumActuelle = 16;

// ======================= Partage entre les deux coeurs =======================
// Le coeur 1 (reseau) ecrit les donnees sous verrou ; le coeur 0 (ecran) les lit sous verrou.
// Verrou recursif : une fonction qui le tient peut en appeler une autre qui le prend aussi.

// Point ou vecteur 3D des scenes d'animation. Defini ici, avant toute fonction : PlatformIO ajoute
// en tete du .ino les declarations des fonctions, et certaines utilisent ce type.
struct V3 { float x, y, z; };
struct Pave { V3 mn, mx; uint16_t coul; };      // pave colore des objets 3D a faces pleines
// Ligne de messages qui tournent (meteo en haut, actualite en bas)
#define NB_MSG_MAX 14
struct Ligne {
  int x, y, cols, pas;
  Ligne(int x_, int y_, int cols_, int pas_) : x(x_), y(y_), cols(cols_), pas(pas_) {}
  String msg[NB_MSG_MAX];
  uint8_t te[NB_MSG_MAX];
  int nb = 0, act = 0;
  int roule = 0, decal = 0;          // 0 < roule < 8 : volet en cours ; decal : colonnes deja defilees
  unsigned long tMsg = 0, tPas = 0, tFin = 0, tRoule = 0;
  void ajouter(const String &s, uint8_t t) { if (nb < NB_MSG_MAX) { msg[nb] = s; te[nb++] = t; } }
  int colsMsg(int i) const { return i < nb ? (int)msg[i].length() * 6 - 1 : 0; }
};

// arduino-pico : sans ceci, les deux coeurs se partagent 8 Ko de pile (4 Ko chacun) et le coeur 0 peut
// deborder sans bruit dans la pile du coeur 1. Avec : 8 Ko chacun (8 Ko de memoire en plus).
bool core1_separate_stack = true;

recursive_mutex_t verrouDonnees;
struct Verrou {
  Verrou()  { recursive_mutex_enter_blocking(&verrouDonnees); }
  ~Verrou() { recursive_mutex_exit(&verrouDonnees); }
};
volatile uint32_t versionDonnees = 0;   // augmente a chaque nouvelle donnee

// ======================= Donnees =======================

const float INCONNU = -9999.0f;
bool connu(float v) { return v > -9000.0f; }

// Heure : epoch UTC recu par NTP + millis() ecoulees depuis
unsigned long epochNtp = 0, msNtp = 0;
bool heureOk = false;

struct Station {
  float temp = INCONNU, hum = INCONNU, pres = INCONNU, tendance = INCONNU;
  String prevision;
  unsigned long tLu = 0;          // millis() de la derniere lecture reussie (0 = jamais)
} station;

#define NB_JOURS 4
struct Meteo {
  float tempNow = INCONNU;
  int codeNow = -1;
  String date[NB_JOURS];          // "2026-11-13"
  int code[NB_JOURS];
  float tmax[NB_JOURS], tmin[NB_JOURS], pluie[NB_JOURS];
  int nb = 0;
  int lever = -1, coucher = -1;   // soleil, aujourd'hui, en minutes depuis minuit (heure de Paris)
  unsigned long tLu = 0;
} meteo;

#define NB_VALEURS_MAX 24
struct Valeur {
  String code, nom;
  String symbole;                 // symbole interroge (Yahoo : ^FCHI, AI.PA ; Finnhub : AAPL)
  int ratioA = -1, ratioB = -1;   // "GC=F/SI=F" : rapport de deux autres valeurs de la liste, calcule ici
  float coursBrut = INCONNU, veilleBrute = INCONNU;   // dans la devise de cotation
  bool enEuros = false;           // cote en euros : converti en dollars (EN_USD)
  float cours = INCONNU, var = INCONNU, veille = INCONNU;   // var : % depuis la cloture de la veille
  bool inconnue = false;          // Finnhub ne connait pas ce code
  bool horsOffre = false;         // code refuse par Finnhub (403) : non couvert par l'offre gratuite
  long jourAlerte = -1;           // jour de la derniere animation pour cette valeur
  unsigned long tLu = 0;
} valeurs[NB_VALEURS_MAX];
int nbValeurs = 0;

// Titres de l'actualite (flux RSS), deja convertis pour le panneau a LED
String infos[NB_INFOS];
int nbInfos = 0;

enum { BOURSE_OK, BOURSE_SANS_CLE, BOURSE_CLE_REFUSEE, BOURSE_INJOIGNABLE, BOURSE_BLOQUEE };
int bourseEtat = BOURSE_OK;

// File des animations a jouer (indices de valeurs)
int fileAlertes[NB_VALEURS_MAX];
int nbAlertes = 0;

// ======================= Ecran =======================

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

// Retroeclairage : 16 niveaux, chaque impulsion BAS/HAUT descend d'un niveau
void setLuminosite(int v) {
  if (!xlOk) return;
  if (v < 1) v = 1;
  if (v > 16) v = 16;
  if (v == lumActuelle) return;
  int n = (16 + (16 - v) - (16 - lumActuelle)) % 16;
  for (int i = 0; i < n; i++) { xlBroche(EXPAND_TFT_BL, false); xlBroche(EXPAND_TFT_BL, true); }
  lumActuelle = v;
}

// ======================= Heure (NTP, fuseau de Paris) =======================

// Jour de la semaine (0 = dimanche)
// Bornee : une date venue du reseau ne peut jamais faire lire hors des tableaux de noms
int jourSemaine(int a, int m, int j) {
  static const int t[] = { 0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4 };
  if (a < 1 || a > 9999 || m < 1 || m > 12 || j < 1 || j > 31) return 0;
  if (m < 3) a -= 1;
  return ((a + a / 4 - a / 100 + a / 400 + t[m - 1] + j) % 7 + 7) % 7;
}

// "2026-11-15" (et rien d'autre) : chiffres aux bonnes places, mois 1 a 12, jour 1 a 31
bool dateValide(const String &d) {
  if (d.length() != 10 || d[4] != '-' || d[7] != '-') return false;
  for (int i : { 0, 1, 2, 3, 5, 6, 8, 9 }) if (!isdigit((unsigned char)d[i])) return false;
  int m = d.substring(5, 7).toInt(), j = d.substring(8, 10).toInt();
  return m >= 1 && m <= 12 && j >= 1 && j <= 31;
}

// "2026-11-15T08:12" -> minutes depuis minuit, -1 si l'heure est malformee
int minutesIso(const String &t) {
  if (t.length() < 16 || t[10] != 'T' || t[13] != ':') return -1;
  for (int i : { 11, 12, 14, 15 }) if (!isdigit((unsigned char)t[i])) return -1;
  int h = t.substring(11, 13).toInt(), mn = t.substring(14, 16).toInt();
  return h < 24 && mn < 60 ? h * 60 + mn : -1;
}

// Date civile a partir d'un nombre de jours depuis le 1er janvier 1970
void jourVersDate(long jours, int &a, int &m, int &j) {
  jours += 719468;
  long era = (jours >= 0 ? jours : jours - 146096) / 146097;
  long doe = jours - era * 146097;
  long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  long mp = (5 * doy + 2) / 153;
  j = (int)(doy - (153 * mp + 2) / 5 + 1);
  m = (int)(mp < 10 ? mp + 3 : mp - 9);
  a = (int)(yoe + era * 400 + (m <= 2 ? 1 : 0));
}

int dernierDimanche(int a, int m) {
  int j = 31;
  return j - jourSemaine(a, m, j);
}

// Heure d'ete en Europe : du dernier dimanche de mars 01:00 UTC au dernier dimanche d'octobre 01:00 UTC
bool heureEte(unsigned long utc) {
  int a, m, j;
  jourVersDate((long)(utc / 86400UL), a, m, j);
  if (m < 3 || m > 10) return false;
  if (m > 3 && m < 10) return true;
  int dd = dernierDimanche(a, m);
  int h = (int)((utc % 86400UL) / 3600UL);
  if (m == 3)  return j > dd || (j == dd && h >= 1);
  return j < dd || (j == dd && h < 1);
}

unsigned long maintenantUtc() {
  Verrou v;
  if (!heureOk) return 0;
  return epochNtp + (millis() - msNtp) / 1000UL;
}

unsigned long maintenantLocal() {
  unsigned long u = maintenantUtc();
  if (!u) return 0;
  return u + (heureEte(u) ? 7200UL : 3600UL);
}

int heureHHMM() {               // 1435 pour 14 h 35, -1 si l'heure est inconnue
  unsigned long l = maintenantLocal();
  if (!l) return -1;
  return (int)((l % 86400UL) / 3600UL) * 100 + (int)((l % 3600UL) / 60UL);
}

bool estLaNuit() {
  int hm = heureHHMM();
  return hm >= 0 && NUIT_DEBUT != NUIT_FIN &&
         (NUIT_DEBUT > NUIT_FIN ? (hm >= NUIT_DEBUT || hm < NUIT_FIN) : (hm >= NUIT_DEBUT && hm < NUIT_FIN));
}

void synchroniserHeure() {                  // coeur 1
  if (!wifiOk) return;
  battementCoeur1 = millis();      // coeur 1 vivant (surveille par le coeur 0)
  WiFi.sntp("pool.ntp.org", "time.google.com");
  for (int i = 0; i < 40; i++) {            // le module met jusqu'a une dizaine de secondes a obtenir l'heure
    delay(250);
    battementCoeur1 = millis();      // coeur 1 vivant (surveille par le coeur 0)
    unsigned long t = WiFi.getTime();
    if (t > 1700000000UL) {
      { Verrou v; epochNtp = t; msNtp = millis(); heureOk = true; versionDonnees++; }
#if DEBUG_RESEAU
      Serial.printf("[NTP] %lu\n", t);
#endif
      return;
    }
  }
#if DEBUG_RESEAU
  Serial.println("[NTP] pas de reponse");
#endif
}

// ======================= Wi-Fi (coeur 1) =======================

void libererLiens();

void preparerWiFi() {
  if (strlen(WIFI_SSID) == 0) return;
  SerialAT.setRX(BOARD_WIFI_RX);
  SerialAT.setTX(BOARD_WIFI_TX);
  SerialAT.begin(115200);
  if (!WiFi.init(SerialAT) || WiFi.status() == WL_NO_MODULE) return;
  wifiModule = true;
  WiFi.disconnect();
  WiFi.setPersistent();
  WiFi.endAP();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long debut = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - debut < 15000) delay(300);
  wifiOk = (WiFi.status() == WL_CONNECTED);
}

// Coupures du Wi-Fi. Le module ESP32-C6 ne se reconnecte pas tout seul apres une coupure (la bibliotheque
// n'active pas la reconnexion automatique du firmware AT) : on relance nous-memes la connexion,
// toutes les 20 s puis toutes les 60 s ; au bout de 6 essais rates, ou si le module ne repond plus,
// on le redemarre en coupant son alimentation (broche WIFI_EN de l'extenseur, pilotee par le coeur 0).
volatile bool demandeRelanceModule = false;     // coeur 1 -> coeur 0 : couper puis remettre WIFI_EN
volatile bool wifiRevenu = false;               // coeur 1 : relire tout de suite station, meteo, bourse
unsigned long tCoupure = 0;

void relancerModule() {
#if DEBUG_RESEAU
  Serial.println("[WIFI] le module ne repond plus ou ne se reconnecte pas : redemarrage du module");
#endif
  wifiModule = false;
  wifiOk = false;
  versionDonnees++;
  demandeRelanceModule = true;
  unsigned long t0 = millis();
  while (demandeRelanceModule && millis() - t0 < 3000) delay(10);
  delay(1500);                                  // le firmware AT demarre
  preparerWiFi();
  versionDonnees++;
  if (wifiOk) wifiRevenu = true;
#if DEBUG_RESEAU
  Serial.printf("[WIFI] apres redemarrage du module : %s\n", wifiOk ? "connecte" : (wifiModule ? "non connecte" : "module muet"));
#endif
}

void surveillerWiFi() {
  static unsigned long t = 0, tEssai = 0;
  static int essais = 0, muet = 0;
  if (strlen(WIFI_SSID) == 0) return;
  if (!wifiModule) {                            // muet au demarrage ou apres une relance : on reessaie chaque minute
    if (millis() - tEssai > 60000UL) { tEssai = millis(); relancerModule(); }
    return;
  }
  if (millis() - t < 5000) return;
  t = millis();
  int st = WiFi.status();
  if (st == WL_NO_MODULE) { if (++muet >= 3) { muet = 0; relancerModule(); } return; }
  muet = 0;
  bool co = (st == WL_CONNECTED);
  if (co != wifiOk) {
    wifiOk = co;
    versionDonnees++;
    if (!co) {
      tCoupure = tEssai = millis(); essais = 0;
#if DEBUG_RESEAU
      Serial.println("[WIFI] coupe");
#endif
    } else {
#if DEBUG_RESEAU
      Serial.printf("[WIFI] de retour apres %lu s\n", (millis() - tCoupure) / 1000);
#endif
      wifiRevenu = true;
    }
  }
  if (!co && millis() - tEssai > (essais < 5 ? 20000UL : 60000UL)) {
    tEssai = millis(); essais++;
#if DEBUG_RESEAU
    Serial.printf("[WIFI] reconnexion, essai %d\n", essais);
#endif
    libererLiens();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);       // attend la reponse du module, quelques secondes au plus
    unsigned long d = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - d < 8000) delay(300);
    if (WiFi.status() == WL_CONNECTED) {
      wifiOk = true; wifiRevenu = true; versionDonnees++;
#if DEBUG_RESEAU
      Serial.printf("[WIFI] de retour apres %lu s\n", (millis() - tCoupure) / 1000);
#endif
    } else if (essais % 6 == 0) relancerModule();
    tEssai = millis();
  }
}

// ======================= HTTP (coeur 1) =======================
// Requete GET en HTTP/1.0 sur le reseau local, en HTTP/1.1 vers les sites en HTTPS (certains refusent
// le 1.0 ; la reponse peut alors etre "chunked", on la remet d'un seul tenant), envoyee en une seule ecriture
// (le module AT est lent : un print = une commande), puis lecture octet par octet :
// avec le firmware AT de l'ESP32-C6, les lectures par blocs perdent des donnees.
// Renvoie le corps de la reponse, ou "" en cas d'echec (code HTTP dans dernierCodeHttp).

int dernierCodeHttp = 0;
String dernierCorpsErreur;           // debut de la page renvoyee avec un code d'erreur
String dernierLieu;                  // adresse donnee par une redirection (301, 302...)

// Corps "chunked" (taille en hexadecimal, CRLF, donnees, CRLF, ... , 0) -> corps d'un seul tenant
// Les tailles annoncees ne sont jamais crues au-dela de ce qui a ete recu (reponse coupee ou malformee).
String dechunker(const String &c) {
  String r;
  r.reserve(c.length());
  int i = 0, lg = c.length();
  while (i < lg) {
    int fl = c.indexOf("\r\n", i);
    if (fl < 0 || fl - i > 10) break;                 // ligne de taille absente ou absurde
    long n = strtol(c.substring(i, fl).c_str(), nullptr, 16);
    if (n <= 0) break;
    int debut = fl + 2, reste = lg - debut;
    if (n >= reste) { r += c.substring(debut); break; }   // dernier morceau, coupe par la limite de lecture
    r += c.substring(debut, debut + (int)n);
    i = debut + (int)n + 2;
  }
  return r;
}

String lireReponse(Client &c, size_t maxi) {
  String brut;
  brut.reserve(maxi < 32768 ? maxi + 1 : 32768);       // d'un bloc : evite les recopies a chaque octet
  unsigned long debut = millis(), dernier = 0;
  size_t recus = 0;
  // On attend jusqu'a 5 s la premiere donnee, puis on s'arrete apres 1,5 s de silence,
  // ou des que la connexion est fermee et le tampon vide.
  while (millis() - debut < 10000) {
    battementCoeur1 = millis();      // coeur 1 vivant (surveille par le coeur 0)
    int n = c.available();
    if (n <= 0) {
      if (recus && millis() - dernier > 1500) break;
      if (recus && !c.connected() && millis() - dernier > 200) break;
      if (!recus && millis() - debut > 5000) break;
      delay(5);
      continue;
    }
    while (n-- > 0) {
      int ch = c.read();
      if (ch < 0) break;
      recus++;
      if (brut.length() < maxi) brut += (char)ch;
    }
    dernier = millis();
    if (brut.length() >= maxi) break;               // assez lu (flux RSS : seuls les premiers titres servent)
  }
  c.stop();
  int fin = brut.indexOf("\r\n\r\n");
  if (fin < 0 || !brut.startsWith("HTTP/1.")) {
    dernierCodeHttp = 0;
#if DEBUG_RESEAU
    String debutTxt = brut.substring(0, 60);
    debutTxt.replace("\r", "\\r"); debutTxt.replace("\n", "\\n");
    Serial.printf("[HTTP] reponse illisible : %u octets recus en %lu ms, debut : [%s]\n",
                  (unsigned)recus, millis() - debut, debutTxt.c_str());
#endif
    return "";
  }
  dernierCodeHttp = brut.substring(9, 12).toInt();
  String entetesBruts = brut.substring(0, fin), entetes = entetesBruts;
  entetes.toLowerCase();
  String corps = brut.substring(fin + 4);
  brut = String();                                  // libere tout de suite : jusqu'a 20 Ko pour un flux RSS
  if (entetes.indexOf("transfer-encoding: chunked") >= 0) corps = dechunker(corps);
  if (dernierCodeHttp != 200) {
    dernierCorpsErreur = corps.substring(0, 120);
    int l = entetes.indexOf("\r\nlocation:");             // redirection : on garde l'adresse de destination
    if (l >= 0) {
      int fl = entetesBruts.indexOf("\r\n", l + 2);
      dernierLieu = entetesBruts.substring(l + 11, fl < 0 ? fin : fl);
      dernierLieu.trim();
    }
#if DEBUG_RESEAU
    String extrait = corps.substring(0, 80);                      // message d'erreur du serveur (sans la cle)
    extrait.replace("\r", " "); extrait.replace("\n", " ");
    Serial.printf("[HTTP] code %d : %s\n", dernierCodeHttp, extrait.c_str());
#endif
    return "";
  }
  return corps;
}

// Chemin sans la cle, pour le journal (on peut le copier-coller sans risque)
String cheminMasque(const String &chemin) {
  int k = chemin.indexOf("token=");
  return k < 0 ? chemin : chemin.substring(0, k + 6) + "***";
}

// Avant chaque requete, aucune connexion n'est censee etre ouverte (une seule a la fois, sur ce coeur).
// Une connexion HTTPS abandonnee sur delai peut pourtant s'ouvrir plus tard dans le module : la
// bibliotheque la croit alors entrante et ne la ferme jamais. Au bout de 5, plus rien ne passe.
// On ferme donc tout ce qui traine.
void libererLiens() {
  for (uint8_t i = 0; i < LINKS_COUNT; i++) {
#if DEBUG_RESEAU
    if (EspAtDrv.connected(i)) Serial.printf("[HTTP] lien %d reste ouvert : fermeture\n", i);
#endif
    EspAtDrv.close(i);            // sans effet sur un lien libre ; libere aussi un lien bloque "en fermeture"
  }
}

// hote peut porter un port : "192.168.1.20:8099". Suit jusqu'a 3 redirections (un site qui change d'adresse).
String httpGet1(const char *hotePort, const String &chemin, bool ssl, size_t maxi);

String httpGet(const char *hotePort, const String &chemin, bool ssl, size_t maxi = 2048) {
  String hote = hotePort, ch = chemin;
  bool s = ssl;
  for (int saut = 0; saut < 4; saut++) {
    String r = httpGet1(hote.c_str(), ch, s, maxi);
    int c = dernierCodeHttp;
    if (r.length() || !(c == 301 || c == 302 || c == 303 || c == 307 || c == 308) || !dernierLieu.length()) return r;
    String l = dernierLieu;
    if (l.startsWith("https://") || l.startsWith("http://")) {
      if (s && !l.startsWith("https://")) {           // jamais de HTTPS vers HTTP (lisible et modifiable en route)
#if DEBUG_RESEAU
        Serial.println("[HTTP] redirection vers HTTP refusee");
#endif
        return "";
      }
      s = l.startsWith("https://");
      l = l.substring(s ? 8 : 7);
      int b = l.indexOf('/');
      hote = b < 0 ? l : l.substring(0, b);
      ch = b < 0 ? String("/") : l.substring(b);
      bool ok = hote.length() > 0 && hote.length() <= 253;   // nom d'hote seulement : rien qui puisse
      for (unsigned i = 0; ok && i < hote.length(); i++) {    // passer dans une commande AT
        char k = hote[i];
        ok = isalnum((unsigned char)k) || k == '.' || k == '-' || k == ':';
      }
      for (unsigned i = 0; ok && i < ch.length(); i++) ok = ch[i] > ' ' && ch[i] != '"' && ch[i] < 127;
      if (!ok) {
#if DEBUG_RESEAU
        Serial.println("[HTTP] redirection vers une adresse invalide : refusee");
#endif
        return "";
      }
    } else if (l.startsWith("/")) ch = l;
    else return r;
#if DEBUG_RESEAU
    Serial.printf("[HTTP] redirection %d vers %s%s%s\n", c, s ? "https://" : "http://", hote.c_str(), cheminMasque(ch).c_str());
#endif
  }
  return "";
}

String httpGet1(const char *hotePort, const String &chemin, bool ssl, size_t maxi) {
  dernierCodeHttp = 0;
  dernierLieu = "";
  String h = hotePort;
  int dp = h.indexOf(':');
  uint16_t port = dp > 0 ? (uint16_t)h.substring(dp + 1).toInt() : (ssl ? 443 : 80);
  if (dp > 0) h = h.substring(0, dp);
  const char *hote = h.c_str();
  if (!wifiOk) return "";
  battementCoeur1 = millis();      // coeur 1 vivant (surveille par le coeur 0)
  libererLiens();
  // en-tetes calques sur ceux de curl, que les pare-feux des sites laissent passer
  String req = String("GET ") + chemin + (ssl ? " HTTP/1.1\r\n" : " HTTP/1.0\r\n")
             + "Host: " + hotePort + "\r\n"
             // Sites en HTTPS : exactement ce qui passe avec curl depuis un PC. Se dire Chrome sans en etre un
             // (la connexion du module ne ressemble pas a celle d'un navigateur) vaut un 429 chez Yahoo.
             + (ssl ? "User-Agent: Mozilla/5.0\r\n" : "User-Agent: curl/8.5.0\r\n")
             + "Accept: */*\r\n"
             + "Connection: close\r\n\r\n";
  String corps;
#if DEBUG_RESEAU
  Serial.printf("[%lus] connexion %s%s%s ...\n", millis() / 1000, ssl ? "https://" : "http://", hote, cheminMasque(chemin).c_str());
#endif
  if (ssl) {
    WiFiSSLClient c;
    if (!c.connect(hote, port)) {
#if DEBUG_RESEAU
      Serial.printf("[HTTPS] %s : connexion impossible\n", hote);
#endif
      return "";
    }
    c.write((const uint8_t *)req.c_str(), req.length());
    c.flush();
    corps = lireReponse(c, maxi);
  } else {
    WiFiClient c;
    if (!c.connect(hote, port)) {
#if DEBUG_RESEAU
      Serial.printf("[HTTP] %s : connexion impossible\n", hote);
#endif
      return "";
    }
    c.write((const uint8_t *)req.c_str(), req.length());
    c.flush();
    corps = lireReponse(c, maxi);
  }
#if DEBUG_RESEAU
  Serial.printf("[HTTP%s] %s : %u octets\n", ssl ? "S" : "", hote, corps.length());
#endif
  return corps;
}

// ======================= Lecture JSON minimale =======================

// Valeur numerique apres "cle": (null ou absente -> INCONNU)
float jsonNombre(const String &s, const char *cle, int depuis = 0) {
  String motif = String("\"") + cle + "\":";
  int i = s.indexOf(motif, depuis);
  if (i < 0) return INCONNU;
  i += motif.length();
  while (i < (int)s.length() && s[i] == ' ') i++;
  if (s.startsWith("null", i)) return INCONNU;
  return s.substring(i, i + 16).toFloat();
}

// Chaine apres "cle":"..."
String jsonTexte(const String &s, const char *cle, int depuis = 0) {
  String motif = String("\"") + cle + "\":\"";
  int i = s.indexOf(motif, depuis);
  if (i < 0) return "";
  i += motif.length();
  int j = s.indexOf('"', i);
  return j < 0 ? "" : s.substring(i, j);
}

// Tableau apres "cle":[a,b,c] (nombres ou chaines) ; renvoie le nombre d'elements lus
int jsonTableau(const String &s, const char *cle, String *sortie, int maxi, int depuis = 0) {
  String motif = String("\"") + cle + "\":[";
  int i = s.indexOf(motif, depuis);
  if (i < 0) return 0;
  i += motif.length();
  int fin = s.indexOf(']', i);
  if (fin < 0) return 0;
  int n = 0;
  while (i < fin && n < maxi) {
    int v = s.indexOf(',', i);
    if (v < 0 || v > fin) v = fin;
    String e = s.substring(i, v);
    e.trim();
    e.replace("\"", "");
    sortie[n++] = e;
    i = v + 1;
  }
  return n;
}

// ======================= Sources (coeur 1) =======================
// Chaque lecture prepare une copie locale, puis la publie d'un coup sous verrou.

void lireStation() {
  if (strlen(STATION_IP) == 0 || strchr(STATION_IP, 'x')) return;
  String j = httpGet(STATION_IP, "/json", false, 1024);
  if (!j.length()) return;
  Station s;
  s.temp = jsonNombre(j, "temperature");
  s.hum = jsonNombre(j, "humidity");
  s.pres = jsonNombre(j, "pressure_sea");
  if (!connu(s.pres)) s.pres = jsonNombre(j, "pressure");
  s.tendance = jsonNombre(j, "trend");
  s.prevision = jsonTexte(j, "forecast");
  s.tLu = millis();
  Verrou v;
  station = s;
  versionDonnees++;
}

void lireMeteo() {
  String chemin = String("/v1/forecast?latitude=") + LATITUDE + "&longitude=" + LONGITUDE
                + "&current=temperature_2m,weather_code"
                + "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_sum,sunrise,sunset"
                + "&forecast_days=" + NB_JOURS + "&timezone=Europe%2FParis";
  // pas de repli automatique en HTTP : il suffirait de bloquer le HTTPS pour obtenir des reponses en clair
  String j = httpGet("api.open-meteo.com", chemin, METEO_SSL, 3072);
  if (!j.length()) return;
  Meteo m = meteo;                                   // seul le coeur 1 ecrit meteo : lecture sans verrou
  int cur = j.indexOf("\"current\":{");
  if (cur >= 0) {
    m.tempNow = jsonNombre(j, "temperature_2m", cur);
    float c = jsonNombre(j, "weather_code", cur);
    m.codeNow = connu(c) ? (int)c : -1;
  }
  int d = j.indexOf("\"daily\":{");
  if (d >= 0) {
    String t[NB_JOURS];
    int n = jsonTableau(j, "time", m.date, NB_JOURS, d);
    for (int i = 0; i < n; i++) if (!dateValide(m.date[i])) { n = i; break; }   // date malformee : on s'arrete la
    jsonTableau(j, "weather_code", t, NB_JOURS, d);
    for (int i = 0; i < n; i++) m.code[i] = t[i].length() ? t[i].toInt() : -1;
    jsonTableau(j, "temperature_2m_max", t, NB_JOURS, d);
    for (int i = 0; i < n; i++) m.tmax[i] = (t[i].length() && t[i] != "null") ? t[i].toFloat() : INCONNU;
    // lever et coucher du soleil du jour : "2026-11-15T08:12"
    jsonTableau(j, "sunrise", t, NB_JOURS, d);
    if (n) m.lever = minutesIso(t[0]);
    jsonTableau(j, "sunset", t, NB_JOURS, d);
    if (n) m.coucher = minutesIso(t[0]);
    jsonTableau(j, "temperature_2m_min", t, NB_JOURS, d);
    for (int i = 0; i < n; i++) m.tmin[i] = (t[i].length() && t[i] != "null") ? t[i].toFloat() : INCONNU;
    jsonTableau(j, "precipitation_sum", t, NB_JOURS, d);
    for (int i = 0; i < n; i++) m.pluie[i] = (t[i].length() && t[i] != "null") ? t[i].toFloat() : INCONNU;
    m.nb = n;
  }
  m.tLu = millis();
  Verrou v;
  meteo = m;
  versionDonnees++;
}

// Liste "a,b,c" -> tableau
int decouper(const char *liste, String *sortie, int maxi) {
  String s = liste;
  int n = 0, i = 0;
  while (n < maxi && i <= (int)s.length()) {
    int v = s.indexOf(',', i);
    if (v < 0) v = s.length();
    String e = s.substring(i, v);
    e.trim();
    if (e.length()) sortie[n++] = e;
    i = v + 1;
  }
  return n;
}

int indiceSymbole(const String &s) {
  for (int i = 0; i < nbValeurs; i++) if (valeurs[i].symbole.equalsIgnoreCase(s)) return i;
  return -1;
}

bool estCalculee(int i) { return valeurs[i].symbole.indexOf('/') > 0; }

void preparerValeurs() {
  String codes[NB_VALEURS_MAX], noms[NB_VALEURS_MAX];
  nbValeurs = decouper(BOURSE_CODES, codes, NB_VALEURS_MAX);
  int nn = decouper(BOURSE_NOMS, noms, NB_VALEURS_MAX);
  for (int i = 0; i < nbValeurs; i++) {
    // "AI.PA|AIR LIQ" : symbole interroge | code affiche sur le bandeau ; "AAPL" : les deux
    int bar = codes[i].indexOf('|');
    valeurs[i].symbole = bar < 0 ? codes[i] : codes[i].substring(0, bar);
    valeurs[i].symbole.trim();
    valeurs[i].code = bar < 0 ? codes[i] : codes[i].substring(bar + 1);
    valeurs[i].code.trim();
    valeurs[i].code.toUpperCase();
    valeurs[i].code = valeurs[i].code.substring(0, 8);
    valeurs[i].nom = i < nn ? noms[i] : valeurs[i].code;
  }
  if (AVEC_RELAIS) { nbValeurs = 0; return; }       // la liste vient du relais
  // EN_USD : le taux euro-dollar sert a convertir les cours en euros ; ajoute en fin de liste s'il manque
  if (EN_USD && viaYahoo() && nbValeurs && nbValeurs < NB_VALEURS_MAX && indiceSymbole("EURUSD=X") < 0) {
    Valeur &v = valeurs[nbValeurs++];
    v.symbole = "EURUSD=X"; v.code = "EUR/USD"; v.nom = "Euro / dollar";
  }
  // "GC=F/SI=F" : rapport de deux valeurs de la liste (ici or / argent), sans requete
  for (int i = 0; i < nbValeurs; i++) {
    int sl = valeurs[i].symbole.indexOf('/');
    if (sl <= 0) continue;
    valeurs[i].ratioA = indiceSymbole(valeurs[i].symbole.substring(0, sl));
    valeurs[i].ratioB = indiceSymbole(valeurs[i].symbole.substring(sl + 1));
    if (valeurs[i].ratioA < 0 || valeurs[i].ratioB < 0) {
      valeurs[i].inconnue = true;
      Serial.printf("[BOURSE] %s : les deux symboles doivent aussi etre dans BOURSE_CODES\n", valeurs[i].symbole.c_str());
    }
  }
}

// Recalcule les rapports (or/argent...) et les conversions en dollars. Appele sous verrou.
void recalculerDerivees() {
  int ie = EN_USD ? indiceSymbole("EURUSD=X") : -1;
  float fx = ie >= 0 ? valeurs[ie].coursBrut : INCONNU, fxV = ie >= 0 ? valeurs[ie].veilleBrute : INCONNU;
  for (int i = 0; i < nbValeurs; i++) {
    Valeur &v = valeurs[i];
    if (!v.enEuros || estCalculee(i)) continue;
    if (!connu(fx) || !connu(v.coursBrut)) { v.cours = INCONNU; continue; }    // en attente du taux
    v.cours = v.coursBrut * fx;
    v.veille = connu(v.veilleBrute) && connu(fxV) ? v.veilleBrute * fxV : INCONNU;
    v.var = connu(v.veille) && v.veille > 0 ? (v.cours - v.veille) / v.veille * 100.0f : INCONNU;
  }
  for (int i = 0; i < nbValeurs; i++) {
    Valeur &v = valeurs[i];
    if (v.ratioA < 0 || v.ratioB < 0) continue;
    Valeur &a = valeurs[v.ratioA], &b = valeurs[v.ratioB];
    if (!connu(a.coursBrut) || !connu(b.coursBrut) || b.coursBrut <= 0) continue;
    v.cours = a.coursBrut / b.coursBrut;
    v.veille = connu(a.veilleBrute) && connu(b.veilleBrute) && b.veilleBrute > 0 ? a.veilleBrute / b.veilleBrute : INCONNU;
    v.var = connu(v.veille) && v.veille > 0 ? (v.cours - v.veille) / v.veille * 100.0f : INCONNU;
    v.inconnue = false;
    v.tLu = a.tLu < b.tLu ? a.tLu : b.tLu;
  }
}

// Symbole -> morceau d'URL : ^ & espace et autres caracteres speciaux en %XX (une faute de frappe dans
// BOURSE_CODES ne peut pas casser ou detourner la requete)
String encoderUrl(const String &s) {
  String r;
  for (unsigned i = 0; i < s.length(); i++) {
    char c = s[i];
    if (isalnum((unsigned char)c) || c == '.' || c == '-' || c == '_' || c == '=') r += c;
    else { char b[4]; snprintf(b, sizeof b, "%%%02X", (uint8_t)c); r += b; }
  }
  return r;
}

bool viaYahoo() { return strlen(FINNHUB_KEY) == 0; }   // sans cle Finnhub : Yahoo Finance en direct

// Numero du jour local, pour n'animer qu'une fois par jour et par valeur (0 si l'heure est inconnue)
long jourLocal() {
  unsigned long l = maintenantLocal();
  return l ? (long)(l / 86400UL) : 0;
}

void pousserAlerte(int i) {          // appele sous verrou
  for (int k = 0; k < nbAlertes; k++) if (fileAlertes[k] == i) return;
  if (nbAlertes < NB_VALEURS_MAX) fileAlertes[nbAlertes++] = i;
}

// Une valeur par appel, chacune son tour, sur Yahoo Finance (sans cle) ou Finnhub (avec cle).
// Yahoo /v8/finance/chart/AI.PA?range=1d&interval=1d : on ne lit que le debut, la partie "meta" :
//   {"chart":{"result":[{"meta":{"currency":"EUR","symbol":"AI.PA",...,"regularMarketTime":1794588000,
//    ...,"regularMarketPrice":171.2,...,"chartPreviousClose":172.0,"previousClose":172.0,...
//   Symbole inconnu : HTTP 404 et "result":null.
// Finnhub /api/v1/quote :
//   {"c":232.8,"d":1.3,"dp":0.5615,"h":233.2,"l":230.1,"o":231.5,"pc":231.5,"t":1794600000}
//   c : dernier cours, dp : variation en % depuis la cloture de la veille (pc).
//   Code inconnu : tout a 0. Cle absente ou fausse : HTTP 401 ou 403. Trop de requetes : 429.
int echecsBourse = 0;
unsigned long pauseBourse = 0;       // millis() jusqu'auquel on ne retente pas

void mettreEnPause(unsigned long ms) { pauseBourse = millis() + ms; if (!pauseBourse) pauseBourse = 1; }

void lireBourseSuivante() {
  static int prochaine = -1;
  if (!nbValeurs) return;
  if (prochaine < 0) {                              // EN_USD : le taux euro-dollar d'abord
    prochaine = EN_USD ? indiceSymbole("EURUSD=X") : 0;
    if (prochaine < 0) prochaine = 0;
  }
  if (pauseBourse && (long)(millis() - pauseBourse) < 0) return;
  pauseBourse = 0;
  int i = prochaine;
  for (int k = 0; k < nbValeurs && estCalculee(i); k++) i = (i + 1) % nbValeurs;   // les rapports ne se lisent pas
  if (estCalculee(i)) return;
  prochaine = (i + 1) % nbValeurs;
  bool yahoo = viaYahoo();
  const char *hote = yahoo ? "query1.finance.yahoo.com" : "finnhub.io";
  String sym = encoderUrl(valeurs[i].symbole);
  String j;
  if (yahoo) {
    j = httpGet(hote, String("/v8/finance/chart/") + sym + "?range=1d&interval=1d", true, 4096);
  } else {
    String cle = FINNHUB_KEY;
    cle.trim();                                     // une espace collee avec la cle suffit a la faire refuser
    j = httpGet(hote, String("/api/v1/quote?symbol=") + sym + "&token=" + cle, true, 2048);
  }
  if (!j.length() && yahoo && dernierCodeHttp == 404) {
    { Verrou v; valeurs[i].inconnue = true; versionDonnees++; }   // symbole inconnu de Yahoo
#if DEBUG_RESEAU
    Serial.printf("[BOURSE] %s : symbole inconnu de Yahoo, a verifier sur finance.yahoo.com\n", valeurs[i].symbole.c_str());
#endif
    return;
  }
  if (!j.length() && (dernierCodeHttp == 403 || (yahoo && dernierCodeHttp == 401)) &&
      (yahoo || !dernierCorpsErreur.startsWith("{"))) {
    // 403 en page HTML (ou refus de Yahoo) : c'est le pare-feu du site qui bloque la requete
    { Verrou v; bourseEtat = BOURSE_BLOQUEE; versionDonnees++; }
    mettreEnPause(600000UL);
#if DEBUG_RESEAU
    Serial.printf("[BOURSE] requete bloquee par %s (code %d) : nouvel essai dans 10 min\n", hote, dernierCodeHttp);
#endif
    return;
  }
  if (!j.length() && dernierCodeHttp == 403) {
    // 403 en JSON : la cle est bonne, mais ce code n'est pas dans l'offre gratuite (valeur hors Etats-Unis, indice...)
    Verrou v;
    valeurs[i].horsOffre = true;
    bourseEtat = BOURSE_OK;
    versionDonnees++;
#if DEBUG_RESEAU
    Serial.printf("[BOURSE] %s : non couvert par l'offre gratuite de Finnhub, a retirer de BOURSE_CODES\n", valeurs[i].code.c_str());
#endif
    return;
  }
  if (!j.length() && WiFi.status() != WL_CONNECTED) return;     // coupure du Wi-Fi : pas un echec de la bourse
  if (!j.length()) {
    int etat = bourseEtat;
    if (dernierCodeHttp == 401) {
      etat = BOURSE_CLE_REFUSEE; mettreEnPause(1800000UL);
#if DEBUG_RESEAU
      Serial.println("[BOURSE] cle Finnhub refusee : verifie FINNHUB_KEY dans config.h");
#endif
    } else if (dernierCodeHttp == 429) {
      mettreEnPause(60000UL);                       // quota depasse : une minute de repos
    } else if (++echecsBourse >= 3) {
      etat = BOURSE_INJOIGNABLE; echecsBourse = 0; mettreEnPause(600000UL);
#if DEBUG_RESEAU
      Serial.println("[BOURSE] 3 echecs d'affilee : pause de 10 min");
#endif
    }
    if (etat != bourseEtat) { Verrou v; bourseEtat = etat; versionDonnees++; }
    return;
  }
  echecsBourse = 0;
  float c, dp, pc, tc;
  bool euros = false;
  if (yahoo) {
    // indices (^FCHI) en points : jamais convertis
    euros = EN_USD && jsonTexte(j, "currency") == "EUR" && !valeurs[i].symbole.startsWith("^");
    c = jsonNombre(j, "regularMarketPrice");
    pc = jsonNombre(j, "previousClose");
    if (!connu(pc)) pc = jsonNombre(j, "chartPreviousClose");
    tc = jsonNombre(j, "regularMarketTime");
    dp = INCONNU;                                   // calculee plus bas a partir de la veille
  } else {
    c = jsonNombre(j, "c"); dp = jsonNombre(j, "dp"); pc = jsonNombre(j, "pc"); tc = jsonNombre(j, "t");
  }
  // jour de la seance cotee (et non le jour courant) : le week-end, la hausse du vendredi ne rejoue pas
  long jour = connu(tc) && tc > 1e9f ? (long)(tc / 86400.0f) : jourLocal();
  Verrou v;
  bourseEtat = BOURSE_OK;
  Valeur &val = valeurs[i];
  if (!connu(c) || c <= 0) {
    val.inconnue = true;
  } else {
    val.inconnue = false;
    val.horsOffre = false;
    val.coursBrut = c;
    val.veilleBrute = pc;
    val.enEuros = euros;
    val.cours = c;
    val.veille = pc;
    if (!connu(dp) && connu(pc) && pc > 0) dp = (c - pc) / pc * 100.0f;
    val.var = dp;
    val.tLu = millis();
    recalculerDerivees();                           // dollars, or/argent
    dp = val.var;
    if (connu(dp) && fabsf(dp) >= SEUIL_ALERTE && val.jourAlerte != jour) {
      val.jourAlerte = jour;
      pousserAlerte(i);
#if DEBUG_RESEAU
      Serial.printf("[BOURSE] %s %+.2f %% : animation\n", val.code.c_str(), dp);
#endif
    }
  }
  versionDonnees++;
}

// Relais bourse : toutes les valeurs en une requete, liste et noms compris. Reponse :
//   {"maj":1794600000,"valeurs":[{"code":"CAC40","nom":"CAC 40","cours":7712.4,"var":0.62,"veille":7664.9,"t":1794588000},...]}
//   cours, var et veille valent null tant que le relais n'a rien lu pour cette valeur.
void lireBourseRelais() {
  String j = httpGet(BOURSE_RELAIS, "/bourse", false, 4096);
  if (!j.length() && WiFi.status() != WL_CONNECTED) return;
  if (!j.length()) {
    if (++echecsBourse >= 3 && bourseEtat != BOURSE_INJOIGNABLE) {
      Verrou v; bourseEtat = BOURSE_INJOIGNABLE; versionDonnees++;
#if DEBUG_RESEAU
      Serial.println("[BOURSE] relais injoignable : verifie BOURSE_RELAIS dans config.h et que le relais tourne");
#endif
    }
    return;
  }
  echecsBourse = 0;
  static Valeur nouv[NB_VALEURS_MAX];               // static : la pile du coeur 1 est petite
  static long jourCote[NB_VALEURS_MAX];
  for (int k = 0; k < NB_VALEURS_MAX; k++) nouv[k] = Valeur();
  int n = 0, i = 0;
  while (n < NB_VALEURS_MAX && (i = j.indexOf("{\"code\":\"", i)) >= 0) {
    Valeur &v = nouv[n];
    v.code = jsonTexte(j, "code", i);
    v.nom = jsonTexte(j, "nom", i);
    v.cours = jsonNombre(j, "cours", i);
    v.var = jsonNombre(j, "var", i);
    v.veille = jsonNombre(j, "veille", i);
    float tc = jsonNombre(j, "t", i);
    jourCote[n] = connu(tc) && tc > 1e9f ? (long)(tc / 86400.0f) : jourLocal();
    if (connu(v.cours)) v.tLu = millis();
    i += 9;
    n++;
  }
  Verrou verrou;
  if (n != nbValeurs) nbAlertes = 0;                    // liste changee : les indices en attente ne valent plus
  for (int k = 0; k < n; k++) {
    for (int a = 0; a < nbValeurs; a++)                 // garde la memoire des animations deja jouees
      if (valeurs[a].code == nouv[k].code) { nouv[k].jourAlerte = valeurs[a].jourAlerte; break; }
  }
  for (int k = 0; k < n; k++) {
    valeurs[k] = nouv[k];
    Valeur &v = valeurs[k];
    if (connu(v.var) && fabsf(v.var) >= SEUIL_ALERTE && v.jourAlerte != jourCote[k]) {
      v.jourAlerte = jourCote[k];
      pousserAlerte(k);
#if DEBUG_RESEAU
      Serial.printf("[BOURSE] %s %+.2f %% : animation\n", v.code.c_str(), v.var);
#endif
    }
  }
  nbValeurs = n;
  bourseEtat = BOURSE_OK;
  versionDonnees++;
}

// Titres de l'actualite : on lit le debut du flux RSS (les premiers <item>) et on garde leurs <title>.
String pourLed(const String &s);
String decoderEntites(const String &s);

String nettoyerTitre(String s) {
  s.replace("<![CDATA[", ""); s.replace("]]>", "");
  s = decoderEntites(decoderEntites(s));              // deux fois : certains flux encodent "&amp;#039;"
  s = pourLed(s);
  s.trim();
  while (s.indexOf("  ") >= 0) s.replace("  ", " ");
  if (s.length() > 150) s = s.substring(0, 147) + "...";
  return s;
}

// Google Actualites : chaque titre finit par " - Source" (" - Reuters") : garde, mais en plus court
String sansSourceLongue(String s) {
  int k = s.lastIndexOf(" - ");
  if (k > 20 && (int)s.length() - k > 28) s = s.substring(0, k);   // source au nom tres long : retiree
  return s;
}

int lireTitres(const char *hote, const char *chemin, String *t) {
  if (!strlen(hote)) return 0;
  // Google : 1,5 a 3 Ko par article (resume et liens compris) ; 30 Ko couvrent les 6 premiers
  String j = httpGet(hote, chemin, true, 30000);
  int n = 0, i = j.indexOf("<item");
  while (i >= 0 && n < NB_INFOS_FLUX) {
    int a = j.indexOf("<title>", i), b = a < 0 ? -1 : j.indexOf("</title>", a);
    if (a < 0 || b < 0) break;                       // titre coupe par la limite de lecture
    String x = nettoyerTitre(sansSourceLongue(j.substring(a + 7, b)));
    if (x.length()) t[n++] = x;
    i = j.indexOf("<item", b);
  }
#if DEBUG_RESEAU
  Serial.printf("[INFOS] %s : %d titres\n", hote, n);
#endif
  return n;
}

// Les deux flux, chacun gardant ses titres precedents s'il ne repond pas ; infos[] : Google puis franceinfo
String titresFlux[2][NB_INFOS_FLUX];
int nbTitresFlux[2] = { 0, 0 };

void lireInfos() {
  static String t[NB_INFOS_FLUX];                    // static : la pile du coeur 1 est petite
  const char *hotes[2] = { INFOS_HOTE, INFOS2_HOTE }, *chemins[2] = { INFOS_CHEMIN, INFOS2_CHEMIN };
  bool change = false;
  for (int f = 0; f < 2; f++) {
    if (f && WiFi.status() != WL_CONNECTED) break;
    int n = lireTitres(hotes[f], chemins[f], t);
    if (!n) continue;
    Verrou v;                                       // le coeur 0 lit nbTitresFlux pour les couleurs
    for (int k = 0; k < n; k++) titresFlux[f][k] = t[k];
    nbTitresFlux[f] = n;
    change = true;
  }
  if (!change) return;
  Verrou v;
  nbInfos = 0;
  for (int f = 0; f < 2; f++)
    for (int k = 0; k < nbTitresFlux[f] && nbInfos < NB_INFOS; k++) infos[nbInfos++] = titresFlux[f][k];
  versionDonnees++;
}

// ======================= Texte =======================

const char *JOURS[] = { "Dimanche", "Lundi", "Mardi", "Mercredi", "Jeudi", "Vendredi", "Samedi" };
const char *JOURS_C[] = { "Dim.", "Lun.", "Mar.", "Mer.", "Jeu.", "Ven.", "Sam." };
const char *JOURS_LED[] = { "DIM", "LUN", "MAR", "MER", "JEU", "VEN", "SAM" };
const char *MOIS[] = { "janvier", "fevrier", "mars", "avril", "mai", "juin", "juillet", "aout",
                       "septembre", "octobre", "novembre", "decembre" };
const char *MOIS_LED[] = { "JAN", "FEV", "MARS", "AVR", "MAI", "JUIN", "JUIL", "AOUT", "SEPT", "OCT", "NOV", "DEC" };

String nombre(float v, int dec) {
  if (!connu(v)) return "--";
  String s = String(v, dec);
  s.replace(".", ",");
  return s;
}

// Variation avec son signe : "+6,24 %"
String pourcent(float v, int dec = 2) {
  return String(v >= 0 ? "+" : "") + nombre(v, dec) + " %";
}

// Texte -> majuscules ASCII pour le panneau a LED. Accepte l'UTF-8 (1 a 4 octets) et, pour un octet qui
// n'en est pas, le Latin-1 / Windows-1252. Chaque caractere est translittere : E accent -> E, oe -> OE,
// apostrophes et guillemets typographiques -> ' et ", euro -> EUR... ; ce qui n'a pas d'equivalent disparait.
const char *translit(uint32_t cp) {
  static char un[2] = { 0, 0 };
  if (cp >= 0x20 && cp < 0x7F) { un[0] = (char)toupper((int)cp); return un; }
  if (cp >= 0xC0 && cp <= 0xFF) {
    static const char *const L1[64] = {
      "A", "A", "A", "A", "A", "A", "AE", "C", "E", "E", "E", "E", "I", "I", "I", "I",
      "D", "N", "O", "O", "O", "O", "O", "X", "O", "U", "U", "U", "U", "Y", "", "SS",
      "A", "A", "A", "A", "A", "A", "AE", "C", "E", "E", "E", "E", "I", "I", "I", "I",
      "D", "N", "O", "O", "O", "O", "O", "/", "O", "U", "U", "U", "U", "Y", "", "Y" };
    return L1[cp - 0xC0];
  }
  switch (cp) {
    case 0x09: case 0x0A: case 0x0D: case 0xA0: case 0x2002: case 0x2003: case 0x2009: case 0x202F: return " ";
    case 0xAB: case 0xBB: case 0x201C: case 0x201D: case 0x201E: return "\"";
    case 0xB0: return "\x01";                                       // degre
    case 0xB2: return "2";
    case 0xB3: return "3";
    case 0xB7: case 0x2022: return ".";
    case 0xA9: return "(C)";
    case 0xAE: return "(R)";
    case 0x152: case 0x153: return "OE";
    case 0x160: case 0x161: return "S";
    case 0x178: return "Y";
    case 0x17D: case 0x17E: return "Z";
    case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2015: case 0x2212: return "-";
    case 0x2018: case 0x2019: case 0x201A: case 0x2032: case 0x02BC: return "'";
    case 0x2026: return "...";
    case 0x20AC: return "EUR";
    case 0x2122: return "TM";
    default: return "";                                             // emoji, autres alphabets...
  }
}

// Windows-1252 : les octets 0x80-0x9F isoles valent des signes typographiques
uint32_t depuis1252(uint8_t c) {
  static const uint16_t T[32] = { 0x20AC, 0, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0, 0x17D, 0,
                                  0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0, 0x17E, 0x178 };
  return (c >= 0x80 && c < 0xA0) ? T[c - 0x80] : c;
}

String pourLed(const String &s) {
  String r;
  r.reserve(s.length());
  unsigned n = s.length();
  auto suite = [&](unsigned k) { return k < n && (((uint8_t)s[k]) & 0xC0) == 0x80; };
  for (unsigned i = 0; i < n;) {
    uint8_t c = (uint8_t)s[i];
    uint32_t cp;
    if (c < 0x80) { cp = c; i += 1; }
    else if ((c & 0xE0) == 0xC0 && c >= 0xC2 && suite(i + 1)) { cp = ((c & 0x1F) << 6) | ((uint8_t)s[i + 1] & 0x3F); i += 2; }
    else if ((c & 0xF0) == 0xE0 && suite(i + 1) && suite(i + 2)) {
      cp = ((c & 0x0F) << 12) | (((uint8_t)s[i + 1] & 0x3F) << 6) | ((uint8_t)s[i + 2] & 0x3F); i += 3;
    } else if ((c & 0xF8) == 0xF0 && suite(i + 1) && suite(i + 2) && suite(i + 3)) { cp = 0x1F600; i += 4; }   // emoji : ignore
    else { cp = depuis1252(c); i += 1; }                            // octet isole : Latin-1 / Windows-1252
    r += translit(cp);
  }
  return r;
}

// Entites HTML : &#233; &#xE9; &eacute; &rsquo;... -> caracteres UTF-8 (pourLed fait la suite)
String utf8(uint32_t cp) {
  String r;
  if (cp < 0x80) r += (char)cp;
  else if (cp < 0x800) { r += (char)(0xC0 | (cp >> 6)); r += (char)(0x80 | (cp & 0x3F)); }
  else if (cp < 0x10000) { r += (char)(0xE0 | (cp >> 12)); r += (char)(0x80 | ((cp >> 6) & 0x3F)); r += (char)(0x80 | (cp & 0x3F)); }
  return r;
}

String decoderEntites(const String &s) {
  static const struct { const char *nom; uint16_t cp; } NOMS[] = {
    { "amp", '&' }, { "quot", '"' }, { "apos", '\'' }, { "lt", '<' }, { "gt", '>' }, { "nbsp", 0xA0 },
    { "eacute", 0xE9 }, { "egrave", 0xE8 }, { "ecirc", 0xEA }, { "euml", 0xEB }, { "agrave", 0xE0 }, { "acirc", 0xE2 },
    { "auml", 0xE4 }, { "ccedil", 0xE7 }, { "icirc", 0xEE }, { "iuml", 0xEF }, { "ocirc", 0xF4 }, { "ouml", 0xF6 },
    { "ugrave", 0xF9 }, { "ucirc", 0xFB }, { "uuml", 0xFC }, { "Eacute", 0xC9 }, { "Egrave", 0xC8 }, { "Agrave", 0xC0 },
    { "Ccedil", 0xC7 }, { "oelig", 0x153 }, { "OElig", 0x152 }, { "rsquo", 0x2019 }, { "lsquo", 0x2018 },
    { "ldquo", 0x201C }, { "rdquo", 0x201D }, { "laquo", 0xAB }, { "raquo", 0xBB }, { "hellip", 0x2026 },
    { "ndash", 0x2013 }, { "mdash", 0x2014 }, { "euro", 0x20AC }, { "deg", 0xB0 }, { "middot", 0xB7 }, { "thinsp", 0x2009 },
  };
  String r;
  r.reserve(s.length());
  for (unsigned i = 0; i < s.length(); i++) {
    int fin = s[i] == '&' ? s.indexOf(';', i) : -1;
    if (fin > (int)i + 1 && fin - (int)i <= 9) {
      String e = s.substring(i + 1, fin);
      int32_t cp = -1;
      if (e.startsWith("#x") || e.startsWith("#X")) cp = strtol(e.c_str() + 2, nullptr, 16);
      else if (e.startsWith("#")) cp = strtol(e.c_str() + 1, nullptr, 10);
      else for (auto &n : NOMS) if (e == n.nom) { cp = n.cp; break; }
      if (cp > 0) { r += utf8((uint32_t)cp); i = fin; continue; }
    }
    r += s[i];
  }
  return r;
}

// ======================= Police a LED (5 x 8) =======================
// Police 5x7 d'origine Adafruit GFX (licence BSD), une colonne par octet, bit 0 en haut.
// Caracteres speciaux : 1 degre, 2 fleche haut, 3 fleche bas, 4 losange.

const uint8_t POLICE[95][5] = {
  0x00, 0x00, 0x00, 0x00, 0x00,   //  
  0x00, 0x00, 0x5F, 0x00, 0x00,   // !
  0x00, 0x07, 0x00, 0x07, 0x00,   // "
  0x14, 0x7F, 0x14, 0x7F, 0x14,   // #
  0x24, 0x2A, 0x7F, 0x2A, 0x12,   // $
  0x23, 0x13, 0x08, 0x64, 0x62,   // %
  0x36, 0x49, 0x56, 0x20, 0x50,   // &
  0x00, 0x08, 0x07, 0x03, 0x00,   // '
  0x00, 0x1C, 0x22, 0x41, 0x00,   // (
  0x00, 0x41, 0x22, 0x1C, 0x00,   // )
  0x2A, 0x1C, 0x7F, 0x1C, 0x2A,   // *
  0x08, 0x08, 0x3E, 0x08, 0x08,   // +
  0x00, 0x80, 0x70, 0x30, 0x00,   // ,
  0x08, 0x08, 0x08, 0x08, 0x08,   // -
  0x00, 0x00, 0x60, 0x60, 0x00,   // .
  0x20, 0x10, 0x08, 0x04, 0x02,   // /
  0x3E, 0x51, 0x49, 0x45, 0x3E,   // 0
  0x00, 0x42, 0x7F, 0x40, 0x00,   // 1
  0x72, 0x49, 0x49, 0x49, 0x46,   // 2
  0x21, 0x41, 0x49, 0x4D, 0x33,   // 3
  0x18, 0x14, 0x12, 0x7F, 0x10,   // 4
  0x27, 0x45, 0x45, 0x45, 0x39,   // 5
  0x3C, 0x4A, 0x49, 0x49, 0x31,   // 6
  0x41, 0x21, 0x11, 0x09, 0x07,   // 7
  0x36, 0x49, 0x49, 0x49, 0x36,   // 8
  0x46, 0x49, 0x49, 0x29, 0x1E,   // 9
  0x00, 0x00, 0x14, 0x00, 0x00,   // :
  0x00, 0x40, 0x34, 0x00, 0x00,   // ;
  0x00, 0x08, 0x14, 0x22, 0x41,   // <
  0x14, 0x14, 0x14, 0x14, 0x14,   // =
  0x00, 0x41, 0x22, 0x14, 0x08,   // >
  0x02, 0x01, 0x59, 0x09, 0x06,   // ?
  0x3E, 0x41, 0x5D, 0x59, 0x4E,   // @
  0x7C, 0x12, 0x11, 0x12, 0x7C,   // A
  0x7F, 0x49, 0x49, 0x49, 0x36,   // B
  0x3E, 0x41, 0x41, 0x41, 0x22,   // C
  0x7F, 0x41, 0x41, 0x41, 0x3E,   // D
  0x7F, 0x49, 0x49, 0x49, 0x41,   // E
  0x7F, 0x09, 0x09, 0x09, 0x01,   // F
  0x3E, 0x41, 0x41, 0x51, 0x73,   // G
  0x7F, 0x08, 0x08, 0x08, 0x7F,   // H
  0x00, 0x41, 0x7F, 0x41, 0x00,   // I
  0x20, 0x40, 0x41, 0x3F, 0x01,   // J
  0x7F, 0x08, 0x14, 0x22, 0x41,   // K
  0x7F, 0x40, 0x40, 0x40, 0x40,   // L
  0x7F, 0x02, 0x1C, 0x02, 0x7F,   // M
  0x7F, 0x04, 0x08, 0x10, 0x7F,   // N
  0x3E, 0x41, 0x41, 0x41, 0x3E,   // O
  0x7F, 0x09, 0x09, 0x09, 0x06,   // P
  0x3E, 0x41, 0x51, 0x21, 0x5E,   // Q
  0x7F, 0x09, 0x19, 0x29, 0x46,   // R
  0x26, 0x49, 0x49, 0x49, 0x32,   // S
  0x03, 0x01, 0x7F, 0x01, 0x03,   // T
  0x3F, 0x40, 0x40, 0x40, 0x3F,   // U
  0x1F, 0x20, 0x40, 0x20, 0x1F,   // V
  0x3F, 0x40, 0x38, 0x40, 0x3F,   // W
  0x63, 0x14, 0x08, 0x14, 0x63,   // X
  0x03, 0x04, 0x78, 0x04, 0x03,   // Y
  0x61, 0x59, 0x49, 0x4D, 0x43,   // Z
  0x00, 0x7F, 0x41, 0x41, 0x41,   // [
  0x02, 0x04, 0x08, 0x10, 0x20,   // barre oblique inverse
  0x00, 0x41, 0x41, 0x41, 0x7F,   // ]
  0x04, 0x02, 0x01, 0x02, 0x04,   // ^
  0x40, 0x40, 0x40, 0x40, 0x40,   // _
  0x00, 0x03, 0x07, 0x08, 0x00,   // `
  0x20, 0x54, 0x54, 0x78, 0x40,   // a
  0x7F, 0x28, 0x44, 0x44, 0x38,   // b
  0x38, 0x44, 0x44, 0x44, 0x28,   // c
  0x38, 0x44, 0x44, 0x28, 0x7F,   // d
  0x38, 0x54, 0x54, 0x54, 0x18,   // e
  0x00, 0x08, 0x7E, 0x09, 0x02,   // f
  0x18, 0xA4, 0xA4, 0x9C, 0x78,   // g
  0x7F, 0x08, 0x04, 0x04, 0x78,   // h
  0x00, 0x44, 0x7D, 0x40, 0x00,   // i
  0x20, 0x40, 0x40, 0x3D, 0x00,   // j
  0x7F, 0x10, 0x28, 0x44, 0x00,   // k
  0x00, 0x41, 0x7F, 0x40, 0x00,   // l
  0x7C, 0x04, 0x78, 0x04, 0x78,   // m
  0x7C, 0x08, 0x04, 0x04, 0x78,   // n
  0x38, 0x44, 0x44, 0x44, 0x38,   // o
  0xFC, 0x18, 0x24, 0x24, 0x18,   // p
  0x18, 0x24, 0x24, 0x18, 0xFC,   // q
  0x7C, 0x08, 0x04, 0x04, 0x08,   // r
  0x48, 0x54, 0x54, 0x54, 0x24,   // s
  0x04, 0x04, 0x3F, 0x44, 0x24,   // t
  0x3C, 0x40, 0x40, 0x20, 0x7C,   // u
  0x1C, 0x20, 0x40, 0x20, 0x1C,   // v
  0x3C, 0x40, 0x30, 0x40, 0x3C,   // w
  0x44, 0x28, 0x10, 0x28, 0x44,   // x
  0x4C, 0x90, 0x90, 0x90, 0x7C,   // y
  0x44, 0x64, 0x54, 0x4C, 0x44,   // z
  0x00, 0x08, 0x36, 0x41, 0x00,   // {
  0x00, 0x00, 0x77, 0x00, 0x00,   // |
  0x00, 0x41, 0x36, 0x08, 0x00,   // }
  0x02, 0x01, 0x02, 0x04, 0x02,   // ~
};
const uint8_t SPECIAUX[5][5] = {
  { 0x00, 0x00, 0x00, 0x00, 0x00 },
  { 0x00, 0x06, 0x09, 0x09, 0x06 },   // degre
  { 0x08, 0x0C, 0x7E, 0x0C, 0x08 },   // fleche haut
  { 0x10, 0x30, 0x7E, 0x30, 0x10 },   // fleche bas
  { 0x10, 0x38, 0x7C, 0x38, 0x10 },   // losange
};
#define CAR_DEGRE   "\x01"
#define CAR_HAUT    "\x02"
#define CAR_BAS     "\x03"
#define CAR_LOSANGE "\x04"

const uint8_t *glyphe(char c) {
  uint8_t u = (uint8_t)c;
  if (u >= 1 && u <= 4) return SPECIAUX[u];
  if (u < 32 || u > 126) return POLICE[0];
  return POLICE[u - 32];
}

// Ajoute un texte au tampon de colonnes (5 colonnes par caractere + 1 d'espace). Renvoie le nouveau total.
int composer(const String &s, uint8_t teinte, uint8_t *bits, uint8_t *teintes, int n, int maxi) {
  for (unsigned i = 0; i < s.length(); i++) {
    const uint8_t *gl = glyphe(s[i]);
    for (int k = 0; k < 6 && n < maxi; k++, n++) {
      bits[n] = k < 5 ? gl[k] : 0;
      teintes[n] = teinte;
    }
  }
  return n;
}

int largeurLed(const String &s, int pas) { return s.length() ? (int)s.length() * 6 * pas - pas : 0; }

// Une LED : carre pour les petits pas, pastille arrondie au-dela
inline void led(int x, int y, int pas, uint16_t c) {
  if (pas >= 6)      g->fillRoundRect(x, y, pas - 1, pas - 1, (pas - 1) / 3, c);
  else if (pas >= 2) g->fillRect(x, y, pas - 1, pas - 1, c);
  else               g->drawPixel(x, y, c);
}

// Grille de LED de nbCols colonnes ; la colonne c affiche bits[(depuis + c) mod nb]
// (nb = 0 : tout eteint ; boucle = false : au-dela du tampon, eteint).
// decalage (0..8) : fait monter le contenu de quelques lignes, en faisant entrer 'suivant' par le bas.
void grilleLed(int x, int y, int nbCols, int pas, const uint8_t *bits, const uint8_t *teintes, int nb,
               int depuis, bool boucle, uint16_t eteint = C_LED_OFF,
               const uint8_t *suivant = nullptr, const uint8_t *teintesSuiv = nullptr, int nbSuiv = 0, int decalage = 0,
               int depuisSuiv = -100000) {
  // Le jour : fond beige uni, sans LED eteintes. Les petits textes (date, meteo, actualite) en traits
  // pleins (des points de 2 pixels separes se lisent mal sur fond clair), les grands en pastilles.
  bool jour = theme == &THEME_JOUR, petitJour = jour && pas <= 3;
  if (jour) g->fillRect(x, y, nbCols * pas, 8 * pas, C_PANNEAU);
  for (int c = 0; c < nbCols; c++) {
    int k = depuis + c;
    uint16_t b = 0; uint16_t coul = TEINTE[L_AMBRE], coulSuiv = coul;
    if (nb > 0) {
      if (boucle) k = ((k % nb) + nb) % nb;
      if (k >= 0 && k < nb) { b = bits[k]; coul = TEINTE[teintes[k]]; }
    }
    if (decalage > 0) {
      int ks = (depuisSuiv == -100000 ? depuis : depuisSuiv) + c;
      uint16_t bs = (suivant && ks >= 0 && ks < nbSuiv) ? suivant[ks] : 0;
      if (suivant && ks >= 0 && ks < nbSuiv) coulSuiv = TEINTE[teintesSuiv[ks]];
      b = (uint16_t)((b | (bs << 8)) >> decalage);
    }
    for (int r = 0; r < 8; r++) {
      bool allume = (b >> r) & 1;
      uint16_t teinteLigne = (decalage > 0 && r >= 8 - decalage) ? coulSuiv : coul;
      if (petitJour) {                                // jour, petit texte : traits pleins
        if (allume) g->fillRect(x + c * pas, y + r * pas, pas, pas, teinteLigne);
      } else if (jour) {                              // jour, grand texte : pastilles allumees seulement
        if (allume) led(x + c * pas, y + r * pas, pas, teinteLigne);
      } else if (allume || eteint != C_PANNEAU) led(x + c * pas, y + r * pas, pas, allume ? teinteLigne : eteint);
    }
  }
}

// Texte fixe dans une grille de nbCols colonnes, aligne a gauche (0), au centre (1) ou a droite (2)
#define MAX_COL_TXT 160
void ledTexte(const String &s, int x, int y, int nbCols, int pas, uint8_t teinte, int align = 0,
              uint16_t eteint = C_LED_OFF) {
  static uint8_t b[MAX_COL_TXT], t[MAX_COL_TXT];
  int n = composer(s, teinte, b, t, 0, MAX_COL_TXT);
  if (n > 0) n--;                                    // pas d'espace apres le dernier caractere
  int depuis = align == 0 ? 0 : align == 1 ? -(nbCols - n) / 2 : -(nbCols - n);
  grilleLed(x, y, nbCols, pas, b, t, n, depuis, false, eteint);
}

// ======================= Panneau de gare =======================

// Bandeau qui defile (zone du milieu)
#define MAX_COL_BANDEAU 4800          // une vingtaine de valeurs
uint8_t bandeauBits[MAX_COL_BANDEAU], bandeauTeintes[MAX_COL_BANDEAU];
int bandeauNb = 0, bandeauPx = 0;              // bandeauPx : position du defilement, en pixels
bool bandeauARefaire = true;

#define PAS_BANDEAU 8
#define X_BANDEAU   12
#define Y_BANDEAU   88
#define COLS_BANDEAU ((LARG - 2 * X_BANDEAU) / PAS_BANDEAU)

#define Y_HAUT      18
#define PAS_HEURE   7           // grosses LED de l'heure, comme celles du bandeau
#define PAS_PETIT   3
#define Y_BAS       176
#define PAS_BAS     3
#define COLS_BAS    ((LARG - 2 * X_BANDEAU) / PAS_BAS)

bool frais(unsigned long tLu, unsigned long maxS) { return tLu && millis() - tLu < maxS * 1000UL; }

// Decimales d'un cours : 1,1612 (euro-dollar, XRP), 182,34 (actions), 98412 (bitcoin)
int decimales(float c) { return c < 10 ? 4 : c < 1000 ? 2 : 0; }

String libelleMeteo(int code);

// Texte du bandeau : les cours de bourse, et rien d'autre. Appele sous verrou.
void composerBandeau() {
  int n = 0;
  const int M = MAX_COL_BANDEAU;
  uint8_t *b = bandeauBits, *t = bandeauTeintes;
  String sep = "   " CAR_LOSANGE "   ";
  if (bourseEtat == BOURSE_SANS_CLE)
    n = composer("BOURSE : AJOUTEZ VOTRE CLE FINNHUB DANS CONFIG.H", L_AMBRE, b, t, n, M);
  else if (bourseEtat == BOURSE_CLE_REFUSEE)
    n = composer("BOURSE : CLE FINNHUB REFUSEE", L_ROUGE, b, t, n, M);
  else if (bourseEtat == BOURSE_INJOIGNABLE)
    n = composer(AVEC_RELAIS ? "RELAIS BOURSE INJOIGNABLE" : "BOURSE INJOIGNABLE", L_ROUGE, b, t, n, M);
  else if (bourseEtat == BOURSE_BLOQUEE)
    n = composer(viaYahoo() ? "BOURSE : ACCES BLOQUE PAR YAHOO" : "BOURSE : ACCES BLOQUE PAR FINNHUB", L_ROUGE, b, t, n, M);
  bool unCours = false;
  if (bourseEtat == BOURSE_OK || bourseEtat == BOURSE_INJOIGNABLE) {
    for (int i = 0; i < nbValeurs; i++) {
      Valeur &v = valeurs[i];
      if (n) n = composer(sep, L_AMBRE_S, b, t, n, M);
      n = composer(v.code + " ", L_BLANC, b, t, n, M);
      if (v.horsOffre) { n = composer("NON INCLUS", L_AMBRE_S, b, t, n, M); continue; }
      if (v.inconnue) { n = composer("?", L_AMBRE_S, b, t, n, M); continue; }
      if (!connu(v.cours)) { n = composer("--", L_AMBRE_S, b, t, n, M); continue; }
      unCours = true;
      n = composer(nombre(v.cours, decimales(v.cours)) + " ", L_AMBRE, b, t, n, M);
      if (connu(v.var)) {
        bool h = v.var >= 0;
        uint8_t te = fabsf(v.var) < 0.05f ? L_AMBRE : (h ? L_VERT : L_ROUGE);
        n = composer(String(h ? CAR_HAUT : CAR_BAS) + nombre(fabsf(v.var), 2) + "%", te, b, t, n, M);
      }
    }
  }
  if (!unCours && bourseEtat == BOURSE_OK && nbValeurs)
    n = composer(sep + "COURS EN ATTENTE", L_AMBRE_S, b, t, n, M);
  if (AVEC_RELAIS && !nbValeurs && bourseEtat == BOURSE_OK)
    n = composer("BOURSE : EN ATTENTE DU RELAIS", L_AMBRE_S, b, t, n, M);
  if (!n) n = composer("COMPAGNON " VERSION, L_AMBRE, b, t, n, M);
  n = composer("      ", L_AMBRE, b, t, n, M);          // respiration avant de reboucler
  while (n < COLS_BANDEAU + 6 && n < M) { b[n] = 0; t[n] = L_AMBRE; n++; }
  bandeauNb = n;
  bandeauARefaire = false;
}

// Lignes de messages qui tournent : un message court reste MESSAGE_S secondes ; un long (un titre)
// s'arrete 1,5 s, defile jusqu'au bout, s'arrete encore 1,5 s ; puis volet vers le suivant, qui monte par le bas.
//   - en haut a droite, sous la date : la meteo (temperature, pression, previsions des jours suivants)
//   - en bas : uniquement les titres de l'actualite
#define Y_METEO     (Y_HAUT + 26)
#define X_METEO     216                                         // a droite de la grosse heure, apres un filet vertical
Ligne ligneMeteo = { X_METEO, Y_METEO, (LARG - X_BANDEAU - X_METEO) / PAS_PETIT, PAS_PETIT };
Ligne ligneInfos = { X_BANDEAU, Y_BAS, COLS_BAS, PAS_BAS };

// Appele sous verrou
void composerMessages() {
  Ligne &h = ligneMeteo;
  h.nb = 0;
  if (!wifiOk) h.ajouter(wifiModule ? "WI-FI COUPE" : "WI-FI ABSENT", L_ROUGE);
  bool st = frais(station.tLu, STATION_S * 5UL);
  float te = st ? station.temp : (frais(meteo.tLu, METEO_S * 3UL) ? meteo.tempNow : INCONNU);
  if (connu(te)) {
    String s = nombre(te, 1) + CAR_DEGRE "C";
    if (st && connu(station.hum)) s += " " + nombre(station.hum, 0) + "%";
    h.ajouter(s, L_AMBRE);
  }
  if (st && connu(station.pres)) {
    String s = nombre(station.pres, 0) + " HPA";
    if (connu(station.tendance)) {
      float t = station.tendance;
      s += t >= 1.6f ? " " CAR_HAUT : t <= -1.6f ? " " CAR_BAS : " =";    // court : tient sans defiler
    }
    h.ajouter(s, L_AMBRE);
  }
  if (st && station.prevision.length()) h.ajouter(pourLed(station.prevision.substring(0, 80)), L_BLANC);
  for (int i = 0; i < meteo.nb && i < NB_JOURS; i++) {
    int a = meteo.date[i].substring(0, 4).toInt(), m = meteo.date[i].substring(5, 7).toInt(), j = meteo.date[i].substring(8, 10).toInt();
    if (m < 1 || m > 12) continue;
    String s = String(i == 0 ? "AUJ." : i == 1 ? "DEMAIN" : JOURS_LED[jourSemaine(a, m, j)]) + " " + nombre(meteo.tmax[i], 0) + CAR_DEGRE "/"
             + nombre(meteo.tmin[i], 0) + CAR_DEGRE + " " + pourLed(libelleMeteo(meteo.code[i]));
    h.ajouter(s, meteo.pluie[i] >= 1 && connu(meteo.pluie[i]) ? L_BLEU : L_AMBRE);
  }
  if (!h.nb) h.ajouter("METEO...", L_AMBRE_S);
  if (h.act >= h.nb) { h.act = 0; h.decal = 0; }

  Ligne &b = ligneInfos;
  b.nb = 0;
  // Google (anglais) en blanc, franceinfo en ambre
  for (int i = 0; i < nbInfos; i++) b.ajouter(String(CAR_LOSANGE " ") + infos[i], i < nbTitresFlux[0] ? L_BLANC : L_AMBRE);
  if (!b.nb) b.ajouter(AVEC_INFOS ? (wifiOk ? "ACTUALITE EN ATTENTE..." : "ACTUALITE : PAS DE WI-FI") : "COMPAGNON " VERSION, L_AMBRE_S);
  if (b.act >= b.nb) { b.act = 0; b.decal = 0; }
}

// Haut du panneau : grosse heure a gauche, date a droite et, dessous, la ligne meteo. Appele sous verrou.
void dessinerLigne(Ligne &L, int roule, int decal);
void dessinerHautPanneau() {
  unsigned long l = maintenantLocal();
  String hm = "--:--", date = "";
  if (l) {
    int h = (int)((l % 86400UL) / 3600UL), mi = (int)((l % 3600UL) / 60UL);
    char bf[8]; snprintf(bf, sizeof bf, "%02d:%02d", h, mi); hm = bf;
    int a, m, j; jourVersDate((long)(l / 86400UL), a, m, j);
    date = String(JOURS_LED[jourSemaine(a, m, j)]) + " " + j + " " + MOIS_LED[m - 1];
  }
  // l'heure : deux-points sur une seule colonne, pour que des LED plus grosses tiennent presque dans la meme largeur
  static uint8_t hb[32], ht[32];
  int nh = composer(hm.substring(0, 2), L_AMBRE, hb, ht, 0, 32);
  hb[nh] = 0; ht[nh++] = L_AMBRE;
  hb[nh] = glyphe(':')[2]; ht[nh++] = L_AMBRE;
  hb[nh] = 0; ht[nh++] = L_AMBRE;
  hb[nh] = 0; ht[nh++] = L_AMBRE;
  nh = composer(hm.substring(3), L_AMBRE, hb, ht, nh, 32) - 1;
  grilleLed(X_BANDEAU, Y_HAUT - 2, nh, PAS_HEURE, hb, ht, nh, 0, false);
  ledTexte(date, X_METEO, Y_HAUT, ligneMeteo.cols, PAS_PETIT, L_BLANC, 2);
  dessinerLigne(ligneMeteo, ligneMeteo.roule, ligneMeteo.decal);
}

void dessinerBandeau() {
  int col = bandeauPx / PAS_BANDEAU, sub = bandeauPx % PAS_BANDEAU;
  g->fillRect(X_BANDEAU - PAS_BANDEAU, Y_BANDEAU, (COLS_BANDEAU + 2) * PAS_BANDEAU, 8 * PAS_BANDEAU, C_PANNEAU);
  grilleLed(X_BANDEAU - sub, Y_BANDEAU, COLS_BANDEAU + 1, PAS_BANDEAU, bandeauBits, bandeauTeintes, bandeauNb, col, true);
  // les LED a moitie sorties du cadre debordent dans les marges : on les efface
  g->fillRect(X_BANDEAU - PAS_BANDEAU, Y_BANDEAU, PAS_BANDEAU, 8 * PAS_BANDEAU, C_PANNEAU);
  g->fillRect(X_BANDEAU + COLS_BANDEAU * PAS_BANDEAU, Y_BANDEAU, PAS_BANDEAU, 8 * PAS_BANDEAU, C_PANNEAU);
}

// Une ligne de messages. Message court : cale a droite pour la meteo (sous la date), a gauche pour les infos.
#define MAX_COL_BAS 1000
int departMsg(const Ligne &L, int i, int decal) {
  int nc = L.colsMsg(i);
  if (nc > L.cols) return decal;                        // long : defile depuis la gauche
  return &L == &ligneMeteo ? -(L.cols - nc) : 0;
}
void dessinerLigne(Ligne &L, int roule, int decal) {
  static uint8_t b1[MAX_COL_BAS], t1[MAX_COL_BAS], b2[MAX_COL_BAS], t2[MAX_COL_BAS];
  if (!L.nb) return;
  g->fillRect(L.x, L.y, L.cols * L.pas, 8 * L.pas, C_PANNEAU);   // une scene a pu dessiner dessous
  int n1 = composer(L.msg[L.act], L.te[L.act], b1, t1, 0, MAX_COL_BAS);
  int d1 = departMsg(L, L.act, decal);
  if (roule <= 0) { grilleLed(L.x, L.y, L.cols, L.pas, b1, t1, n1, d1, false); return; }
  int suiv = (L.act + 1) % L.nb;
  int n2 = composer(L.msg[suiv], L.te[suiv], b2, t2, 0, MAX_COL_BAS);
  grilleLed(L.x, L.y, L.cols, L.pas, b1, t1, n1, d1, false, C_LED_OFF, b2, t2, n2, roule, departMsg(L, suiv, 0));
}

void envoyerZone(int x, int y, int w, int h);
void envoyerLigne(Ligne &L) { envoyerZone(L.x, L.y, L.cols * L.pas, 8 * L.pas); }

// Theme du panneau selon le soleil. Sans Open-Meteo (pas encore lu) : jour de 8 h a 18 h.
bool estLeJour() {
  int hm = heureHHMM();
  if (hm < 0) return false;
  int mn = hm / 100 * 60 + hm % 100, lever, coucher;
  { Verrou v; lever = meteo.lever; coucher = meteo.coucher; }
  if (lever < 0 || coucher <= lever) { lever = 8 * 60; coucher = 18 * 60; }
  return mn >= lever && mn < coucher;
}

void choisirTheme() {
  const Theme *t = THEME_AUTO && estLeJour() ? &THEME_JOUR : &THEME_NUIT;
  if (t == theme) return;
  theme = t;
  Serial.printf("[THEME] %s\n", t == &THEME_JOUR ? "jour : fond beige" : "nuit : fond noir");
}

// Fait avancer une ligne (coeur 0, a chaque tour de loop)
void animerLigne(Ligne &L, unsigned long m) {
  if (L.roule == 0) {
    int nc, nb;
    { Verrou v; nc = L.colsMsg(L.act); nb = L.nb; }
    bool longMsg = nc > L.cols, fini = false;
    if (!longMsg) fini = m - L.tMsg > MESSAGE_S * 1000UL;
    else if (L.decal < nc - L.cols) {
      if (m - L.tMsg > 1500 && m - L.tPas >= 30) {
        L.tPas = m; L.decal++;
        Verrou v;
        dessinerLigne(L, 0, L.decal);
        envoyerLigne(L);
        if (L.decal >= nc - L.cols) L.tFin = m;
      }
    } else fini = m - L.tFin > 1500;
    if (fini && (nb > 1 || longMsg)) { L.roule = 1; L.tRoule = m; }
  }
  if (L.roule > 0 && m - L.tRoule >= 45) {
    L.tRoule = m;
    Verrou v;
    if (++L.roule >= 8) { L.roule = 0; L.decal = 0; L.act = (L.act + 1) % (L.nb ? L.nb : 1); L.tMsg = m; }
    dessinerLigne(L, L.roule, L.decal);
    envoyerLigne(L);
  }
}

bool wifiDessine = true;          // etat du Wi-Fi au dernier dessin complet (point rouge)
void dessinerPanneau() {
  Verrou v;
  wifiDessine = wifiOk;
  g->fillRect(0, 0, LARG, HAUT, C_PANNEAU);
  g->drawRoundRect(2, 2, LARG - 4, HAUT - 4, 8, C_CADRE);
  g->drawFastHLine(X_BANDEAU, Y_BANDEAU - 12, LARG - 2 * X_BANDEAU, C_FILET);
  g->drawFastHLine(X_BANDEAU, Y_BAS - 12, LARG - 2 * X_BANDEAU, C_FILET);
  g->drawFastVLine(X_METEO - 8, Y_HAUT, 48, C_FILET);          // separe l'heure de la colonne date / meteo
  dessinerHautPanneau();
  if (bandeauARefaire && !bandeauNb) composerBandeau();
  dessinerBandeau();
  dessinerLigne(ligneInfos, ligneInfos.roule, ligneInfos.decal);
  if (!wifiOk) g->fillCircle(LARG - 12, HAUT - 12, 3, TEINTE[L_ROUGE]);
}

// Envoi d'une partie de l'image a l'ecran (sans sprite : on a deja dessine directement)
void envoyerZone(int x, int y, int w, int h) {
  if (spriteOk) spr.pushSprite(x, y, x, y, w, h);
}
void envoyerTout() { if (spriteOk) spr.pushSprite(0, 0); }

// ======================= Pages de detail =======================

void texte(const String &t, int x, int y, uint16_t c, uint8_t datum, int police, int taille = 1) {
  g->setTextDatum(datum);
  g->setTextColor(c);
  g->setTextSize(taille);
  g->drawString(t, x, y, police);
  g->setTextSize(1);
}

void etiquette(const char *t, int x, int y) { texte(t, x, y, C_GRIS, TL_DATUM, POLICE_TXT); }

// Pictogramme meteo a partir d'un code WMO (Open-Meteo), dans un carre de cote 2r centre en (cx, cy)
void picto(int code, int cx, int cy, int r) {
  bool soleil = code <= 2, nuage = code >= 1, pluie = (code >= 51 && code <= 67) || (code >= 80 && code <= 82),
       neige = (code >= 71 && code <= 77) || code == 85 || code == 86, orage = code >= 95, brouillard = code == 45 || code == 48;
  if (code < 0) { g->drawCircle(cx, cy, r / 2, C_BORD); return; }
  if (soleil) {
    int sx = nuage ? cx + r / 3 : cx, sy = nuage ? cy - r / 3 : cy, sr = nuage ? r / 3 : r / 2;
    g->fillCircle(sx, sy, sr, C_SOLEIL);
  }
  if (brouillard) {
    for (int i = 0; i < 3; i++) g->fillRoundRect(cx - r * 3 / 4, cy - r / 3 + i * r / 3, r * 3 / 2, r / 8 + 1, 2, C_NUAGE);
    return;
  }
  if (nuage) {
    int ny = cy + (pluie || neige || orage ? -r / 5 : 0);
    g->fillCircle(cx - r / 3, ny, r / 3, C_NUAGE);
    g->fillCircle(cx + r / 8, ny - r / 5, r * 2 / 5, C_NUAGE);
    g->fillRoundRect(cx - r * 2 / 3, ny, r * 4 / 3, r / 3, r / 6, C_NUAGE);
  }
  int py = cy + r / 3;
  if (pluie || orage) for (int i = -1; i <= 1; i++) g->fillRoundRect(cx + i * r / 3 - 1, py, 3, r / 3, 1, C_PLUIE);
  if (neige) for (int i = -1; i <= 1; i++) g->fillCircle(cx + i * r / 3, py + r / 6, 2, C_TEXTE);
  if (orage) g->fillTriangle(cx, py - 2, cx - r / 6, py + r / 3, cx + r / 8, py + r / 6, C_SOLEIL);
}

String libelleMeteo(int code) {
  if (code < 0)  return "";
  if (code == 0) return "Ciel degage";
  if (code <= 2) return "Eclaircies";
  if (code == 3) return "Couvert";
  if (code <= 48) return "Brouillard";
  if (code <= 57) return "Bruine";
  if (code <= 67) return "Pluie";
  if (code <= 77) return "Neige";
  if (code <= 82) return "Averses";
  if (code <= 86) return "Averses de neige";
  return "Orage";
}

int page = 0;                     // 0 panneau, 1 accueil, 2 meteo, 3 bourse
#define NB_PAGES 4

void pointsPages() {
  for (int i = 1; i < NB_PAGES; i++)
    g->fillCircle(LARG / 2 - 14 + (i - 1) * 14, HAUT - 7, i == page ? 3 : 2, i == page ? C_TEXTE : C_BORD);
}

void pageAccueil() {
  unsigned long l = maintenantLocal();
  String hm = "--:--", date = "";
  if (l) {
    int h = (int)((l % 86400UL) / 3600UL), mi = (int)((l % 3600UL) / 60UL);
    char b[8]; snprintf(b, sizeof b, "%02d:%02d", h, mi); hm = b;
    int a, m, j; jourVersDate((long)(l / 86400UL), a, m, j);
    date = String(JOURS[jourSemaine(a, m, j)]) + " " + j + " " + MOIS[m - 1];
  }
#if defined(LOAD_FONT8)
  texte(hm, 16, 18, C_TEXTE, TL_DATUM, 8, 1);
#elif defined(LOAD_FONT7)
  texte(hm, 18, 26, C_TEXTE, TL_DATUM, 7, 1);
#else
  texte(hm, 18, 26, C_TEXTE, TL_DATUM, POLICE_VAL, 2);
#endif
  texte(date, 20, 104, C_GRIS, TL_DATUM, POLICE_TXT);

  bool st = frais(station.tLu, STATION_S * 5UL);
  String ciel = st && station.prevision.length() ? station.prevision : libelleMeteo(meteo.codeNow);
  if (frais(meteo.tLu, METEO_S * 3UL) && meteo.codeNow >= 0) picto(meteo.codeNow, 44, 164, 22);
  texte(ciel, 80, 156, C_TEXTE, TL_DATUM, POLICE_TXT);
  if (st && connu(station.tendance)) {
    float t = station.tendance;
    String tend = String("Pression ") + (t >= 1.6f ? "en hausse" : t <= -1.6f ? "en baisse" : "stable");
    texte(tend, 80, 176, C_GRIS, TL_DATUM, POLICE_TXT);
  }

  int x = 262, y = 18, w = 200, h = 178;
  g->fillRoundRect(x, y, w, h, 18, C_CARTE);
  etiquette(st ? "STATION" : "EXTERIEUR", x + 16, y + 14);
  float temp = st ? station.temp : (frais(meteo.tLu, METEO_S * 3UL) ? meteo.tempNow : INCONNU);
  String tt = nombre(temp, 1);
  texte(tt, x + 16, y + 40, C_TEXTE, TL_DATUM, POLICE_VAL, 2);
  g->setTextSize(2);
  int lt = g->textWidth(tt, POLICE_VAL);
  g->setTextSize(1);
  g->drawCircle(x + 16 + lt + 8, y + 46, 3, C_GRIS);
  texte("C", x + 16 + lt + 13, y + 42, C_GRIS, TL_DATUM, POLICE_TXT);
  if (st) {
    texte(nombre(station.hum, 0) + " %", x + 16, y + 112, C_TEXTE, TL_DATUM, POLICE_VAL);
    texte("humidite", x + 16, y + 140, C_GRIS, TL_DATUM, POLICE_TXT);
    texte(nombre(station.pres, 0), x + w - 16, y + 112, C_TEXTE, TR_DATUM, POLICE_VAL);
    texte("hPa", x + w - 16, y + 140, C_GRIS, TR_DATUM, POLICE_TXT);
  }
}

void pageMeteo() {
  etiquette("PREVISIONS", 18, 12);
  if (!meteo.nb) { texte("En attente d'Open-Meteo", LARG / 2, 110, C_GRIS, MC_DATUM, POLICE_TXT); return; }
  int w = (LARG - 32 - 3 * 10) / NB_JOURS;
  for (int i = 0; i < meteo.nb; i++) {
    int x = 16 + i * (w + 10), y = 38, h = 168;
    g->fillRoundRect(x, y, w, h, 18, C_CARTE);
    String nom = "Auj.";
    if (i > 0 && meteo.date[i].length() >= 10) {
      int a = meteo.date[i].substring(0, 4).toInt(), m = meteo.date[i].substring(5, 7).toInt(), j = meteo.date[i].substring(8, 10).toInt();
      nom = JOURS_C[jourSemaine(a, m, j)];
    }
    texte(nom, x + w / 2, y + 18, C_GRIS, MC_DATUM, POLICE_TXT);
    picto(meteo.code[i], x + w / 2, y + 60, 24);
    texte(nombre(meteo.tmax[i], 0) + "", x + w / 2 - 4, y + 106, C_TEXTE, MC_DATUM, POLICE_VAL);
    g->drawCircle(x + w / 2 + 20, y + 96, 3, C_TEXTE);
    texte(String("mini ") + nombre(meteo.tmin[i], 0), x + w / 2, y + 132, C_GRIS, MC_DATUM, POLICE_TXT);
    texte(nombre(meteo.pluie[i], 1) + " mm", x + w / 2, y + 152, connu(meteo.pluie[i]) && meteo.pluie[i] >= 1 ? C_PLUIE : C_GRIS, MC_DATUM, POLICE_TXT);
  }
}

#define PAR_ECRAN_BOURSE 10
int ecranBourse = 0;              // page Bourse : ecran affiche (10 valeurs par ecran)
int nbEcransBourse() { return nbValeurs ? (nbValeurs + PAR_ECRAN_BOURSE - 1) / PAR_ECRAN_BOURSE : 1; }

void pageBourse() {
  int nbE = nbEcransBourse();
  if (ecranBourse >= nbE) ecranBourse = 0;
  etiquette(nbE > 1 ? (String("BOURSE  ") + (ecranBourse + 1) + "/" + nbE).c_str() : "BOURSE", 18, 12);
  texte(EN_USD ? "en dollars, variation sur la veille" : "variation sur la veille", LARG - 18, 12, C_GRIS, TR_DATUM, POLICE_TXT);
  if (!nbValeurs) {
    texte(AVEC_RELAIS ? (bourseEtat == BOURSE_INJOIGNABLE ? "Relais bourse injoignable" : "En attente du relais")
                      : "Aucune valeur dans config.h", LARG / 2, 110, C_GRIS, MC_DATUM, POLICE_TXT);
    return;
  }
  if (bourseEtat == BOURSE_SANS_CLE)    { texte("Ajoutez FINNHUB_KEY dans config.h", LARG / 2, 110, C_GRIS, MC_DATUM, POLICE_TXT); return; }
  if (bourseEtat == BOURSE_CLE_REFUSEE) { texte("Cle Finnhub refusee", LARG / 2, 110, C_BAISSE, MC_DATUM, POLICE_TXT); return; }
  if (bourseEtat == BOURSE_BLOQUEE)     { texte(viaYahoo() ? "Acces bloque par Yahoo" : "Acces bloque par finnhub.io", LARG / 2, 110, C_BAISSE, MC_DATUM, POLICE_TXT); return; }
  // jusqu'a 5 lignes par colonne, deux colonnes au-dela ; 10 valeurs par ecran
  int premier = ecranBourse * PAR_ECRAN_BOURSE;
  int nbIci = nbValeurs - premier < PAR_ECRAN_BOURSE ? nbValeurs - premier : PAR_ECRAN_BOURSE;
  int nbCol = nbValeurs > 5 ? 2 : 1, parCol = nbValeurs > 5 ? (PAR_ECRAN_BOURSE + 1) / 2 : nbIci;
  int y0 = 38, h = (HAUT - y0 - 18) / parCol;
  if (h > 44) h = 44;
  int lc = (LARG - 36 - (nbCol - 1) * 20) / nbCol;
  for (int k = 0; k < nbIci; k++) {
    Valeur &v = valeurs[premier + k];
    int col = k / parCol, lig = k % parCol;
    int x0 = 18 + col * (lc + 20), y = y0 + lig * h, cy = y + h / 2, xd = x0 + lc;
    if (lig) g->drawFastHLine(x0, y, lc, C_BORD);
    String nom = v.nom;
    if (nbCol > 1 && g->textWidth(nom, POLICE_TXT) > 78) nom = v.code;
    texte(nom, x0, cy, C_TEXTE, ML_DATUM, POLICE_TXT);
    if (v.horsOffre) { texte("hors offre", xd, cy, C_GRIS, MR_DATUM, POLICE_TXT); continue; }
    if (v.inconnue) { texte("code inconnu", xd, cy, C_GRIS, MR_DATUM, POLICE_TXT); continue; }
    bool ok = connu(v.cours);
    if (!ok) { texte("--", xd, cy, C_GRIS, MR_DATUM, POLICE_TXT); continue; }
    float var = connu(v.var) ? v.var : 0;
    uint16_t c = var > 0.05f ? C_HAUSSE : var < -0.05f ? C_BAISSE : C_GRIS;
    int dec = decimales(v.cours);
    int pw = nbCol > 1 ? 74 : 88, ph = h - 12 > 24 ? 24 : h - 12;
    g->fillRoundRect(xd - pw, cy - ph / 2, pw, ph, ph / 2, c);
    texte(pourcent(var), xd - pw / 2, cy, C_FOND, MC_DATUM, POLICE_TXT);
    texte(nombre(v.cours, dec), xd - pw - 8, cy, C_TEXTE, MR_DATUM, POLICE_TXT);
  }
  if (bourseEtat == BOURSE_INJOIGNABLE) texte(AVEC_RELAIS ? "relais injoignable" : viaYahoo() ? "Yahoo injoignable" : "finnhub.io injoignable", LARG / 2, HAUT - 20, C_GRIS, MC_DATUM, POLICE_TXT);
}

void dessinerPageDetail() {
  {
    Verrou v;
    g->fillRect(0, 0, LARG, HAUT, C_FOND);
    if (page == 1)      pageAccueil();
    else if (page == 2) pageMeteo();
    else                pageBourse();
    pointsPages();
    if (!wifiOk) g->fillCircle(LARG - 12, 12, 4, C_BAISSE);
  }
  envoyerTout();
}

// ======================= Animations =======================
// Six scenes en 3D, tirees au hasard (jamais deux fois la meme d'affilee), numerotees de 4 a 10
// (detail plus bas), jouees dans le bandeau du milieu. Elles servent aux alertes (une valeur bouge de
// SEUIL_ALERTE %) et aux intermedes, une toutes les ANIM_ECART_MIN minutes au plus.

int anim = -1, derniereAnim = -1;
unsigned long tAnim = 0, tImage = 0;
String animTexte;
bool animHausse = true;
uint8_t animTeinte = L_VERT;      // couleur du texte : vert / rouge pour un cours, ambre pour une info
#define NB_ANIMS 11
#define PREMIERE_ANIM 4

#define NB_PARTICULES 160
struct Particule { float x, y, vx, vy; int16_t vie, vieMax; uint16_t coul; };
Particule part[NB_PARTICULES];
int nbPart = 0;

uint16_t assombrir(uint16_t c, int sur256) {
  int r = ((c >> 11) & 31) * sur256 / 256, v = ((c >> 5) & 63) * sur256 / 256, b = (c & 31) * sur256 / 256;
  return (uint16_t)((r << 11) | (v << 5) | b);
}

extern int animEtat;

// Lance une scene tiree au hasard entre premiere et derniere
void lancerScene(int premiere, int derniere) {
  // la planche manga (9), faite de cases et de bulles de texte, ne tient pas dans le bandeau
  int a;
  do { a = premiere + random(derniere - premiere + 1); } while ((a == derniereAnim && derniere > premiere) || a == 9);
  anim = derniereAnim = a;
  tDerniereAnim = millis();
  tAnim = millis(); tImage = 0; nbPart = 0; animEtat = 0;
  if (lumActuelle < LUM_JOUR) setLuminosite(LUM_JOUR);
#if DEBUG_RESEAU
  Serial.printf("[ANIM] %d : %s\n", anim, animTexte.c_str());
#endif
}

// La seule info montree par une animation : une valeur, "NVDA 182,34 +6,2%" (appele sous verrou)
void preparerTexteValeur(int i) {
  const Valeur &v = valeurs[i];
  animTexte = v.code;
  if (connu(v.cours)) animTexte += " " + nombre(v.cours, decimales(v.cours));
  animHausse = !connu(v.var) || v.var >= 0;
  animTeinte = !connu(v.var) ? L_AMBRE : animHausse ? L_VERT : L_ROUGE;
  if (connu(v.var)) animTexte += String(" ") + (animHausse ? CAR_HAUT : CAR_BAS) + nombre(fabsf(v.var), 1) + "%";
}

// Alerte : une valeur a bouge de SEUIL_ALERTE % ou plus
void lancerAnimation(int i) {
  { Verrou v; preparerTexteValeur(i); }
  lancerScene(PREMIERE_ANIM, NB_ANIMS - 1);
}

void finirAnimation() {
  anim = -1;
  page = 0;
}

void bougerParticules(float gravite, int sol, float frein = 1.0f) {
  for (int i = 0; i < nbPart; i++) {
    Particule &p = part[i];
    p.x += p.vx; p.y += p.vy; p.vx *= frein; p.vy = p.vy * frein + gravite;
    if (--p.vie <= 0 || p.y > sol || p.x < -4 || p.x > LARG + 4) { part[i] = part[--nbPart]; i--; continue; }
    int s = p.vie * 2 > p.vieMax ? 256 : p.vie * 512 / p.vieMax;    // pleine intensite, puis s'eteint
    uint16_t c = assombrir(p.coul, s < 60 ? 60 : s);
    int taille = s > 128 ? 4 : 3;
    g->fillRect((int)p.x, (int)p.y, taille, taille, c);
  }
}

// ======================= Intermedes retro en 3D =======================
// Scenes facon jeux video des annees 80-90, dessinees en plein ecran en memoire ; seule une tranche de
// la hauteur du bandeau est envoyee a l'ecran (centreScene). Aucun texte : a la fin, la valeur seule.
//   4 hyperespace      : etoiles en 3D, vaisseau en fil de fer, saut
//   5 grille neon      : survol d'une grille facon annees 80, diamant qui tourne
//   6 labyrinthe       : vue subjective par lancer de rayons, jusqu'a la porte doree
//   7 survol           : relief en voxels, comme les premiers simulateurs de vol
//   8 poursuite 3D     : camera derriere la muscle car, on rattrape le malfrat
//   9 manga            : (retiree : cases et bulles de texte ne tiennent pas dans le bandeau)
//  10 tonnerre         : orage, marteau de guerre en 3D qui frappe le sol, eclairs

int animEtat = 0;                 // compteur propre a une scene (explosions deja declenchees...)

uint16_t pixelCouleur(char c) {
  switch (c) {
    case 'K': return 0x2945;      // contour sombre
    case 'T': return 0x0000;      // pneu
    case 'R': return 0xE8E4;      // rouge
    case 'W': return 0xFFFF;      // blanc
    case 'B': return 0x5DDF;      // vitre
    case 'Y': return 0xFFE0;      // jaune
    case 'G': return 0xA534;      // gris clair
    case 'P': return 0x901A;      // violet
    case 'V': return 0x3FE6;      // vert
    case 'O': return 0xFC60;      // orange
    case 'S': return 0xFE75;      // peau
    case 'N': return 0x9A20;      // brun
    case 'D': return 0xFEA0;      // or
    case 'C': return 0x07FF;      // cyan
    case 'M': return 0xF81F;      // magenta
    default:  return 0xFFFF;
  }
}

// Sprite en lettres : une lettre = un carre de s x s pixels, '.' = transparent.
// miroir : retourne gauche-droite. de / vers : remplace des couleurs (meme dessin, autre teinte).
void sprite(const char *const *l, int n, int x, int y, int s, bool miroir = false, const char *de = "", const char *vers = "") {
  for (int j = 0; j < n; j++) {
    int w = strlen(l[j]);
    for (int i = 0; i < w; i++) {
      char c = l[j][miroir ? w - 1 - i : i];
      if (c == '.') continue;
      const char *p = strchr(de, c);
      if (p) c = vers[p - de];
      g->fillRect(x + i * s, y + j * s, s, s, pixelCouleur(c));
    }
  }
}

uint32_t hache(uint32_t i) {      // pseudo-hasard stable : le meme decor a chaque image
  i ^= i >> 16; i *= 0x7feb352dU; i ^= i >> 15; i *= 0x846ca68bU; i ^= i >> 16;
  return i;
}

// Texte a LED centre (pas choisi pour tenir dans la largeur) ; 'montre' caracteres seulement (machine a ecrire)
void texteCentre(const String &s, int y, int pasMax, uint8_t teinte, int montre = 999, int largeur = LARG - 40) {
  int n = s.length();
  if (!n) return;
  int pas = pasMax;
  while ((n * 6 - 1) * pas > largeur && pas > 2) pas--;
  int x = (LARG - (n * 6 - 1) * pas) / 2;
  String v = s.substring(0, montre < n ? montre : n);
  if (v.length()) ledTexte(v, x, y, v.length() * 6 - 1, pas, teinte, 0, C_PANNEAU);
}

// Cadre de fin commun : double bordure, un mot de la scene, puis l'info tapee lettre a lettre
void cadreInfo(int y, const char *mot, uint16_t bord, unsigned long depuis) {
  int x = 24, w = LARG - 48, h = 92;
  g->fillRect(x, y, w, h, 0x0000);
  g->drawRect(x, y, w, h, bord);
  g->drawRect(x + 4, y + 4, w - 8, h - 8, bord);
  texteCentre(mot, y + 14, 3, L_BLANC);
  texteCentre(animTexte, y + 44, 5, animTeinte, (int)(depuis / 55) + 1, w - 32);
}

// Sprites communs : muscle car vue de cote (planche manga) et insigne (poursuite 3D)
const char *const VOITURE[] = {
  "........KKKKKKKKK.........",
  ".......KBBBBKBBBBK........",
  "......KBBBBBKBBBBBK.......",
  "..RRRRRRRRRRRRRRRRRRRRR...",
  ".RRRRRRRRRRRRRRRRRRRRRRRRY",
  "RWWWWWWWWWWWWWWWWWWWWWWWWR",
  "RRRRRRRRRRRRRRRRRRRRRRRRRR",
  "KRRTTTTRRRRRRRRRRTTTTRRRRK",
  "..TTGGTT.........TTGGTT...",
  "..TGTTGT.........TGTTGT...",
  "...TTTT...........TTTT....",
};
const char *const INSIGNE[] = {
  "......D......",
  ".....DDD.....",
  ".....DYD.....",
  "DDDDDDYDDDDDD",
  ".DDDYYYYYDDD.",
  "..DDDYYYDDD..",
  "...DDYYYDD...",
  "...DDDDDDD...",
  "..DDDD.DDDD..",
  "..DDD...DDD..",
  ".DDD.....DDD.",
  ".DD.......DD.",
};

// Intermede : une valeur au hasard parmi celles qui ont un cours ; false s'il n'y en a aucune
bool choisirInfo() {
  Verrou v;
  int choix[NB_VALEURS_MAX], n = 0;
  for (int i = 0; i < nbValeurs; i++) if (connu(valeurs[i].cours)) choix[n++] = i;
  if (!n) return false;
  preparerTexteValeur(choix[random(n)]);
  return true;
}

// ---------- 8. Poursuite en pseudo-3D (camera derriere la voiture) ----------
// Route en perspective ligne par ligne, virages, lampadaires qui grossissent en approchant,
// ciel couchant facon annees 80. On rattrape le malfrat, puis l'insigne et l'info.

uint16_t melange(uint16_t a, uint16_t b, float f) {
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  int r = ((a >> 11) & 31) + (int)((((b >> 11) & 31) - ((a >> 11) & 31)) * f);
  int v = ((a >> 5) & 63) + (int)((((b >> 5) & 63) - ((a >> 5) & 63)) * f);
  int bl = (a & 31) + (int)(((b & 31) - (a & 31)) * f);
  return (uint16_t)((r << 11) | (v << 5) | bl);
}

// Sprite a l'echelle (taille de pixel non entiere), pose sur sa base (cx = milieu, yBas = bas)
void spriteEchelle(const char *const *l, int n, float cx, float yBas, float ps, const char *de = "", const char *vers = "") {
  int w = strlen(l[0]);
  float x0 = cx - w * ps / 2, y0 = yBas - n * ps;
  for (int j = 0; j < n; j++) {
    int ya = (int)(y0 + j * ps), yb = (int)(y0 + (j + 1) * ps);
    if (yb <= ya) yb = ya + 1;
    for (int i = 0; i < w; i++) {
      char c = l[j][i];
      if (c == '.') continue;
      const char *p = strchr(de, c);
      if (p) c = vers[p - de];
      int xa = (int)(x0 + i * ps), xb = (int)(x0 + (i + 1) * ps);
      if (xb <= xa) xb = xa + 1;
      g->fillRect(xa, ya, xb - xa, yb - ya, pixelCouleur(c));
    }
  }
}

const char *const VOITURE_DOS[] = {
  "......KKKKKKKKKKKK......",
  ".....KBBBBBBBBBBBBK.....",
  "....KBBBBBBBBBBBBBBK....",
  "..RRRRRRRWWRRWWRRRRRRR..",
  ".RRRRRRRRWWRRWWRRRRRRRR.",
  "RRRRRRRRRWWRRWWRRRRRRRRR",
  "ROOOORRRRWWRRWWRRRROOOOR",
  "RGGGGGGGGGGGGGGGGGGGGGGR",
  "TTTTTKKKKKKKKKKKKKKTTTTT",
  "TTTTT..............TTTTT",
};

#define R3_HORIZON 84

float r3Courbe(unsigned long t) { return sinf(t / 1400.0f) * 0.8f + sinf(t / 530.0f) * 0.15f; }
float r3Centre(float p, float courbe) { return LARG / 2 + courbe * 260 * (1 - p) * (1 - p); }

void lampadaire(float z, float pos, float courbe, int cote) {
  float p = 1.0f / z;
  if (p > 1.05f || p < 0.03f) return;
  int y = R3_HORIZON + (int)((HAUT - R3_HORIZON) * p);
  float cx = r3Centre(p, courbe), w = 300 * p;
  int x = (int)(cx + cote * w * 1.18f), h = (int)(170 * p), e = (int)(6 * p) + 1;
  g->fillRect(x - e / 2, y - h, e, h, 0x6B4D);
  g->fillRect(cote < 0 ? x : x - (int)(16 * p), y - h, (int)(16 * p) + 1, e, 0x6B4D);
  int r = (int)(5 * p) + 1;
  g->fillCircle(cote < 0 ? x + (int)(16 * p) : x - (int)(16 * p), y - h + e, r, 0xFFF0);
  (void)pos;
}

void animRoute3D(unsigned long t) {
  const int hz = R3_HORIZON;
  float courbe = r3Courbe(t);
  bool arret = t > 5400;
  float tv = arret ? 5400 + (t - 5400) * 0.25f : t;                // on ralentit a la fin
  float pos = tv * 0.0065f;
  // ciel couchant, soleil raye, silhouette de la ville
  for (int y = 0; y < hz; y += 3) g->fillRect(0, y, LARG, 3, melange(0x1005, 0xF2A8, (float)y / hz));
  g->fillCircle(LARG / 2, hz - 4, 44, 0xFDA0);
  for (int k = 0; k < 6; k++) g->fillRect(LARG / 2 - 46, hz - 30 + k * 5, 92, 1 + k / 2, melange(0x1005, 0xF2A8, (float)(hz - 30 + k * 5) / hz));
  int decal = (int)(-cosf(t / 1400.0f) * 60);
  for (int k = -2; k < 18; k++) {
    uint32_t h = hache(k + 500);
    int x = k * 32 + decal, hh = 10 + h % 30;
    g->fillRect(x, hz - hh, 30, hh, 0x2006);
    if (h % 3 == 0) g->fillRect(x + 6, hz - hh + 5, 3, 3, 0xFEA0);
  }
  // route, ligne par ligne
  for (int y = hz; y < HAUT; y++) {
    float p = (y - hz + 1) / (float)(HAUT - hz);
    float z = 1.0f / p;
    float cx = r3Centre(p, courbe), w = 300 * p;
    bool bande = p > 0.06f && (((int)((z + pos) * 1.3f)) & 1);
    g->fillRect(0, y, LARG, 1, bande ? 0x0B07 : 0x0A44);
    g->fillRect((int)(cx - w), y, (int)(2 * w), 1, bande ? 0x4A69 : 0x4208);
    int bord = (int)(w * 0.1f) + 1;
    uint16_t cr = bande ? 0xF800 : 0xFFFF;
    g->fillRect((int)(cx - w), y, bord, 1, cr);
    g->fillRect((int)(cx + w) - bord, y, bord, 1, cr);
    if (bande) g->fillRect((int)(cx - w * 0.025f), y, (int)(w * 0.05f) + 1, 1, 0xFFFF);
  }
  // le malfrat : de loin a tout pres, en zigzaguant
  float a = t < 5200 ? t / 5200.0f : 1;
  a = a * a * (3 - 2 * a);
  float zv = 14 - 12.0f * a;
  float pv = 1.0f / zv;
  // lampadaires, des plus lointains aux plus proches ; le malfrat s'intercale a sa profondeur
  const float ecart = 3.5f;
  float premier = ecart - fmodf(pos, ecart);
  bool malfratDessine = false;
  for (int k = 9; k >= 0; k--) {
    float z = premier + k * ecart;
    if (!malfratDessine && z < zv) {
      float cxv = r3Centre(pv, courbe) + (arret ? 0 : sinf(t / 420.0f) * 300 * pv * 0.3f);
      int yv = hz + (int)((HAUT - hz) * pv);
      spriteEchelle(VOITURE_DOS, 10, cxv, yv, 4.6f * pv, "RW", "PV");
      if (arret && (t / 150) % 2) g->fillRect((int)cxv - 4, yv - (int)(56 * pv), 8, 8, 0xFFE0);
      malfratDessine = true;
    }
    lampadaire(z, pos, courbe, k % 2 ? 1 : -1);
  }
  if (!malfratDessine) {                                           // plus pres que tous les lampadaires
    float cxv = r3Centre(pv, courbe) + (arret ? 0 : sinf(t / 420.0f) * 300 * pv * 0.3f);
    int yv = hz + (int)((HAUT - hz) * pv);
    spriteEchelle(VOITURE_DOS, 10, cxv, yv, 4.6f * pv, "RW", "PV");
    if (arret && (t / 150) % 2) g->fillRect((int)cxv - 4, yv - (int)(56 * pv), 8, 8, 0xFFE0);
  }
  // notre voiture, en bas, qui penche dans les virages
  float xj = LARG / 2 - courbe * 26;
  spriteEchelle(VOITURE_DOS, 10, xj, HAUT - 6 + ((t / 80) % 2), 4.0f);
}

// ---------- 9. Manga (noir et blanc, cases, lignes de vitesse, onomatopees) ----------

// Grand texte penche facon onomatopee : chaque point = un carre, contour d'abord, remplissage ensuite
void texteManga(const String &s, int cx, int cy, int pas, uint16_t plein, uint16_t contour, float penche) {
  int n = s.length(), larg = n * 6 * pas - pas;
  int x0 = cx - larg / 2, y0 = cy - 4 * pas;
  for (int passe = 0; passe < 2; passe++)
    for (int i = 0; i < n; i++) {
      const uint8_t *gl = glyphe(s[i]);
      for (int c = 0; c < 5; c++)
        for (int r = 0; r < 8; r++) {
          if (!((gl[c] >> r) & 1)) continue;
          int x = x0 + (i * 6 + c) * pas + (int)((7 - r) * pas * penche), y = y0 + r * pas;
          if (passe == 0) g->fillRect(x - 4, y - 4, pas + 8, pas + 8, contour);
          else g->fillRect(x - 1, y - 1, pas + 2, pas + 2, plein);
        }
    }
}

// Lignes de concentration : des pointes noires qui convergent vers (cx, cy)
void lignesVitesse(int cx, int cy, int rmin, unsigned long t, uint16_t encre) {
  for (int k = 0; k < 64; k++) {
    uint32_t h = hache(k * 13 + (uint32_t)(t / 90) * 977);
    float a = k * 6.2832f / 64 + (h % 100) / 1600.0f, da = 0.012f + (h >> 8) % 20 / 1000.0f;
    float r0 = rmin + (h >> 16) % 70, r1 = 420;
    g->fillTriangle(cx + (int)(cosf(a) * r0), cy + (int)(sinf(a) * r0),
                    cx + (int)(cosf(a - da) * r1), cy + (int)(sinf(a - da) * r1),
                    cx + (int)(cosf(a + da) * r1), cy + (int)(sinf(a + da) * r1), encre);
  }
}

// Trame de points, plus dense vers le bas de la case
void trame(int x, int y, int w, int h, uint16_t encre) {
  for (int j = 4; j < h; j += 8)
    for (int i = 4 + (j / 8 % 2) * 4; i < w; i += 8) {
      int r = j * 3 / h;
      if (r) g->fillRect(x + i - r / 2, y + j - r / 2, r, r, encre);
    }
}

void caseManga(int x, int y, int w, int h) {
  g->fillRect(x, y, w, h, 0xFFFF);
  g->drawRect(x, y, w, h, 0x0000);
  g->drawRect(x + 1, y + 1, w - 2, h - 2, 0x0000);
}

void oeil(int cx, int cy, int rx, int ry, bool gauche) {
  const uint16_t N = 0x0000, B = 0xFFFF;
  g->fillEllipse(cx, cy, rx + 3, ry + 3, N);                                 // contour
  g->fillEllipse(cx, cy, rx, ry, B);
  if (ry > 3) {
    g->fillCircle(cx + (gauche ? 4 : -4), cy, ry - 1, N);                      // iris
    g->fillCircle(cx + (gauche ? -2 : -10), cy - ry / 3, ry / 3 + 1, B);       // reflet
    g->fillCircle(cx + (gauche ? 10 : 2), cy + ry / 3, 2, B);
  }
  g->fillRect(cx - rx - 4, cy - ry - 4, 2 * rx + 8, 5, N);                    // paupiere
  int sens = gauche ? 1 : -1;                                                  // sourcil fronce
  g->fillTriangle(cx - sens * (rx + 6), cy - ry - 22, cx + sens * (rx + 4), cy - ry - 8, cx + sens * (rx + 4), cy - ry - 16, N);
  g->fillTriangle(cx - sens * (rx + 6), cy - ry - 22, cx - sens * (rx + 6), cy - ry - 14, cx + sens * (rx + 4), cy - ry - 8, N);
}

void animManga(unsigned long t) {
  const uint16_t N = 0x0000, B = 0xFFFF;
  if (t < 1500) {                                                  // 1. ouverture : VROOOM !
    g->fillRect(0, 0, LARG, HAUT, B);
    lignesVitesse(LARG / 2, HAUT / 2, 70, t, N);
    int pas = 6 + (t < 300 ? (300 - (int)t) / 40 : 0);
    texteManga("VROOOM !", LARG / 2 + ((t / 60) % 2 ? 2 : -2), HAUT / 2, pas, B, N, 0.35f);
    return;
  }
  if (t < 4600) {                                                  // 2. trois cases
    unsigned long d = t - 1500;
    g->fillRect(0, 0, LARG, HAUT, B);
    // case 1 : le regard, qui se plisse
    int glisse1 = d < 250 ? (int)(250 - d) * 2 : 0;
    caseManga(8 + glisse1, 8, LARG - 16, 92);
    if (!glisse1) {
      for (int k = 0; k < 18; k++) {                                // lignes de vitesse horizontales
        uint32_t h = hache(k + (uint32_t)(d / 100) * 31);
        g->fillRect(14 + h % 300, 14 + (h >> 9) % 80, 40 + (h >> 18) % 120, 1, 0x8410);
      }
      int ry = 14 - (int)(d > 900 ? (d - 900) / 120 : 0);
      if (ry < 4) ry = 4;
      oeil(170, 58, 34, ry, true);
      oeil(310, 58, 34, ry, false);
    }
    // case 2 : la voiture lancee
    if (d > 700) {
      int glisse2 = d < 950 ? (int)(950 - d) * 2 : 0;
      caseManga(8 - glisse2, 108, 230, 106);
      if (!glisse2) {
        for (int k = 0; k < 14; k++) {
          uint32_t h = hache(k * 7 + (uint32_t)(d / 80) * 13);
          g->fillRect(12 + h % 120, 114 + (h >> 9) % 96, 50 + (h >> 18) % 90, 2, N);
        }
        sprite(VOITURE, 11, 96 + ((d / 50) % 2), 140, 4, false, "RWBTGKY", "KWGKWKW");
      }
    }
    // case 3 : BAM !
    if (d > 1600) {
      int glisse3 = d < 1850 ? (int)(1850 - d) * 2 : 0;
      caseManga(246 + glisse3, 108, 226, 106);
      if (!glisse3) {
        trame(248, 110, 222, 102, 0x8410);
        texteManga("BAM !", 356 + ((d / 70) % 2 ? 2 : -2), 162, 5, B, N, 0.3f);
      }
    }
    return;
  }
  if (t < 5100) {                                                  // 3. impact : eclairs noir / blanc
    bool inv = (t / 80) % 2;
    g->fillRect(0, 0, LARG, HAUT, inv ? N : B);
    lignesVitesse(LARG / 2, HAUT / 2, 20, t, inv ? B : N);
    return;
  }
  // 4. la bulle hurlante, avec l'info en couleur
  unsigned long d = t - 5100;
  g->fillRect(0, 0, LARG, HAUT, B);
  lignesVitesse(LARG / 2, HAUT / 2, 150, t, N);
  int cx = LARG / 2 + (d < 300 ? ((d / 40) % 2 ? 4 : -4) : 0), cy = HAUT / 2;
  float grand = d < 200 ? 0.6f + d / 500.0f : 1.0f;
  const int nb = 26;
  for (int passe = 0; passe < 2; passe++) {
    float ech = grand * (passe ? 1.0f : 1.06f);
    for (int k = 0; k < nb; k++) {
      float a0 = k * 6.2832f / nb, a1 = (k + 1) * 6.2832f / nb;
      float r0 = (k % 2 ? 0.80f : 1.0f), r1 = ((k + 1) % 2 ? 0.80f : 1.0f);
      g->fillTriangle(cx, cy,
                      cx + (int)(cosf(a0) * 220 * r0 * ech), cy + (int)(sinf(a0) * 92 * r0 * ech),
                      cx + (int)(cosf(a1) * 220 * r1 * ech), cy + (int)(sinf(a1) * 92 * r1 * ech), passe ? B : N);
    }
  }
  g->fillEllipse(cx, cy, (int)(168 * grand), (int)(62 * grand), N);
  if (d > 200) {
    texteCentre("!!", cy - 44, 3, L_BLANC);
    texteCentre(animTexte, cy - 14, 5, animTeinte, (int)((d - 200) / 55) + 1, 300);
  }
}

// ---------- Outils 3D ----------

V3 tourner(V3 p, float ax, float ay, float az) {                  // rotations autour de x, y puis z
  float c = cosf(ax), s = sinf(ax);
  V3 q = { p.x, p.y * c - p.z * s, p.y * s + p.z * c };
  c = cosf(ay); s = sinf(ay);
  V3 r = { q.x * c + q.z * s, q.y, -q.x * s + q.z * c };
  c = cosf(az); s = sinf(az);
  return { r.x * c - r.y * s, r.x * s + r.y * c, r.z };
}

// Camera a l'origine, regard vers +z ; renvoie false derriere la camera
bool projeter(V3 p, int &sx, int &sy, float focale = 220, int cy = HAUT / 2) {
  if (p.z < 0.1f) return false;
  sx = LARG / 2 + (int)(p.x * focale / p.z);
  sy = cy - (int)(p.y * focale / p.z);
  return true;
}

// Trait neon : le trait, puis un halo plus sombre a cote
void traitNeon(int x0, int y0, int x1, int y1, uint16_t c) {
  uint16_t halo = melange(0x0000, c, 0.4f);
  g->drawLine(x0 + 1, y0 + 1, x1 + 1, y1 + 1, halo);
  g->drawLine(x0 - 1, y0, x1 - 1, y1, halo);
  g->drawLine(x0, y0, x1, y1, c);
}

// Objet en fil de fer : sommets, aretes (paires d'indices), pose, couleur
void filDeFer(const V3 *s, int ns, const uint8_t (*a)[2], int na, V3 pos, float ax, float ay, float az, float ech, uint16_t c,
              float focale = 220, int cy = HAUT / 2) {
  int px[12], py[12];
  bool ok[12];
  for (int i = 0; i < ns && i < 12; i++) {
    V3 r = tourner({ s[i].x * ech, s[i].y * ech, s[i].z * ech }, ax, ay, az);
    ok[i] = projeter({ r.x + pos.x, r.y + pos.y, r.z + pos.z }, px[i], py[i], focale, cy);
  }
  for (int k = 0; k < na; k++)
    if (ok[a[k][0]] && ok[a[k][1]]) traitNeon(px[a[k][0]], py[a[k][0]], px[a[k][1]], py[a[k][1]], c);
}

// ---------- 4. Hyperespace : etoiles en 3D, vaisseau en fil de fer, saut ----------
const V3 VAISSEAU_3D[] = {
  { 0, 0, 2.2f }, { -1.7f, 0, -1 }, { 1.7f, 0, -1 }, { 0, 0.55f, -0.9f }, { 0, -0.25f, -1 }, { 0, 0, -1.3f },
  { -0.6f, 0, -0.4f }, { 0.6f, 0, -0.4f },
};
const uint8_t VAISSEAU_ARETES[][2] = {
  { 0, 1 }, { 0, 2 }, { 0, 3 }, { 0, 4 }, { 1, 5 }, { 2, 5 }, { 3, 5 }, { 4, 5 }, { 1, 3 }, { 2, 3 }, { 1, 4 }, { 2, 4 }, { 6, 7 },
};

void animHyperespace(unsigned long t) {
  g->fillRect(0, 0, LARG, HAUT, 0x0000);
  // vitesse : croisiere, saut (les etoiles s'etirent), sortie ; la distance parcourue s'integre image par image
  float vit = t < 2200 ? 1.0f : t < 4000 ? 1 + (t - 2200) / 1800.0f * 16 : 17 - (t - 4000) / 120.0f;
  if (vit < 1) vit = 1;
  static float dist = 0;
  static unsigned long tPrec = 0;
  if (t < tPrec || t < 40) dist = 0;
  dist += vit * (t - tPrec) * 0.0012f;
  tPrec = t;
  for (int k = 0; k < 150; k++) {
    uint32_t h = hache(k + 4000);
    float x = ((h % 2000) / 1000.0f - 1) * 3, y = (((h >> 11) % 2000) / 1000.0f - 1) * 1.6f;
    float z = fmodf(((h >> 22) % 1000) / 100.0f - dist, 10.0f);
    if (z < 0) z += 10;
    z += 0.2f;
    int sx, sy;
    if (!projeter({ x, y, z }, sx, sy, 200)) continue;
    uint16_t c = melange(0xFFFF, 0x2104, z / 10);
    if (vit > 2.5f) {
      int sx2, sy2;
      if (projeter({ x, y, z + 0.04f * vit }, sx2, sy2, 200)) g->drawLine(sx2, sy2, sx, sy, k % 5 ? c : 0x5DDF);
    } else g->fillRect(sx, sy, z < 2.5f ? 2 : 1, z < 2.5f ? 2 : 1, c);
  }
  if (t > 2150 && t < 2300) g->fillRect(0, 0, LARG, HAUT, 0xFFFF);  // eclair du saut
  // le vaisseau arrive de loin, roule pendant le saut, puis file
  if (t > 500 && t < 5100) {
    float zs = t < 2000 ? 30 - (t - 500) / 1500.0f * 25 : t < 4400 ? 5 : 5 + (t - 4400) * 0.08f;
    float tremble = (t > 2200 && t < 4000) ? ((t / 40) % 2 ? 0.05f : -0.05f) : 0;
    V3 pos = { sinf(t / 900.0f) * 0.6f + tremble, -0.5f + tremble, zs };
    filDeFer(VAISSEAU_3D, 8, VAISSEAU_ARETES, 13, pos, 0.25f, sinf(t / 1100.0f) * 0.35f, sinf(t / 600.0f) * 0.5f, 0.95f, 0x07FF, 200);
  }
}

// ---------- 5. Grille neon : survol facon annees 80, diamant en fil de fer ----------
const V3 DIAMANT[] = { { 0, 1.3f, 0 }, { 0, -1.3f, 0 }, { 1, 0, 0 }, { -1, 0, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
const uint8_t DIAMANT_ARETES[][2] = {
  { 0, 2 }, { 0, 3 }, { 0, 4 }, { 0, 5 }, { 1, 2 }, { 1, 3 }, { 1, 4 }, { 1, 5 }, { 2, 4 }, { 4, 3 }, { 3, 5 }, { 5, 2 },
};

void animGrille(unsigned long t) {
  const int hz = 96;
  for (int y = 0; y < hz; y += 3) g->fillRect(0, y, LARG, 3, melange(0x0003, 0x780F, (float)y / hz));
  for (int y = hz - 44; y < hz; y += 2) {                          // soleil a bandes
    int dy = hz - y, w = (int)sqrtf(44.0f * 44 - (44 - dy) * (44 - dy));
    if ((y / 2) % 4 == 0 && y > hz - 26) continue;
    g->fillRect(LARG / 2 - w, y, 2 * w, 2, melange(0xF81F, 0xFFE0, (float)dy / 44));
  }
  int px0 = 0, py0 = hz;                                           // montagnes en fil de fer, qui glissent
  int glisse = (int)(t / 60), k0 = glisse / 20, decal = glisse % 20;
  for (int k = 0; k <= LARG / 20 + 2; k++) {
    int x = k * 20 - decal, y = hz - 6 - (int)(hache(k + k0 + 900) % 34);
    if (k) { g->fillTriangle(px0, py0, x, y, x, hz, 0x1803); g->fillTriangle(px0, py0, px0, hz, x, hz, 0x1803); g->drawLine(px0, py0, x, y, 0xF81F); }
    px0 = x; py0 = y;
  }
  g->fillRect(0, hz, LARG, HAUT - hz, 0x0000);
  const float F = 180, camH = 1.0f;
  float avance = fmodf(t * 0.0035f, 1.0f);
  for (int k = 0; k < 26; k++) {                                   // lignes horizontales qui arrivent
    float z = k + 1 - avance;
    int y = hz + (int)(camH * F / z);
    if (y >= HAUT) continue;
    g->drawFastHLine(0, y, LARG, melange(0x1002, 0xF81F, 2.5f / z));
  }
  for (int xw = -16; xw <= 16; xw++) {                             // lignes vers l'horizon
    int xa, ya, xb, yb;
    projeter({ (float)xw, -camH, 0.6f }, xa, ya, F, hz);
    projeter({ (float)xw, -camH, 40 }, xb, yb, F, hz);
    g->drawLine(xa, ya, xb, yb, 0x6012);
  }
  // le diamant tourne en flottant au-dessus de la grille
  float zd = 6, yd = 0.4f + sinf(t / 500.0f) * 0.15f;
  int ox, oy;
  if (projeter({ 0, -camH, zd }, ox, oy, F, hz)) g->fillEllipse(ox, oy, 34, 6, 0x3007);
  float ech = t < 600 ? t / 600.0f : (t > 5000 ? 1 + (t - 5000) / 900.0f : 1);
  filDeFer(DIAMANT, 6, DIAMANT_ARETES, 12, { 0, yd, zd }, t / 1300.0f, t / 650.0f, 0, ech, (t / 250) % 2 ? 0x07FF : 0xFFE0, F, hz);
}

// ---------- 6. Labyrinthe en vue subjective (lancer de rayons) ----------
#define LAB_L 10
#define LAB_H 9
const char *const LABY[LAB_H] = {
  "##########",
  "#......B##",
  "######.###",
  "####B#.###",
  "##.....###",
  "##.#######",
  "##.#B#####",
  "##.......P",
  "##########",
};
// Parcours : (x, y, cap en degres, instant en ms) ; cap 0 = est, 90 = sud
const float LAB_CHEMIN[][4] = {
  { 1.5f, 1.5f, 0, 0 }, { 6.5f, 1.5f, 0, 1000 }, { 6.5f, 1.5f, 90, 1300 }, { 6.5f, 4.5f, 90, 1900 },
  { 6.5f, 4.5f, 180, 2200 }, { 2.5f, 4.5f, 180, 3000 }, { 2.5f, 4.5f, 90, 3300 }, { 2.5f, 7.5f, 90, 3900 },
  { 2.5f, 7.5f, 0, 4200 }, { 8.2f, 7.5f, 0, 5400 },
};

char labCase(int x, int y) { return (x < 0 || y < 0 || x >= LAB_L || y >= LAB_H) ? '#' : LABY[y][x]; }

void animLabyrinthe(unsigned long t) {
  // position de la camera le long du parcours
  const int nb = sizeof(LAB_CHEMIN) / sizeof(LAB_CHEMIN[0]);
  float cx = LAB_CHEMIN[nb - 1][0], cy = LAB_CHEMIN[nb - 1][1], cap = LAB_CHEMIN[nb - 1][2];
  for (int k = 0; k + 1 < nb; k++)
    if (t < LAB_CHEMIN[k + 1][3]) {
      float u = (t - LAB_CHEMIN[k][3]) / (LAB_CHEMIN[k + 1][3] - LAB_CHEMIN[k][3]);
      cx = LAB_CHEMIN[k][0] + (LAB_CHEMIN[k + 1][0] - LAB_CHEMIN[k][0]) * u;
      cy = LAB_CHEMIN[k][1] + (LAB_CHEMIN[k + 1][1] - LAB_CHEMIN[k][1]) * u;
      cap = LAB_CHEMIN[k][2] + (LAB_CHEMIN[k + 1][2] - LAB_CHEMIN[k][2]) * u;
      break;
    }
  float a = cap * 0.017453f, dx = cosf(a), dy = sinf(a), plx = -dy * 0.66f, ply = dx * 0.66f;
  float balance = sinf(t / 110.0f) * 2;                            // la marche fait osciller la vue
  int mi = HAUT / 2 + (int)balance;
  for (int y = 0; y < HAUT; y += 3)                                // plafond et sol
    g->fillRect(0, y, LARG, 3, y < mi ? melange(0x18C3, 0x0000, (float)y / mi) : melange(0x0000, 0x4A24, (float)(y - mi) / (HAUT - mi)));
  for (int col = 0; col < LARG / 2; col++) {
    float camX = 2.0f * col / (LARG / 2) - 1;
    float rx = dx + plx * camX, ry = dy + ply * camX;
    int mx = (int)cx, my = (int)cy;
    float ddx = fabsf(1 / (rx == 0 ? 1e-6f : rx)), ddy = fabsf(1 / (ry == 0 ? 1e-6f : ry));
    int sx = rx < 0 ? -1 : 1, sy = ry < 0 ? -1 : 1;
    float sdx = rx < 0 ? (cx - mx) * ddx : (mx + 1 - cx) * ddx;
    float sdy = ry < 0 ? (cy - my) * ddy : (my + 1 - cy) * ddy;
    int cote = 0;
    char c = '.';
    for (int pas = 0; pas < 32 && c == '.'; pas++) {
      if (sdx < sdy) { sdx += ddx; mx += sx; cote = 0; } else { sdy += ddy; my += sy; cote = 1; }
      c = labCase(mx, my);
    }
    float d = cote == 0 ? sdx - ddx : sdy - ddy;
    if (d < 0.05f) d = 0.05f;
    int h = (int)(HAUT / d);
    float wx = cote == 0 ? cy + d * ry : cx + d * rx;              // ou le rayon touche le mur
    wx -= floorf(wx);
    uint16_t base = c == 'P' ? 0xFEA0 : c == 'B' ? 0xA145 : 0x5AEB;
    if (cote) base = melange(base, 0x0000, 0.3f);
    if (wx < 0.06f || wx > 0.94f) base = melange(base, 0x0000, 0.5f);              // jointures
    if (c == 'P' && (wx > 0.45f && wx < 0.55f)) base = 0x9A20;                     // porte : deux battants
    uint16_t coul = melange(base, 0x0000, d / 7.0f);
    int y0 = mi - h / 2;
    g->fillRect(col * 2, y0 < 0 ? 0 : y0, 2, h > HAUT ? HAUT : h, coul);
  }
  g->fillRect(LARG / 2 - 1, HAUT / 2 - 6, 2, 12, 0x07E0);          // viseur
  g->fillRect(LARG / 2 - 6, HAUT / 2 - 1, 12, 2, 0x07E0);
}

// ---------- 7. Survol de relief en voxels (facon premiers simulateurs) ----------
float sinRapide(float x) {                                         // sinus par table : 160 colonnes x 90 pas par image
  static float table[256];
  static bool pret = false;
  if (!pret) { for (int i = 0; i < 256; i++) table[i] = sinf(i * 6.2832f / 256); pret = true; }
  int i = (int)(x * (256 / 6.2832f)) & 255;
  return table[i];
}

float relief(float x, float z) {
  return 30 * (sinRapide(x * 0.03f) + sinRapide(z * 0.025f + 1)) + 15 * sinRapide((x + z) * 0.07f) + 7 * sinRapide(x * 0.13f - z * 0.11f);
}

void animSurvol(unsigned long t) {
  const int hz = 72, colonnes = 160, lc = LARG / colonnes;
  float a = t / 5000.0f;                                           // virage lent
  float camX = t * 0.05f * cosf(a), camZ = t * 0.05f;
  float camH = relief(camX, camZ) + 70;
  if (camH < 60) camH = 60;
  for (int y = 0; y < hz + 40; y += 3) g->fillRect(0, y, LARG, 3, melange(0x2A5F, 0xFDB8, (float)y / (hz + 40)));
  g->fillCircle(380, hz - 10, 16, 0xFFF0);
  static int16_t ybuf[160];
  static float dirX[160], dirZ[160];
  for (int i = 0; i < colonnes; i++) {
    ybuf[i] = HAUT;
    float ang = a + (i / (float)colonnes - 0.5f) * 1.1f;
    dirX[i] = sinRapide(ang); dirZ[i] = sinRapide(ang + 1.5708f);
  }
  float dz = 1.0f;
  for (float z = 3; z < 320; z += dz, dz *= 1.03f) {
    float brume = z / 320;
    for (int i = 0; i < colonnes; i++) {
      float px = camX + dirX[i] * z, pz = camZ + dirZ[i] * z;
      float h = relief(px, pz);
      uint16_t c;
      if (h < -22) { h = -22; c = ((int)(px + pz + t / 50) & 8) ? 0x2B5C : 0x235A; }  // eau
      else if (h < -12) c = 0xE6B2;                                // sable
      else if (h < 25) c = ((int)(px * 0.3f) + (int)(pz * 0.3f)) & 1 ? 0x2D04 : 0x2484;
      else if (h < 48) c = 0x8B26;                                 // roche
      else c = 0xFFFF;                                             // neige
      int y = hz + (int)((camH - h) * 140 / z);
      if (y < ybuf[i]) {
        g->fillRect(i * lc, y < 0 ? 0 : y, lc, ybuf[i] - (y < 0 ? 0 : y), melange(c, 0xFDB8, brume * brume));
        ybuf[i] = y < 0 ? 0 : y;
      }
    }
  }
  g->drawFastHLine(LARG / 2 - 30, HAUT / 2 + 20, 22, 0xFFE0);    // horizon artificiel
  g->drawFastHLine(LARG / 2 + 8, HAUT / 2 + 20, 22, 0xFFE0);
  g->fillRect(LARG / 2 - 2, HAUT / 2 + 18, 4, 4, 0xFFE0);
}

// ---------- 10. Tonnerre : orage, marteau de guerre en 3D (faces pleines), frappe et eclairs ----------

// Petit moteur 3D a faces pleines : des pave assembles, faces cachees retirees, tri du plus loin au plus proche

void dessinerPaves(const Pave *p, int np, V3 pos, float ax, float ay, float az, float focale, int cy) {
  static const uint8_t F[6][4] = { { 0, 1, 3, 2 }, { 4, 6, 7, 5 }, { 0, 4, 5, 1 }, { 2, 3, 7, 6 }, { 0, 2, 6, 4 }, { 1, 5, 7, 3 } };
  struct Face { int x[4], y[4]; float z; uint16_t c; };
  static Face faces[6 * 8];
  int nf = 0;
  V3 L = { 0.45f, 0.7f, -0.55f };                                  // lumiere : d'en haut, vers la camera
  for (int k = 0; k < np && k < 8; k++) {
    V3 c[8], ctr = { 0, 0, 0 };
    for (int i = 0; i < 8; i++) {
      V3 q = { (i & 1) ? p[k].mx.x : p[k].mn.x, (i & 2) ? p[k].mx.y : p[k].mn.y, (i & 4) ? p[k].mx.z : p[k].mn.z };
      V3 r = tourner(q, ax, ay, az);
      c[i] = { r.x + pos.x, r.y + pos.y, r.z + pos.z };
      ctr.x += c[i].x / 8; ctr.y += c[i].y / 8; ctr.z += c[i].z / 8;
    }
    for (int f = 0; f < 6; f++) {
      V3 a = c[F[f][0]], b = c[F[f][1]], d = c[F[f][3]];
      V3 u = { b.x - a.x, b.y - a.y, b.z - a.z }, v = { d.x - a.x, d.y - a.y, d.z - a.z };
      V3 n = { u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x };
      V3 m = { 0, 0, 0 };
      for (int i = 0; i < 4; i++) { m.x += c[F[f][i]].x / 4; m.y += c[F[f][i]].y / 4; m.z += c[F[f][i]].z / 4; }
      if (n.x * (m.x - ctr.x) + n.y * (m.y - ctr.y) + n.z * (m.z - ctr.z) < 0) { n.x = -n.x; n.y = -n.y; n.z = -n.z; }   // normale vers l'exterieur
      if (n.x * m.x + n.y * m.y + n.z * m.z >= 0) continue;        // face tournee vers l'arriere
      float nn = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
      if (nn < 1e-6f) continue;
      float lum = 0.3f + 0.7f * fmaxf(0, (n.x * L.x + n.y * L.y + n.z * L.z) / nn);
      Face &fc = faces[nf];
      bool ok = true;
      for (int i = 0; i < 4; i++) ok &= projeter(c[F[f][i]], fc.x[i], fc.y[i], focale, cy);
      if (!ok) continue;
      fc.z = m.z; fc.c = melange(0x0000, p[k].coul, lum);
      nf++;
    }
  }
  for (int i = 1; i < nf; i++)                                     // tri par insertion, du plus loin au plus proche
    for (int j = i; j > 0 && faces[j].z > faces[j - 1].z; j--) { Face t = faces[j]; faces[j] = faces[j - 1]; faces[j - 1] = t; }
  for (int i = 0; i < nf; i++) {
    Face &f = faces[i];
    g->fillTriangle(f.x[0], f.y[0], f.x[1], f.y[1], f.x[2], f.y[2], f.c);
    g->fillTriangle(f.x[0], f.y[0], f.x[2], f.y[2], f.x[3], f.y[3], f.c);
  }
}

// Marteau : tete d'acier cerclee de deux bagues, manche gaine de cuir, pommeau
const Pave MARTEAU[] = {
  { { -1.10f, 0.50f, -0.55f }, { 1.10f, 1.50f, 0.55f }, 0xA534 },   // tete
  { { -0.85f, 0.42f, -0.62f }, { -0.62f, 1.58f, 0.62f }, 0x6B4D },  // bague gauche
  { { 0.62f, 0.42f, -0.62f }, { 0.85f, 1.58f, 0.62f }, 0x6B4D },    // bague droite
  { { -0.17f, -1.90f, -0.17f }, { 0.17f, 0.50f, 0.17f }, 0x8A22 },  // manche
  { { -0.26f, -2.15f, -0.26f }, { 0.26f, -1.90f, 0.26f }, 0x8C71 }, // pommeau
};

// Eclair : ligne brisee de (x0, y0) a (x1, y1), coeur blanc et halo bleu, une branche au milieu
void eclair(int x0, int y0, int x1, int y1, uint32_t graine, int ampl) {
  const int n = 12;
  int px = x0, py = y0, bx = 0, by = 0;
  for (int k = 1; k <= n; k++) {
    uint32_t h = hache(graine + k * 131);
    int x = x0 + (x1 - x0) * k / n + (k < n ? (int)(h % (2 * ampl + 1)) - ampl : 0);
    int y = y0 + (y1 - y0) * k / n;
    traitNeon(px, py, x, y, 0xFFFF);
    g->drawLine(px + 2, py, x + 2, y, 0x5DDF);
    g->drawLine(px - 2, py, x - 2, y, 0x5DDF);
    if (k == n / 2) { bx = x; by = y; }
    px = x; py = y;
  }
  uint32_t h = hache(graine + 7);                                  // branche
  int ex = bx + ((h & 1) ? 1 : -1) * (30 + h % 40), ey = by + 30 + (h >> 8) % 30;
  int qx = bx, qy = by;
  for (int k = 1; k <= 5; k++) {
    int x = bx + (ex - bx) * k / 5 + (int)(hache(graine + 900 + k) % 13) - 6, y = by + (ey - by) * k / 5;
    traitNeon(qx, qy, x, y, 0xBEFF);
    qx = x; qy = y;
  }
}

void animTonnerre(unsigned long t) {
  int secousse = (t > 4300 && t < 4900) ? (int)(hache(t / 30) % 9) - 4 : 0;
  int cy = HAUT / 2 + secousse;
  // ciel d'orage, eclair de fond de temps en temps
  bool flashFond = (hache(t / 650 + 77) % 4 == 0) && (t % 650 < 90);
  for (int y = 0; y < 204; y += 4) g->fillRect(0, y, LARG, 4, melange(flashFond ? 0x4A6F : 0x0843, flashFond ? 0x8C9F : 0x2967, (float)y / 196));
  for (int k = 0; k < 22; k++) {                                   // nuages qui roulent
    uint32_t h = hache(k + 3000);
    int x = (int)((h % (LARG + 160)) + t / (18 + h % 10)) % (LARG + 160) - 80;
    int y = 10 + (h >> 10) % 60, r = 26 + (h >> 18) % 24;
    g->fillCircle(x, y, r, flashFond ? 0x528D : 0x18E5);
    g->fillCircle(x + 8, y - 6, r - 10, flashFond ? 0x632F : 0x2126);
  }
  if (flashFond) eclair(60 + hache(t / 650) % 360, 0, 40 + hache(t / 650 + 5) % 400, 150, t / 650, 14);
  g->fillRect(0, 196 + secousse, LARG, HAUT, 0x2104);              // sol rocheux
  for (int k = 0; k < 9; k++) g->fillRect(hache(k + 50) % LARG, 200 + hache(k + 60) % 18 + secousse, 30 + hache(k + 70) % 40, 2, 0x31A6);
  for (int k = 0; k < 70; k++) {                                   // pluie en biais
    uint32_t h = hache(k + 6000);
    int x = (int)((h % (LARG + 60)) + t / 4) % (LARG + 60) - 30, y = (int)(((h >> 9) % 230) + t / 2) % 230 - 10;
    g->drawLine(x, y, x - 4, y + 12, 0x4A8F);
  }
  // trajectoire du marteau
  if (t >= 600) {
    V3 pos; float ax, ay, az;
    float ay32 = 3200 / 110.0f, az32 = sinf(3200 / 500.0f) * 0.5f;
    if (t < 3200) {
      float s = (t - 600) / 2600.0f; s = s * s * (3 - 2 * s);
      pos = { sinf(t / 700.0f) * 1.4f * (1 - s), 0.3f, 26 - 21 * s };
      ax = 0.3f; ay = t / 110.0f; az = sinf(t / 500.0f) * 0.5f;
    } else if (t < 4000) {                                         // il monte et se retourne, tete en bas
      float u = (t - 3200) / 800.0f; u = u * u * (3 - 2 * u);
      pos = { 0, 0.3f + 1.3f * u, 5 };
      ax = 0.3f - 0.15f * u; ay = ay32 + u * 2.0f; az = az32 + (3.1416f - az32) * u;
    } else {                                                       // la frappe
      float u = t < 4300 ? (t - 4000) / 300.0f : 1;
      pos = { 0, 1.6f - 2.3f * u * u, 5 };
      ax = 0.15f; ay = ay32 + 2.0f; az = 3.1416f;
    }
    if (t >= 4300) {                                               // onde de choc et fissures
      unsigned long d = t - 4300;
      int ix, iy;
      projeter({ 0, -2.2f, 5 }, ix, iy, 220, cy);
      if (d < 900) g->drawEllipse(ix, iy, 20 + d / 3, 4 + d / 20, d < 450 ? 0xBEFF : 0x5DDF);
      for (int k = 0; k < 7; k++) {
        float a = 3.1416f + k * 0.45f - 0.1f;
        int lg = (int)fminf(d / 6.0f, 60 + hache(k) % 40);
        g->drawLine(ix, iy, ix + (int)(cosf(a) * lg * 2), iy + (int)(-sinf(a) * lg * 0.25f) + 3, 0x0000);
      }
    }
    dessinerPaves(MARTEAU, 5, pos, ax, ay, az, 220, cy);
    if (t >= 4300 && t < 5200) {                                   // eclairs qui tombent sur le marteau
      int hx, hy;
      projeter({ pos.x, pos.y + 1.8f, pos.z }, hx, hy, 220, cy);
      uint32_t s = t / 70;
      eclair(80 + hache(s) % 80, 0, hx - 8, hy, s * 3, 18);
      eclair(LARG - 80 - hache(s + 1) % 80, 0, hx + 8, hy, s * 3 + 1, 18);
      if ((t / 70) % 3 == 0) eclair(hx + (int)(hache(s + 2) % 60) - 30, 0, hx, hy, s * 3 + 2, 10);
      if (t < 4420) g->fillRect(0, 0, LARG, HAUT, 0xFFFF);        // eclat blanc de l'impact
    }
    if (t >= 4300 && t < 4340) {                                   // gerbe d'etincelles
      int hx, hy;
      projeter({ 0, -2.0f, 5 }, hx, hy, 220, cy);
      for (int k = 0; k < 40 && nbPart < NB_PARTICULES; k++) {
        float a = 3.1416f + (hache(k + 40) % 1000) / 1000.0f * 3.1416f, v = 2 + (hache(k + 90) % 100) / 25.0f;
        part[nbPart++] = { (float)hx, (float)hy, cosf(a) * v, sinf(a) * v, 26, 26, (uint16_t)(k % 3 ? 0xBEFF : 0xFFE0) };
      }
    }
    if (t >= 5200 && t < 6400 && (t / 90) % 2) {                   // arcs residuels autour de la tete
      int hx, hy;
      projeter({ pos.x, pos.y - 1.0f, pos.z }, hx, hy, 220, cy);
      eclair(hx - 40, hy - 10, hx + 40, hy + 10, t / 90, 8);
    }
  }
  bougerParticules(0.15f, HAUT);
}

bool lancerIntermede() {
  if (!choisirInfo()) return false;
  lancerScene(PREMIERE_ANIM, NB_ANIMS - 1);
  return true;
}

// Hauteur ou se passe l'action de chaque scene : la tranche montree dans le bandeau est centree dessus
int centreScene(int a) {
  switch (a) {
    case 4: return 104;          // vaisseau et etoiles
    case 5: return 86;           // montagnes, soleil, diamant et debut de la grille
    case 6: return 116;          // couloir
    case 7: return 132;          // relief au ras de l'horizon
    case 8: return 182;          // route et voitures
    default: return 176;         // le marteau qui tombe, puis l'impact au sol
  }
}

// Fin d'animation : le bandeau s'eteint puis la valeur s'allume, colonne par colonne depuis le centre
#define T_VALEUR_MS (DUREE_ANIM_MS - 2600)
void dessinerValeurBandeau(unsigned long d) {
  int n = animTexte.length();
  int pas = PAS_BANDEAU;
  while (pas > 3 && (n * 6 - 1) > (COLS_BANDEAU * PAS_BANDEAU) / pas) pas--;
  int cols = (COLS_BANDEAU * PAS_BANDEAU) / pas;
  int y = Y_BANDEAU + (8 * PAS_BANDEAU - 8 * pas) / 2;
  g->fillRect(X_BANDEAU - PAS_BANDEAU, Y_BANDEAU, (COLS_BANDEAU + 2) * PAS_BANDEAU, 8 * PAS_BANDEAU, C_PANNEAU);
  static uint8_t b[MAX_COL_TXT], te[MAX_COL_TXT];
  int nb = composer(animTexte, animTeinte, b, te, 0, MAX_COL_TXT);
  if (nb > 0) nb--;
  int depuis = -(cols - nb) / 2;
  int ouvert = (int)(d / 6);                          // colonnes allumees de part et d'autre du centre
  for (int c = 0; c < nb; c++) if (abs(c - nb / 2) > ouvert) b[c] = 0;
  grilleLed(X_BANDEAU, y, cols, pas, b, te, nb, depuis, false);
}

// Renvoie false quand l'animation est terminee
bool dessinerAnimation() {
  unsigned long t = millis() - tAnim;
  if (t >= DUREE_ANIM_MS) return false;
  if (tImage && millis() - tImage < 30) return true;    // une trentaine d'images par seconde au plus
  tImage = millis();
  if (t >= T_VALEUR_MS) {                              // fin : la valeur seule, sur le bandeau
    dessinerValeurBandeau(t - T_VALEUR_MS);
    envoyerZone(X_BANDEAU, Y_BANDEAU, COLS_BANDEAU * PAS_BANDEAU, 8 * PAS_BANDEAU);
    return true;
  }
  // la scene est dessinee en entier dans l'image en memoire, mais seule une tranche de la hauteur du
  // bandeau part a l'ecran, a la place du bandeau : l'heure, la meteo et l'actualite restent affichees
  switch (anim) {
    case 4: animHyperespace(t); break;
    case 5: animGrille(t); break;
    case 6: animLabyrinthe(t); break;
    case 7: animSurvol(t); break;
    case 8: animRoute3D(t); break;
    case 9: animManga(t); break;
    default: animTonnerre(t); break;
  }
  int h = 8 * PAS_BANDEAU, y0 = centreScene(anim) - h / 2;
  if (y0 < 0) y0 = 0;
  if (y0 > HAUT - h) y0 = HAUT - h;
  if (spriteOk) spr.pushSprite(X_BANDEAU, Y_BANDEAU, X_BANDEAU, y0, COLS_BANDEAU * PAS_BANDEAU, h);
  return true;
}

// Appui long : une scene avec une info au hasard, ou (une fois sur deux) la valeur qui bouge le plus
void demonstration() {
  if (page != 0) return;
  int i = -1; float mieux = -1;
  {
    Verrou v;
    for (int k = 0; k < nbValeurs; k++)
      if (connu(valeurs[k].var) && fabsf(valeurs[k].var) > mieux) { mieux = fabsf(valeurs[k].var); i = k; }
  }
  if (i >= 0 && random(2)) lancerAnimation(i);
  else if (!lancerIntermede()) { animTexte = "COMPAGNON " VERSION; animTeinte = L_AMBRE; lancerScene(PREMIERE_ANIM, NB_ANIMS - 1); }
}

// ======================= Tactile =======================

bool doigtPose = false, axeLongX = false, appuiLongFait = false;
int xDebut = 0, xAct = 0;
unsigned long tDebut = 0, tToucher = 0;
bool aDessiner = true;

unsigned long tEcranBourse = 0;
void changerPage(int sens) {
  page = (page + (sens > 0 ? 1 : NB_PAGES - 1)) % NB_PAGES;
  ecranBourse = 0; tEcranBourse = millis();
  aDessiner = true;
}

void lireTactile() {
  static unsigned long tLecture = 0;
  if (!touchOk || millis() - tLecture < 15) return;
  tLecture = millis();
  int16_t bx[1], by[1];
  bool doigt = touch.getPoint(bx, by, 1) > 0;
  if (doigt) {
    if (bx[0] > 300) axeLongX = true;
    if (by[0] > 300) axeLongX = false;
    int tx = axeLongX ? bx[0] : by[0];
    if (TOUCH_INVERSER_X) tx = LARG - 1 - tx;
    xAct = tx;
    if (!doigtPose) { doigtPose = true; appuiLongFait = false; xDebut = tx; tDebut = millis(); }
    else if (!appuiLongFait && anim < 0 && millis() - tDebut > APPUI_LONG_MS && abs(xAct - xDebut) < DIST_BALAYAGE) {
      appuiLongFait = true;
      demonstration();
    }
    return;
  }
  if (!doigtPose) return;
  doigtPose = false;
  tToucher = millis();
  if (appuiLongFait) return;
  if (anim >= 0) { finirAnimation(); aDessiner = true; return; }    // un toucher arrete l'animation
  int dx = xAct - xDebut;
  if (millis() - tDebut < 1200 && abs(dx) > DIST_BALAYAGE) changerPage(dx < 0 ? 1 : -1);
  else changerPage(1);
}

// ======================= Coeur 0 : ecran et tactile =======================

void setup() {
  recursive_mutex_init(&verrouDonnees);
  Serial.begin(115200);
  delay(1500);                                      // laisse le temps d'ouvrir le moniteur serie
  Serial.printf("Compagnon %s - demarrage%s\n", VERSION, watchdog_caused_reboot() ? " (apres un redemarrage du watchdog)" : "");
  randomSeed(rp2040.hwrand32());
  Wire.setSDA(BOARD_I2C_SDA);
  Wire.setSCL(BOARD_I2C_SCL);
  Wire.begin();
  preparerEcran();

  tft.begin();
  tft.setRotation(1);
  tft.fillScreen(C_PANNEAU);
  spr.setColorDepth(16);
  spriteOk = (spr.createSprite(LARG, HAUT) != nullptr);
  if (spriteOk) g = &spr;

  if (PMU.init(Wire, BOARD_I2C_SDA, BOARD_I2C_SCL, SY6970_SLAVE_ADDRESS)) {
    PMU.enableADCMeasure();
    PMU.setInputCurrentLimit(LIMITE_USB_MA);
    PMU.setChargeTargetVoltage(TENSION_CIBLE_MV);
    PMU.setPrechargeCurr(COURANT_PRECHARGE);
    PMU.setChargerConstantCurr(COURANT_CHARGE);
    PMU.disableOTG();
    PMU.enableCharge();
  }

  if (xlOk) {
    xlBroche(EXPAND_TOUCH_RST, false); delay(30);
    xlBroche(EXPAND_TOUCH_RST, true);  delay(50);
    xlBroche(EXPAND_WIFI_EN, true);                 // alimente le module Wi-Fi ; le bus I2C reste au coeur 0
  }
  touchOk = touch.begin(Wire, CST226SE_SLAVE_ADDRESS, BOARD_I2C_SDA, BOARD_I2C_SCL);

  preparerValeurs();
  { Verrou v; composerBandeau(); composerMessages(); }
  setLuminosite(LUM_JOUR);
  Serial.printf("ecran %s, tactile %s\n", spriteOk ? "ok" : "sans sprite", touchOk ? "ok" : "absent");
#if WATCHDOG
  rp2040.wdt_begin(8000);
#endif
  coeur0Pret = true;                                // le coeur 1 peut demarrer le reseau
}

uint32_t versionVue = 0xFFFFFFFF;
unsigned long tDefil = 0;
int derniereMinute = -2;

void loop() {
#if WATCHDOG
  rp2040.wdt_reset();                           // nourri par le coeur 0 seulement : il ne bloque jamais longtemps
#endif
  {                                             // le coeur 1 ne tourne plus : rien ne se mettra plus a jour
    unsigned long b = battementCoeur1;
    if (b && millis() - b > COEUR1_MUET_S * 1000UL) {
      Serial.printf("[SURVEILLANCE] coeur 1 bloque depuis %lu s : redemarrage\n", (millis() - b) / 1000);
      delay(100);
      rp2040.reboot();
    }
  }
  if (demandeRelanceModule) {                   // demande du coeur 1 : le bus I2C appartient au coeur 0
    if (xlOk) { xlBroche(EXPAND_WIFI_EN, false); delay(400); xlBroche(EXPAND_WIFI_EN, true); }
    demandeRelanceModule = false;
  }
  lireTactile();
  unsigned long m = millis();

  // une animation au plus toutes les ANIM_ECART_MIN minutes, sur le panneau seulement :
  // d'abord une alerte en attente, sinon un intermede (pas la nuit)
  if (!tDerniereAnim) tDerniereAnim = m - ANIM_ECART_MIN * 60000UL + 180000UL;   // la premiere : 3 min apres le demarrage
  if (anim < 0 && page == 0 && m - tDerniereAnim >= ANIM_ECART_MIN * 60000UL) {
    int i = -1;
    {
      Verrou v;
      while (nbAlertes && i < 0) {
        int k = fileAlertes[0];
        for (int j = 1; j < nbAlertes; j++) fileAlertes[j - 1] = fileAlertes[j];
        nbAlertes--;
        if (ALERTE_NUIT || !estLaNuit()) i = k;     // la nuit : alerte oubliee
      }
    }
    if (i >= 0) lancerAnimation(i);
    else if (INTERMEDE && !estLaNuit()) lancerIntermede();
    if (anim >= 0) tDerniereAnim = m;
    else tDerniereAnim = m - ANIM_ECART_MIN * 60000UL + 60000UL;      // rien a montrer : on revoit dans 1 min
  }
  if (anim >= 0) {
    if (!dessinerAnimation()) { finirAnimation(); aDessiner = true; }
    else {
      animerLigne(ligneMeteo, m);                     // l'heure, la meteo et l'actualite continuent autour
      animerLigne(ligneInfos, m);
      delay(2);
      return;
    }
  }

  // retour au panneau apres RETOUR_S sans toucher
  if (page != 0 && m - tToucher > RETOUR_S * 1000UL) { page = 0; aDessiner = true; }

  // nouvelles donnees : le bandeau sera recompose a la fin de son tour, pour ne pas sauter. Sur le panneau,
  // seules les deux lignes de messages sont redessinees (un cours arrive toutes les 4 s : redessiner tout
  // l'ecran a chaque fois ferait hoqueter le bandeau). Tout est redessine si le Wi-Fi a change ou sur une page.
  static bool lignesARefaire = false;
  if (versionDonnees != versionVue) {
    versionVue = versionDonnees;
    Verrou v;
    bandeauARefaire = true;
    composerMessages();
    if (page != 0 || wifiOk != wifiDessine) aDessiner = true;
    else lignesARefaire = true;
  }
  int hm = heureHHMM();
  if (hm != derniereMinute) { derniereMinute = hm; aDessiner = true; choisirTheme(); }

  setLuminosite(estLaNuit() ? LUM_NUIT : LUM_JOUR);

  if (page == 3 && m - tEcranBourse > BOURSE_PAGE_S * 1000UL) {      // valeurs suivantes
    tEcranBourse = m;
    int nbE;
    { Verrou v; nbE = nbEcransBourse(); }
    if (nbE > 1) { ecranBourse = (ecranBourse + 1) % nbE; aDessiner = true; }
  }
  if (page != 0) {
    if (aDessiner) { dessinerPageDetail(); aDessiner = false; }
    delay(20);
    return;
  }

  // ---- panneau de gare ----
  if (aDessiner) {
    dessinerPanneau();
    envoyerTout();
    aDessiner = false;
    lignesARefaire = false;
  } else if (lignesARefaire) {
    lignesARefaire = false;
    Verrou v;
    dessinerLigne(ligneMeteo, ligneMeteo.roule, ligneMeteo.decal);
    envoyerLigne(ligneMeteo);
    dessinerLigne(ligneInfos, ligneInfos.roule, ligneInfos.decal);
    envoyerLigne(ligneInfos);
  }
  if (m - tDefil >= DEFIL_MS) {
    tDefil = m;
    bandeauPx += DEFIL_PX;
    if (bandeauPx >= bandeauNb * PAS_BANDEAU) {        // fin du tour : nouveau texte si les cours ont change
      bandeauPx -= bandeauNb * PAS_BANDEAU;
      if (bandeauARefaire) { Verrou v; composerBandeau(); bandeauPx = 0; }
    }
    { Verrou v; dessinerBandeau(); }
    envoyerZone(X_BANDEAU, Y_BANDEAU, COLS_BANDEAU * PAS_BANDEAU, 8 * PAS_BANDEAU);
  }
  // meteo en haut, actualite en bas
  animerLigne(ligneMeteo, m);
  animerLigne(ligneInfos, m);
  delay(1);
}

// ======================= Coeur 1 : reseau =======================

unsigned long tStation = 0, tMeteo = 0, tBourse = 0, tNtp = 0, tInfos = 0;
bool premierTour = true;

void setup1() {
  while (!coeur0Pret) delay(10);
  battementCoeur1 = millis();                     // surveille des le demarrage (Wi-Fi bloque compris)
  preparerWiFi();
  Serial.printf("[%lus] Wi-Fi %s\n", millis() / 1000, wifiOk ? "connecte" : (wifiModule ? "non connecte" : "module muet"));
  versionDonnees++;
  synchroniserHeure();
  tNtp = millis();
}

void loop1() {
  battementCoeur1 = millis();
  surveillerWiFi();
  if (wifiRevenu) {
    wifiRevenu = false;
    echecsBourse = 0; pauseBourse = 0;                 // les echecs venaient de la coupure
    { Verrou v; if (bourseEtat == BOURSE_INJOIGNABLE || bourseEtat == BOURSE_BLOQUEE) bourseEtat = BOURSE_OK; versionDonnees++; }
    premierTour = true; tBourse = 0; tInfos = 0;
    if (!heureOk) synchroniserHeure();
  }
  unsigned long m = millis();
  if (wifiOk) {
    if (premierTour || m - tStation > STATION_S * 1000UL)      { lireStation(); tStation = millis(); }
    else if (!meteo.tLu ? m - tMeteo > 60000UL : m - tMeteo > METEO_S * 1000UL) { lireMeteo(); tMeteo = millis(); }
    else if (m - tBourse > (AVEC_RELAIS ? RELAIS_S : viaYahoo() ? BOURSE_YAHOO_S : BOURSE_S) * 1000UL) {
      if (AVEC_RELAIS) lireBourseRelais(); else lireBourseSuivante();
      tBourse = millis();
    }
    else if (!heureOk ? m - tNtp > 60000UL : m - tNtp > NTP_S * 1000UL) { synchroniserHeure(); tNtp = millis(); }
    else if (AVEC_INFOS && (tInfos == 0 ? m > 20000UL : m - tInfos > INFOS_S * 1000UL)) { lireInfos(); tInfos = millis(); if (!tInfos) tInfos = 1; }
    if (premierTour) { lireMeteo(); tMeteo = millis(); premierTour = false; }
  }
  delay(50);
}
