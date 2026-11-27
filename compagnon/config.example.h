// Copie ce fichier en config.h (meme dossier) et remplis-le. config.h n'est jamais publie.
#pragma once

// ---- Wi-Fi (2,4 GHz) ----
#define WIFI_SSID        ""
#define WIFI_PASSWORD    ""

// ---- Station meteo : adresse IP de la station ESP32-S3 ("" = pas de station, la meteo Open-Meteo prend le relais)
#define STATION_IP       "192.168.1.x"

// ---- Lieu, pour les previsions Open-Meteo (degres decimaux, point comme separateur)
#define LATITUDE         "48.85"
#define LONGITUDE        "2.35"

// ---- Bourse, trois sources possibles :
//   1. Yahoo Finance en direct (par defaut) : rien a creer, CAC 40 et actions de Paris compris.
//   2. Un relais sur le reseau local, qui sert les cours en HTTP simple (non fourni dans ce depot).
//   3. Finnhub, si une cle est donnee (actions americaines seulement).

//      Relais : adresse et port de la machine qui le fait tourner ("" = pas de relais).
//      La liste des valeurs se regle alors dans le relais.
#define BOURSE_RELAIS    ""

//      Cle Finnhub ("" = Yahoo en direct)
#define FINNHUB_KEY      ""

//      Valeurs suivies (24 au plus), "SYMBOLE|CODE" : symbole Yahoo (voir finance.yahoo.com, actions
//      de Paris en .PA, indices en ^, matieres premieres en =F, cryptos en -USD) et code affiche sur le
//      bandeau (8 caracteres au plus). "AAPL" seul : le symbole sert de code.
//      "GC=F/SI=F" : rapport de deux valeurs de la liste (ici or / argent), calcule sur la carte.
//      Chaque cours s'affiche dans sa devise : actions de Paris (ORA.PA...) en euros, le reste en dollars,
//      indices (^...) en points. (EN_USD a 1 dans compagnon.ino : tout en dollars.)
//      Noms longs pour la page Bourse, dans le meme ordre.
#define BOURSE_CODES     "^GSPC|S&P500,^IXIC|NASDAQ,^DJI|DOW,^VIX|VIX,^FCHI|CAC40," \
                         "NVDA,AMD,INTC,IONQ,SPCX|SPACEX,ORA.PA|ORANGE," \
                         "GC=F|OR,SI=F|ARGENT,GC=F/SI=F|OR/ARG,BZ=F|BRENT,CL=F|WTI," \
                         "BTC-USD|BTC,ETH-USD|ETH,XMR-USD|XMR,XRP-USD|XRP," \
                         "EURUSD=X|EUR/USD,^TNX|US 10A"
#define BOURSE_NOMS      "S&P 500,Nasdaq,Dow Jones,VIX (volatilite),CAC 40," \
                         "Nvidia,AMD,Intel,IonQ,SpaceX,Orange," \
                         "Or (once),Argent (once),Ratio or/argent,Petrole Brent,Petrole WTI," \
                         "Bitcoin,Ethereum,Monero,XRP," \
                         "Euro / dollar,Taux US 10 ans"
