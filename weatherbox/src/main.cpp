#include <Arduino.h>
/*
 * Station capteurs - DFRobot DFR1154 (ESP32-S3), sans ecran
 *
 *   BME280 (temperature, humidite, pression) + BH1750 (lumiere) en I2C
 *   Wi-Fi natif : page web sur http://station.local/ et JSON sur /json pour Home Assistant
 *   Prevision Zambretti (meme algorithme que la version T-Pico 2350)
 *
 *
 *   Le JSON a les memes champs que la T-Pico : l'integration REST de Home Assistant
 *   n'a rien a changer. "battery" vaut null (pas de circuit de batterie sur ce module).
 */

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Wire.h>
#include <Adafruit_BME280.h>

#define VERSION        "S3-4"

// ---- Reglages personnels : Wi-Fi et altitude, dans config.h (copie de config.example.h, jamais publiee) ----
#include "config.h"

// ---- Branchement du bus I2C (Gravity : GPIO43 = TX, GPIO44 = RX) ----
#define I2C_SDA        43
#define I2C_SCL        44

#define ZAMB_SEUIL     1.6f       // variation de pression (hPa / 3 h) : monte / descend
#define LENT_N         18         // 18 points
#define LENT_MS        600000UL   // un point toutes les 10 min = 3 h d'historique
#define MESURE_MS      2000UL
#define BH1750_ADDR    0x23


Adafruit_BME280 bme;
WebServer serveur(80);

bool bmeOk = false, luxOk = false;
float temperature = NAN, humidite = NAN, pression = NAN, lux = NAN;

// ---------- Prevision Zambretti ----------
float presLent[LENT_N];
int   nLent = 0;
unsigned long dernierLent = 0;
float tendance = 0;
bool  tendanceValide = false;
int   zCode = 0;

const char *ZTXT[33] = {
  "Analyse en cours",
  "Beau temps stable", "Beau temps", "Beau, se gatant", "Assez beau, averses",
  "Averses, instable", "Instable, pluie", "Pluie par moments", "Pluie, tres instable",
  "Tres instable, pluie",
  "Beau temps stable", "Beau temps", "Beau, averses possibles", "Assez beau, averses",
  "Averses, eclaircies", "Variable, un peu pluie", "Instable, pluie", "Pluie frequente",
  "Tres instable, pluie", "Orage, forte pluie",
  "Beau temps stable", "Beau temps", "Devient beau", "Assez beau, ca s'ameliore",
  "Assez beau, averse tot", "Averses puis mieux", "Variable, s'ameliore",
  "Instable, mieux ensuite", "Instable, s'ameliore", "Instable, eclaircies",
  "Tres instable, eclaircies", "Orage, s'ameliore", "Orage, forte pluie"
};

const char *texteMeteo() { return zCode ? ZTXT[zCode] : "Analyse en cours"; }

float pressionMer(float p) {
  return p * powf(1.0f - (0.0065f * ALTITUDE_M) / 288.15f, -5.257f);
}

void majPrevision() {
  if (isnan(pression)) return;
  float p = pressionMer(pression);

  if (nLent == 0 || millis() - dernierLent >= LENT_MS) {
    dernierLent = millis();
    if (nLent < LENT_N) presLent[nLent++] = p;
    else {
      for (int k = 1; k < LENT_N; k++) presLent[k - 1] = presLent[k];
      presLent[LENT_N - 1] = p;
    }
  }
  if (nLent >= 2) {
    float duree_h = (nLent - 1) * (LENT_MS / 3600000.0f);
    tendance = (p - presLent[0]) * (3.0f / duree_h);
    tendanceValide = (duree_h >= 0.5f);
  }
  if (!tendanceValide) { zCode = 0; return; }

  int z;
  if (tendance <= -ZAMB_SEUIL)      z = constrain((int)floorf(127.0f - 0.12f * p),  1,  9);
  else if (tendance >= ZAMB_SEUIL)  z = constrain((int)floorf(185.0f - 0.16f * p), 20, 32);
  else                              z = constrain((int)floorf(144.0f - 0.13f * p), 10, 19);
  zCode = z;
}

// ---------- Capteurs ----------
bool presentI2C(uint8_t adr) {
  Wire.beginTransmission(adr);
  return Wire.endTransmission() == 0;
}

void reglerBme() {
  // pression x16 + filtre x16 : mesure stable ; une mesure toutes les 500 ms
  bme.setSampling(Adafruit_BME280::MODE_NORMAL,
                  Adafruit_BME280::SAMPLING_X2, Adafruit_BME280::SAMPLING_X16,
                  Adafruit_BME280::SAMPLING_X1, Adafruit_BME280::FILTER_X16,
                  Adafruit_BME280::STANDBY_MS_500);
}

