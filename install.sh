#!/usr/bin/env bash
# Installateur Linux : outils, acces USB, reglages (config.h) et flash des deux cartes.
# La T-Pico recoit au choix la telecommande (Home Assistant) ou le compagnon de bureau (autonome).
# A lancer depuis le dossier du depot, avec ton compte habituel (sans sudo) :   bash install.sh
# Relancer le script ne casse rien : il refait seulement la configuration.
set -euo pipefail
ICI="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
DEPOT_TPICO="https://github.com/Xinyuan-LilyGO/Lilygo-T-Pico2.git"
PLATEFORME_RP="https://github.com/maxgerhardt/platform-raspberrypi.git"
TPICO="$ICI/telecommande/Lilygo-T-Pico2"

vert()  { printf '\033[32m%s\033[0m\n' "$*"; }
jaune() { printf '\033[33m%s\033[0m\n' "$*"; }
rouge() { printf '\033[31m%s\033[0m\n' "$*" >&2; }
etape() { printf '\n\033[1m== %s ==\033[0m\n' "$*"; }
oui()   { local r; read -r -p "$1 [o/N] " r; [[ "$r" =~ ^[oOyY] ]]; }
demander() { local var="$1" q="$2" def="${3:-}" r
  [[ -z "${!var:-}" ]] || return 0
  if [[ -n "$def" ]]; then read -r -p "$q [$def] : " r; r="${r:-$def}"; else read -r -p "$q : " r; fi
  printf -v "$var" '%s' "$r"; }
demander_secret() { local var="$1" q="$2" r
  [[ -z "${!var:-}" ]] || return 0
  read -r -s -p "$q : " r; echo; printf -v "$var" '%s' "$r"; }

[[ "$(uname -s)" == "Linux" ]] || { rouge "Ce script est prevu pour Linux."; exit 1; }
if [[ $EUID -eq 0 && -z "${INSTALL_TEST:-}" ]]; then rouge "Lance-le sans sudo : il demandera le mot de passe quand il en aura besoin."; exit 1; fi

etape "1/5  Outils et PlatformIO"
if [[ -z "${INSTALL_SANS_OUTILS:-}" ]]; then
  if   command -v apt-get >/dev/null; then sudo apt-get update -qq && sudo apt-get install -y git python3 python3-venv curl
  elif command -v dnf     >/dev/null; then sudo dnf install -y git python3 curl
  elif command -v pacman  >/dev/null; then sudo pacman -S --needed --noconfirm git python curl
  elif command -v zypper  >/dev/null; then sudo zypper install -y git python3 curl
  else jaune "Gestionnaire de paquets inconnu : installe git, python3 et curl, puis relance."; fi
  if [[ -x "$HOME/.platformio/penv/bin/pio" ]]; then vert "PlatformIO deja installe."
  else
    curl -fsSL -o /tmp/get-platformio.py https://raw.githubusercontent.com/platformio/platformio-core-installer/master/get-platformio.py
    python3 /tmp/get-platformio.py; rm -f /tmp/get-platformio.py
  fi
  mkdir -p "$HOME/.local/bin"; ln -sf "$HOME/.platformio/penv/bin/pio" "$HOME/.local/bin/pio"
fi
export PATH="$HOME/.local/bin:$HOME/.platformio/penv/bin:$PATH"

etape "2/5  Acces aux ports USB"
if [[ -z "${INSTALL_SANS_OUTILS:-}" ]]; then
  # 303a = Espressif (station), 2e8a = Raspberry Pi (RP2350 de la T-Pico, mode BOOTSEL compris)
  sudo tee /etc/udev/rules.d/99-tpico-dfr1154.rules >/dev/null <<'REGLES'
SUBSYSTEMS=="usb", ATTRS{idVendor}=="303a", MODE="0660", TAG+="uaccess"
SUBSYSTEMS=="usb", ATTRS{idVendor}=="2e8a", MODE="0660", TAG+="uaccess"
REGLES
  sudo udevadm control --reload-rules && sudo udevadm trigger || true
  GROUPE=dialout; getent group dialout >/dev/null || GROUPE=uucp
  if ! id -nG "$USER" | grep -qw "$GROUPE"; then
    sudo usermod -aG "$GROUPE" "$USER"; jaune "Ajoute au groupe $GROUPE : deconnecte-toi puis reconnecte-toi une fois."
  fi
fi

etape "3/5  Tes reglages"
echo "Entree garde la valeur entre crochets. Le Wi-Fi doit etre en 2,4 GHz."
echo "Programme de la T-Pico : 1 = telecommande Home Assistant, 2 = compagnon de bureau (heure, meteo, bourse)"
demander        TPICO_PROG    "Ton choix" "2"
[[ "$TPICO_PROG" == "1" || "$TPICO_PROG" == "2" ]] || { rouge "Reponds 1 ou 2."; exit 1; }
demander        WIFI_SSID     "Nom du Wi-Fi"
demander_secret WIFI_PASSWORD "Mot de passe du Wi-Fi (ne s'affiche pas)"
demander        ALTITUDE      "Altitude du logement, en metres" "35"
if [[ "$TPICO_PROG" == "1" ]]; then
  demander        HA_HOTE       "Adresse IP de Home Assistant" "192.168.1.10"
  demander        HA_PORT       "Port de Home Assistant" "8123"
  demander        HA_ENTITE     "Lampe ou groupe pilote par la telecommande" "light.salon"
  echo "Jeton : dans Home Assistant, profil > Securite > Jetons d'acces longue duree (compte non administrateur)."
  demander_secret HA_JETON      "Jeton (ne s'affiche pas, peut rester vide pour l'instant)"
else
  HA_HOTE="${HA_HOTE:-}"; HA_PORT="${HA_PORT:-8123}"; HA_ENTITE="${HA_ENTITE:-}"; HA_JETON="${HA_JETON:-}"
  demander        STATION_IP    "Adresse IP de la station meteo (vide s'il n'y en a pas)" "192.168.1.50"
  demander        LATITUDE      "Latitude du lieu, pour les previsions" "48.85"
  demander        LONGITUDE     "Longitude du lieu" "2.35"
  BOURSE_RELAIS=""
  echo "Sans cle Finnhub, le compagnon lit Yahoo Finance en direct."
  demander_secret FINNHUB_KEY   "Cle Finnhub, facultative (vide = Yahoo, ne s'affiche pas)"
  demander        BOURSE_CODES  "Valeurs suivies, SYMBOLE_YAHOO|CODE separes par des virgules, 24 au plus" "^GSPC|S&P500,^IXIC|NASDAQ,^DJI|DOW,^VIX|VIX,^FCHI|CAC40,NVDA,AMD,INTC,IONQ,SPCX|SPACEX,ORA.PA|ORANGE,GC=F|OR,SI=F|ARGENT,GC=F/SI=F|OR/ARG,BZ=F|BRENT,CL=F|WTI,BTC-USD|BTC,ETH-USD|ETH,XMR-USD|XMR,XRP-USD|XRP,EURUSD=X|EUR/USD,^TNX|US 10A"
  demander        BOURSE_NOMS   "Noms affiches, dans le meme ordre" "S&P 500,Nasdaq,Dow Jones,VIX (volatilite),CAC 40,Nvidia,AMD,Intel,IonQ,SpaceX,Orange,Or (once),Argent (once),Ratio or/argent,Petrole Brent,Petrole WTI,Bitcoin,Ethereum,Monero,XRP,Euro / dollar,Taux US 10 ans"
fi
[[ -n "$WIFI_SSID" ]] || { rouge "Le nom du Wi-Fi est obligatoire."; exit 1; }
if [[ "$TPICO_PROG" == "2" ]]; then
  [[ "$LATITUDE$LONGITUDE" =~ ^[-0-9.]+$ ]] || { rouge "Latitude et longitude : des nombres avec un point, par exemple 48.85 et 2.35."; exit 1; }
  NOM_PROG="Compagnon"; FICHIER_PROG="compagnon/compagnon.ino"
else
  NOM_PROG="Telecommande"; FICHIER_PROG="telecommande/telecommande.ino"
fi
[[ "$HA_PORT$ALTITUDE" =~ ^[0-9]+$ ]] || { rouge "Le port et l'altitude doivent etre des nombres."; exit 1; }

etape "4/5  Ecriture de config.h et preparation de la T-Pico"
umask 077
if [[ ! -d "$TPICO/.git" ]]; then git clone --depth 1 "$DEPOT_TPICO" "$TPICO"; fi
[[ -f "$TPICO/platformio.ini.origine" ]] || cp "$TPICO/platformio.ini" "$TPICO/platformio.ini.origine"
mkdir -p "$TPICO/examples/$NOM_PROG"
cp "$ICI/$FICHIER_PROG" "$TPICO/examples/$NOM_PROG/"
STATION_IP="${STATION_IP:-}"; LATITUDE="${LATITUDE:-}"; LONGITUDE="${LONGITUDE:-}"; BOURSE_CODES="${BOURSE_CODES:-}"; BOURSE_NOMS="${BOURSE_NOMS:-}"; FINNHUB_KEY="${FINNHUB_KEY:-}"; BOURSE_RELAIS="${BOURSE_RELAIS:-}"
export WIFI_SSID WIFI_PASSWORD ALTITUDE HA_HOTE HA_PORT HA_JETON HA_ENTITE ICI TPICO PLATEFORME_RP
export TPICO_PROG NOM_PROG STATION_IP LATITUDE LONGITUDE BOURSE_CODES BOURSE_NOMS FINNHUB_KEY BOURSE_RELAIS
python3 - <<'PY'
import os, re
e = os.environ
c = lambda v: '"' + v.replace('\\', '\\\\').replace('"', '\\"') + '"'      # chaine C echappee
open(e['ICI'] + '/weatherbox/src/config.h', 'w').write(
    '#pragma once\n#define WIFI_SSID      %s\n#define WIFI_PASSWORD  %s\n#define ALTITUDE_M     %s\n'
    % (c(e['WIFI_SSID']), c(e['WIFI_PASSWORD']), e['ALTITUDE']))