void initCapteurs() {
  Wire.begin(I2C_SDA, I2C_SCL);
  Wire.setClock(100000);
  if (presentI2C(0x77))      bmeOk = bme.begin(0x77, &Wire);
  else if (presentI2C(0x76)) bmeOk = bme.begin(0x76, &Wire);
  if (bmeOk) {
    reglerBme();
  }
  if (presentI2C(BH1750_ADDR)) {
    Wire.beginTransmission(BH1750_ADDR); Wire.write(0x01); Wire.endTransmission();   // power on
    Wire.beginTransmission(BH1750_ADDR); Wire.write(0x10); Wire.endTransmission();   // mesure continue 1 lx
    luxOk = true;
  }
  Serial.printf("BME280 : %s, BH1750 : %s\n", bmeOk ? "ok" : "absent", luxOk ? "ok" : "absent");
}

float lireLux() {
  if (Wire.requestFrom((uint8_t)BH1750_ADDR, (uint8_t)2) != 2) return NAN;
  uint16_t raw = (uint16_t)Wire.read() << 8;
  raw |= Wire.read();
  return raw / 1.2f;
}

// ---------- Traitement des mesures ----------
// Moyenne glissante exponentielle avec rejet des valeurs aberrantes :
// un saut plus grand que "saut" est ignore, sauf s'il se confirme 3 mesures de suite.
struct Lisse {
  float v = NAN;
  int   rejets = 0;
  void ajoute(float x, float alpha, float saut) {
    if (isnan(x)) return;
    if (isnan(v)) { v = x; rejets = 0; return; }
    if (saut > 0 && fabsf(x - v) > saut && ++rejets < 3) return;
    if (rejets >= 3) v = x;                    // vrai changement : on s'aligne
    else v += alpha * (x - v);
    rejets = 0;
  }
  void vide() { v = NAN; rejets = 0; }
};
Lisse lTemp, lHum, lPres, lLux;
int echecsBme = 0, echecsLux = 0;

float pointRosee(float t, float h) {           // formule de Magnus
  if (isnan(t) || isnan(h) || h <= 0) return NAN;
  float g = logf(h / 100.0f) + 17.62f * t / (243.12f + t);
  return 243.12f * g / (17.62f - g);
}

float humiditeAbsolue(float t, float h) {      // g/m3
  if (isnan(t) || isnan(h)) return NAN;
  return 216.7f * (h / 100.0f * 6.112f * expf(17.62f * t / (243.12f + t))) / (273.15f + t);
}

void mesurer() {
  static unsigned long t = 0;
  if (millis() - t < MESURE_MS) return;
  t = millis();

  if (bmeOk) {
    float bt = bme.readTemperature(), bh = bme.readHumidity(), bp = bme.readPressure() / 100.0f;
    bool valide = !isnan(bt) && !isnan(bh) && !isnan(bp)
               && bt > -40 && bt < 85 && bh >= 0 && bh <= 100 && bp > 300 && bp < 1100;
    if (valide) {
      echecsBme = 0;
      lTemp.ajoute(bt, 0.25f, 2.0f);           // 2 degres d'un coup en 2 s : suspect
      lHum.ajoute(bh, 0.25f, 10.0f);
      lPres.ajoute(bp, 0.20f, 3.0f);
    } else if (++echecsBme >= 5) {             // capteur muet : plus de valeur perimee
      lTemp.vide(); lHum.vide(); lPres.vide();
      if (echecsBme % 15 == 5) {               // nouvelle tentative toutes les 30 s
        Serial.println("BME280 : nouvelle initialisation");
        if (bme.init()) reglerBme();
      }
    }
  }
  if (luxOk) {
    float bl = lireLux();
    if (!isnan(bl)) { echecsLux = 0; lLux.ajoute(bl, 0.5f, 0); }   // la lumiere change vraiment d'un coup
    else if (++echecsLux >= 5) lLux.vide();
  }
  temperature = lTemp.v; humidite = lHum.v; pression = lPres.v; lux = lLux.v;
  majPrevision();
}