conf = ('#pragma once\n#define WIFI_SSID        %s\n#define WIFI_PASSWORD    %s\n#define HA_HOTE          %s\n'
        '#define HA_PORT          %s\n#define HA_JETON         %s\n#define HA_ENTITE        %s\n'
        % (c(e['WIFI_SSID']), c(e['WIFI_PASSWORD']), c(e['HA_HOTE']), e['HA_PORT'], c(e['HA_JETON']), c(e['HA_ENTITE'])))
if e['TPICO_PROG'] == '2':
    conf = ('#pragma once\n#define WIFI_SSID        %s\n#define WIFI_PASSWORD    %s\n#define STATION_IP       %s\n'
            '#define LATITUDE         %s\n#define LONGITUDE        %s\n#define BOURSE_RELAIS    %s\n#define FINNHUB_KEY      %s\n'
            '#define BOURSE_CODES     %s\n#define BOURSE_NOMS      %s\n'
            % (c(e['WIFI_SSID']), c(e['WIFI_PASSWORD']), c(e['STATION_IP']), c(e['LATITUDE']), c(e['LONGITUDE']),
               c(e['BOURSE_RELAIS']), c(e['FINNHUB_KEY']), c(e['BOURSE_CODES']), c(e['BOURSE_NOMS'])))
    open(e['ICI'] + '/compagnon/config.h', 'w').write(conf)
else:
    open(e['ICI'] + '/telecommande/config.h', 'w').write(conf)
open(e['TPICO'] + '/examples/' + e['NOM_PROG'] + '/config.h', 'w').write(conf)
# platformio.ini de LILYGO : on repart de l'original, puis 3 retouches
ini = open(e['TPICO'] + '/platformio.ini.origine', encoding='utf-8').read()
ini = re.sub(r'^(\s*src_dir\s*=)', r';\1', ini, flags=re.M)
src = 'src_dir = examples/' + e['NOM_PROG']
ini, n = re.subn(r'^\[platformio\]\s*$', '[platformio]\n' + src, ini, count=1, flags=re.M)
if not n: ini = '[platformio]\n' + src + '\n\n' + ini
ini = re.sub(r'^(\s*platform\s*=).*$', r'\1 ' + e['PLATEFORME_RP'], ini, flags=re.M)
if 'lib_ignore' not in ini:
    ini = re.sub(r'^(\[env[^\]]*\]\s*)$', r'\1\nlib_ignore = Adafruit CPFS, SdFat - Adafruit Fork', ini, count=1, flags=re.M)
open(e['TPICO'] + '/platformio.ini', 'w', encoding='utf-8').write(ini)
# WiFiEspAT : le module ESP32-C6 a un firmware AT 2 ou plus recent. Livree en mode AT 1, la bibliotheque
# envoie bien mais perd les donnees recues ("0 octets"). On commente la ligne #define WIFIESPAT1.
t = e['TPICO'] + '/lib/WiFiEspAT/src/utility/EspAtDrvTypes.h'
if os.path.exists(t):
    h = open(t, encoding='utf-8').read()
    h2 = re.sub(r'^#define WIFIESPAT1\b', '//#define WIFIESPAT1', h, flags=re.M)
    if h2 != h:
        open(t, 'w', encoding='utf-8').write(h2)
        print('WiFiEspAT passe en mode AT 2 (ligne #define WIFIESPAT1 commentee)')
PY
chmod 600 "$ICI"/weatherbox/src/config.h "$ICI"/*/config.h "$TPICO/examples/$NOM_PROG/config.h" 2>/dev/null || true
python3 "$ICI/compagnon/patch_sni.py" "$TPICO" || jaune "Ajout du SNI a WiFiEspAT impossible : les sites HTTPS pourraient refuser la T-Pico."
vert "config.h ecrits (lisibles par toi seul, ignores par git)."
[[ "$TPICO_PROG" == "2" || -n "$HA_JETON" ]] || jaune "Pas de jeton : la telecommande ne pourra rien commander. Relance le script quand tu l'auras."

etape "5/5  Flash"
[[ -z "${INSTALL_SANS_FLASH:-}" ]] || { jaune "Flash saute."; exit 0; }
echo "La premiere compilation telecharge les outils : 5 a 15 minutes par carte."
if oui "Flasher la STATION ? Branche-la en USB-C avant de repondre."; then
  ( cd "$ICI/weatherbox" && pio run -t upload ) && vert "Station flashee.  Suivi : cd weatherbox && pio device monitor"
fi
if oui "Flasher la T-PICO ($NOM_PROG) ? Debranche-la, maintiens BOOT, rebranche, relache, puis reponds."; then
  ( cd "$TPICO" && pio run -t upload ) && vert "T-Pico flashee ($NOM_PROG)."
fi
vert "Termine. Suite : la partie Home Assistant du README."