// ---------- Web ----------
const char PAGE[] = R"HTML(
<!DOCTYPE html><html lang=fr><head><meta charset=utf-8><meta name=viewport content='width=device-width,initial-scale=1'><title>Station DFR1154</title><style>
*{box-sizing:border-box;margin:0}
body{font:16px/1.4 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;background:#070b16 radial-gradient(1000px 520px at 15% -10%,#17386e,#070b16 62%) no-repeat;color:#e8eefc;min-height:100vh;padding:24px 16px}
main{max-width:720px;margin:0 auto}
header{display:flex;justify-content:space-between;align-items:center;margin-bottom:20px}
h1{font-size:13px;font-weight:600;letter-spacing:.12em;text-transform:uppercase;color:#9fb3d9}
#st{font-size:13px;color:#8aa0c8}
.dot{display:inline-block;width:9px;height:9px;border-radius:50%;background:#f55;margin-right:8px}
.ok .dot{background:#3ddc84;box-shadow:0 0 10px #3ddc84}
.hero{padding:30px 28px;border-radius:26px;background:linear-gradient(135deg,#1d3f7a,#0d1c3b);border:1px solid #ffffff18;margin-bottom:14px}
.t{font-size:72px;font-weight:700;letter-spacing:-.04em;line-height:1}
.t small{font-size:24px;color:#9fb3d9;font-weight:500;letter-spacing:0}
.hero p{margin-top:10px;color:#bccaea;font-size:17px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:14px}
.c{padding:18px;border-radius:22px;background:#ffffff0d;border:1px solid #ffffff14}
.c span{display:block;font-size:11px;letter-spacing:.12em;text-transform:uppercase;color:#8aa0c8}
.c b{display:block;margin-top:8px;font-size:30px;font-weight:650;letter-spacing:-.02em}
.c i{font-style:normal;font-size:14px;color:#8aa0c8;font-weight:400}
.bar{height:7px;border-radius:7px;background:#ffffff14;margin-top:12px;overflow:hidden}
.bar u{display:block;height:100%;width:0;background:linear-gradient(90deg,#3d9bff,#7fd0ff);transition:width .6s}
footer{margin-top:24px;text-align:center;font-size:12px;color:#5f7399}
</style></head><body><main>
<header><h1>Station DFR1154</h1><div id=st><i class=dot></i><span id=stt>connexion...</span></div></header>
<section class=hero><div class=t><span id=temp>--</span><small> &deg;C</small></div><p id=fc>Analyse en cours</p></section>
<section class=grid>
<div class=c><span>Humidit&eacute;</span><b><em id=hum style=font-style:normal>--</em> <i>%</i></b><div class=bar><u id=bh></u></div></div>
<div class=c><span>Pression</span><b><em id=pr style=font-style:normal>--</em> <i>hPa</i></b></div>
<div class=c><span>Lumi&egrave;re</span><b><em id=lx style=font-style:normal>--</em> <i>lx</i></b></div>
</section>
<footer>Firmware %V%</footer></main>
<script>
var $=function(i){return document.getElementById(i)};
function f(v,d){return v==null?'--':Number(v).toFixed(d)}
function tick(){fetch('/json').then(function(r){return r.json()}).then(function(j){
$('temp').textContent=f(j.temperature,1);$('hum').textContent=f(j.humidity,0);
$('bh').style.width=(j.humidity||0)+'%';$('pr').textContent=f(j.pressure,0);$('lx').textContent=f(j.lux,0);
$('fc').textContent=j.forecast;
$('st').className='ok';$('stt').textContent='En ligne '+new Date().toLocaleTimeString('fr-FR');
}).catch(function(){$('st').className='';$('stt').textContent='Hors ligne'})}
tick();setInterval(tick,5000);
</script></body></html>
)HTML";

String num(float v, int d) {
  return isnan(v) ? String("null") : String(v, d);
}

void pageAccueil() {
  String p(PAGE);
  p.replace("%V%", VERSION);
  serveur.send(200, "text/html; charset=utf-8", p);
}

void pageJson() {
  String j = "{\"temperature\":" + num(temperature, 1)
           + ",\"humidity\":" + num(humidite, 1)
           + ",\"pressure\":" + num(pression, 1)
           + ",\"lux\":" + num(lux, 0)
           + ",\"dew_point\":" + num(pointRosee(temperature, humidite), 1)
           + ",\"abs_humidity\":" + num(humiditeAbsolue(temperature, humidite), 1)
           + ",\"pressure_sea\":" + num(isnan(pression) ? NAN : pressionMer(pression), 1)
           + ",\"trend\":" + num(tendanceValide ? tendance : NAN, 1)
           + ",\"battery\":null,\"usb\":true"
           + ",\"forecast\":\"" + texteMeteo() + "\""
           + ",\"rssi\":" + String(WiFi.RSSI())
           + ",\"uptime\":" + String(millis() / 1000UL)
           + ",\"version\":\"" VERSION "\"}";
  serveur.send(200, "application/json", j);
}

// ---------- Wi-Fi ----------
void connecterWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Wi-Fi");
  unsigned long t = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t < 15000) { delay(250); Serial.print("."); }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print(" connecte, IP ");
    Serial.println(WiFi.localIP());
    if (MDNS.begin("station")) Serial.println("http://station.local/");
  } else {
    Serial.printf(" pas encore connecte (statut %d, reseau 2.4 GHz requis)\n", (int)WiFi.status());
  }
}

void surveillerWiFi() {
  static unsigned long t = 0;
  if (millis() - t < 10000) return;
  t = millis();
  if (WiFi.status() != WL_CONNECTED) WiFi.reconnect();
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("Station DFR1154 " VERSION);
  initCapteurs();
  serveur.on("/", pageAccueil);
  serveur.on("/index.html", pageAccueil);
  serveur.on("/json", pageJson);
  serveur.onNotFound([]() { serveur.send(404, "text/plain", "404"); });
  if (WIFI_SSID[0] != 0) connecterWiFi();
  serveur.begin();
}

void loop() {
  mesurer();
  surveillerWiFi();
  serveur.handleClient();
}
