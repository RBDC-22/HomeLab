# WeatherBox, télécommande et compagnon de bureau T-Pico

Trois projets pour deux petites cartes, dont deux autour de [Home Assistant](https://www.home-assistant.io/) :

- **WeatherBox, station météo** (`weatherbox/`, version S3-4) : une carte DFRobot DFR1154 (ESP32-S3) avec un BME280 et un BH1750. Elle mesure température, humidité, pression et lumière, calcule le point de rosée et une prévision locale, et publie le tout sur une page web et en JSON.
- **Télécommande** (`telecommande/`, version TC-9) : une LILYGO T-Pico 2350 à écran tactile qui allume et éteint une lampe ou un groupe de lampes de Home Assistant, et affiche leur état.
- **Compagnon de bureau** (`compagnon/`, version CP-6.7) : la même T-Pico, posée sur le bureau, en panneau lumineux façon gare : heure, météo de la WeatherBox, prévisions, cours de bourse et actualité qui défilent, avec une animation 3D quand une valeur bouge de 5 %. Il fonctionne sans Home Assistant. Voir [plus bas](#compagnon-de-bureau).

La T-Pico reçoit l'un ou l'autre programme : télécommande ou compagnon.

```
WeatherBox ESP32-S3 ──(/json, lu toutes les 30 s)──► Home Assistant ◄──(ordres, API + jeton)── Télécommande
                                                        └──────────(état de la lampe)──────────►
```

Les deux cartes ne se parlent jamais directement : tout passe par Home Assistant.

![Les écrans de la télécommande](docs/telecommande.png)

*Reconstitution des écrans. Par défaut seule la première page est active ; les deux autres s'activent avec `UNE_PAGE 0`.*

## État du projet

Ces firmwares tournent chez leur auteur. Ce qui est confirmé sur le matériel : la WeatherBox S3-4, la télécommande jusqu'à la version TC-6 et le compagnon jusqu'à la version CP-5.9. Les versions plus récentes (télécommande TC-7 à TC-9, compagnon CP-5.9.1 à CP-6.7), le script `install.sh` et les boîtiers n'ont été testés que sur PC ou pas encore imprimés. Les retours sont bienvenus dans les *issues*.

## Matériel

| Élément | Modèle | Remarque |
| --- | --- | --- |
| Carte de la WeatherBox | DFRobot DFR1154 (ESP32-S3 AI Camera Module) | La caméra n'est pas utilisée |
| Température, humidité, pression | Module BME280 | 3,3 V, I2C |
| Luminosité | Module BH1750 (GY-302) | 3,3 V, I2C |
| Télécommande ou compagnon | LILYGO T-Pico 2350, écran 2,33" | Batterie LiPo facultative (télécommande) |
| Câbles | 8 fils Dupont, 2 câbles USB-C de données | Un câble « charge seule » ne permet pas de flasher |
| Ordinateur | Linux (Ubuntu, Debian, Fedora, Arch, openSUSE) | Pour compiler et flasher |
| Réseau | Wi-Fi 2,4 GHz, box permettant de réserver des adresses IP | Les cartes ne voient pas le 5 GHz |

### Câblage de la WeatherBox

Les deux capteurs se branchent en parallèle sur les mêmes broches.

| Capteur | Carte DFR1154 |
| --- | --- |
| VCC | 3,3 V |
| GND | GND |
| SDA | GPIO 43 |
| SCL | GPIO 44 |

Le 3,3 V se prend sur la broche « + » du connecteur Gravity sur la révision V1.1 de la carte. Sur la V1.0, cette broche est une entrée : vérifie le [brochage sur le wiki DFRobot](https://wiki.dfrobot.com/DFR1154/). La broche VIN est une entrée d'alimentation (3,7 à 15 V), pas une sortie pour les capteurs.

Si la station annonce les capteurs « absent » au démarrage, inverse les fils SDA et SCL.

## Installation rapide

```bash
git clone https://github.com/RBDC-22/Stations-S3-4-Telecommande-TC9-.git
cd Stations-S3-4-Telecommande-TC9-
bash install.sh
```

Le script, à lancer avec ton compte habituel (sans `sudo`) :

1. installe git, Python et [PlatformIO](https://platformio.org/) ;
2. donne à ton compte l'accès aux ports USB des cartes ;
3. te demande quel programme mettre sur la T-Pico (télécommande ou compagnon), ton Wi-Fi, puis les réglages de ce programme ;
4. écrit ces réglages dans deux fichiers `config.h`, et télécharge le dépôt LILYGO qui contient les bibliothèques de la T-Pico ;
5. propose de flasher les deux cartes.

Tu peux le relancer à tout moment pour changer un réglage.

> **Sécurité.** Les fichiers `config.h` contiennent ton mot de passe Wi-Fi et ton jeton Home Assistant. Ils sont listés dans `.gitignore` et ne doivent jamais être publiés. Crée le jeton sur un compte Home Assistant **non administrateur**.

## Installation manuelle

### WeatherBox

```bash
cd weatherbox
cp src/config.example.h src/config.h     # puis remplis config.h
pio run -t upload
pio device monitor                       # affiche l'adresse IP obtenue
```

La page de la station est à `http://<adresse>/`, les mesures brutes à `http://<adresse>/json`.

### Télécommande

Le programme s'appuie sur les bibliothèques du dépôt du fabricant.

```bash
git clone --depth 1 https://github.com/Xinyuan-LilyGO/Lilygo-T-Pico2.git
mkdir Lilygo-T-Pico2/examples/Telecommande
cp telecommande/telecommande.ino Lilygo-T-Pico2/examples/Telecommande/
cp telecommande/config.example.h  Lilygo-T-Pico2/examples/Telecommande/config.h   # puis remplis-le
```

Dans `Lilygo-T-Pico2/platformio.ini` :

- une seule ligne `src_dir` active : `src_dir = examples/Telecommande` ;
- `platform = https://github.com/maxgerhardt/platform-raspberrypi.git` ;
- `lib_ignore = Adafruit CPFS, SdFat - Adafruit Fork` dans la section `[env:...]`.

Pour flasher, la T-Pico doit être en mode BOOTSEL : débranche-la, maintiens **BOOT**, rebranche, relâche. Puis :

```bash
cd Lilygo-T-Pico2
pio run -t upload
```

## Côté Home Assistant

Pour la WeatherBox et la télécommande (le compagnon s'en passe). Réserve d'abord une adresse IP fixe pour chaque carte dans ta box. Les trois fichiers du dossier `home-assistant/` sont à adapter avec ces adresses.

| Fichier | Où le mettre | Rôle |
| --- | --- | --- |
| `station_rest.yaml` | `configuration.yaml` | Crée les capteurs de la WeatherBox |
| `telecommande_rest_command.yaml` | `configuration.yaml` | Permet à Home Assistant d'envoyer l'état de la lampe à la télécommande |
| `telecommande_automatisation.yaml` | Paramètres > Automatisations > Créer > Modifier en YAML | Envoie cet état à chaque changement |

Points d'attention :

- Une seule ligne `rest:` et une seule ligne `rest_command:` dans `configuration.yaml`. Avec deux, Home Assistant ne garde que la dernière, sans message d'erreur.
- L'automatisation doit garder le nom « Telecommande etat » : la télécommande l'appelle par `automation.telecommande_etat`.
- Après modification : Outils de développement > YAML > « Vérifier la configuration », puis redémarrage complet.

Capteurs créés : `sensor.station_s3_temperature`, `_humidite`, `_pression_mer`, `_luminosite`, `_point_de_rosee`, `_tendance_pression`, `_prevision`, `_signal_wi_fi`.

## Ce que renvoie la WeatherBox

`GET /json` :

| Champ | Unité | Contenu |
| --- | --- | --- |
| `temperature`, `humidity`, `pressure`, `lux` | °C, %, hPa, lx | Mesures lissées |
| `pressure_sea` | hPa | Pression ramenée au niveau de la mer (`ALTITUDE_M`) |
| `dew_point`, `abs_humidity` | °C, g/m³ | Valeurs calculées |
| `trend` | hPa / 3 h | Tendance de la pression, `null` pendant les 30 premières minutes |
| `forecast` | texte | Prévision locale (algorithme de Zambretti) |
| `rssi`, `uptime`, `version` | dBm, s | État de la carte |

Le firmware lisse les mesures, écarte les valeurs aberrantes isolées, et renvoie `null` quand un capteur ne répond plus plutôt qu'une valeur figée.

## Réglages de la télécommande

En haut de `telecommande.ino` :

| Réglage | Défaut | Effet |
| --- | --- | --- |
| `UNE_PAGE` | `1` | `1` : page Allumer / Éteindre seule. `0` : ajoute Luminosité et Presets, au balayage |
| `PRESET_1`, `_2`, `_3` | 5, 50, 75 | Pourcentages de la page Presets |
| `VEILLE_MS` | 60000 | Extinction de l'écran, en millisecondes (`0` = jamais) |
| `LUM_ECRAN` | 12 | Rétroéclairage, de 1 à 16 |
| `TOUCH_INVERSER_X`, `_Y` | | À changer si le tactile est à l'envers |

Un point rouge en haut à droite de l'écran signale un Wi-Fi coupé ou une commande qui n'a pas pu partir. Il n'y a volontairement aucun autre message.

## Dépannage

| Symptôme | Cause probable | Solution |
| --- | --- | --- |
| `Permission denied` sur `/dev/ttyACM0` | Compte pas encore dans le groupe `dialout` | Se déconnecter et se reconnecter |
| Aucune carte trouvée au flash | Câble « charge seule », ou T-Pico pas en BOOTSEL | Changer de câble, refaire la manœuvre BOOT |
| Station : capteurs « absent » | SDA et SCL inversés, ou alimentation | Inverser les fils, vérifier 3,3 V et GND |
| Station : jamais connectée | Réseau 5 GHz, mot de passe, signal faible | Réseau 2,4 GHz, rapprocher de la box |
| Capteurs « Unavailable » dans Home Assistant | Deux lignes `rest:`, mauvaise adresse, redémarrage oublié | Voir « Côté Home Assistant » |
| Point rouge sur la télécommande | Adresse ou port de Home Assistant, jeton absent | Corriger `config.h`, reflasher |
| T-Pico : connexions qui réussissent mais `0 octets` reçus | Bibliothèque WiFiEspAT en mode AT 1 | Commenter `#define WIFIESPAT1` (voir « Compagnon de bureau »), puis `pio run -t clean` |
| La lampe répond mais l'écran ne change pas | Retour d'état absent | Vérifier `rest_command`, l'automatisation et l'adresse réservée |

Pour suivre ce que fait une carte : `pio device monitor` dans son dossier. Les lignes `[HA]` de la télécommande montrent chaque commande envoyée et chaque état reçu.

## Compagnon de bureau

Le programme `compagnon/` (version CP-6.7) transforme la T-Pico en petit panneau d'affichage façon gare, toujours allumé :

- en haut, l'heure en grosses LED, la date et, dessous, la météo qui tourne avec un effet de volet : température et humidité, pression et tendance, prévision de la station, puis les prévisions du jour et des jours suivants ;
- au milieu, un bandeau lumineux qui défile avec les cours uniquement, chacun dans sa devise : actions de Paris en euros, le reste en dollars (vert en hausse, rouge en baisse) ;
- en bas, uniquement l'actualité : 6 titres du monde en anglais ([Google Actualités](https://news.google.com/), rubrique World, en blanc), puis 6 titres de franceinfo (en ambre). Les titres longs défilent ; un flux qui ne répond pas garde ses titres précédents.

Une animation 3D passe **dans le bandeau du milieu**, au plus une toutes les 30 minutes : l'heure, la météo et l'actualité restent affichées autour. Elle est pour une valeur qui bouge de **5 % ou plus** sur la journée (une fois par valeur et par séance), sinon pour une valeur tirée au hasard, et jamais la nuit. Aucun texte pendant la scène ; à la fin, seule la valeur s'allume sur le bandeau, en vert ou en rouge (« NVDA 182,34 ▲6,2% »).

Six scènes : saut en hyperespace avec un vaisseau en fil de fer, survol d'une grille néon, labyrinthe en vue subjective, survol de relief en voxels, poursuite derrière une muscle car, orage avec un marteau de guerre qui frappe le sol. Réglages en haut de `compagnon.ino` : `ANIM_ECART_MIN` (30 par défaut), `INTERMEDE` (0 = animations pour les alertes seulement), `SEUIL_ALERTE`.

![Les animations dans le bandeau](docs/animations_bandeau.gif)

![Le panneau et les animations du compagnon](docs/compagnon.png)

*Images produites par le code du firmware lui-même, compilé sur PC avec un faux écran, et des valeurs d'exemple.*

Toucher l'écran ouvre les pages de détail (Accueil, Météo, Bourse) ; le panneau revient tout seul après 45 secondes. Un appui long de 2 secondes lance une animation de démonstration. Toucher pendant une animation l'arrête.

| Donnée | Source |
| --- | --- |
| Heure | NTP, fuseau de Paris, heure d'été comprise |
| Station | `http://<station>/json` sur le réseau local (Open-Meteo à défaut de station) |
| Prévisions | [Open-Meteo](https://open-meteo.com/), gratuit, sans compte |
| Actualité | Flux RSS de Google Actualités (rubrique World, en anglais) puis de franceinfo (`/titres.rss`) |
| Bourse | Yahoo Finance en direct, sans clé : indices, actions de Paris et des États-Unis, or, argent, pétrole, cryptos, euro-dollar. En option : [Finnhub](https://finnhub.io/) avec une clé, actions américaines seulement |

Le panneau passe en fond beige uni (LED foncées, sans LED éteintes) entre le lever et le coucher du soleil, donnés chaque jour par Open-Meteo pour ton lieu, et en fond noir le reste du temps (`THEME_AUTO` à 0 : toujours noir). Les pages de détail gardent leur fond sombre.

Il ne passe pas par Home Assistant. Le réseau tourne sur le second cœur du RP2350, si bien que le bandeau défile sans à-coups pendant les requêtes.

Réglages dans `compagnon/config.h` (copie de `config.example.h`) :

| Réglage | Exemple | Rôle |
| --- | --- | --- |
| `STATION_IP` | `"192.168.1.50"` | Adresse de la WeatherBox. Vide : Open-Meteo prend le relais |
| `LATITUDE`, `LONGITUDE` | `"48.85"`, `"2.35"` | Lieu des prévisions, en degrés décimaux |
| `FINNHUB_KEY` | — | Clé gratuite, à créer sur [finnhub.io/register](https://finnhub.io/register). Elle reste dans `config.h`, qui n'est jamais publié |
| `BOURSE_CODES` | `"^GSPC\|S&P500,ORA.PA\|ORANGE,GC=F/SI=F\|OR/ARG"` | `SYMBOLE\|CODE` : symbole Yahoo et code affiché sur le bandeau, 24 au plus. `A/B` : rapport de deux valeurs de la liste. Chaque cours reste dans sa devise (indices en points) ; `EN_USD` à 1 dans `compagnon.ino` convertit les cours en euros en dollars |
| `BOURSE_NOMS` | `"CAC 40,Air Liquide,Apple"` | Noms longs pour la page Bourse, dans le même ordre |

Et en haut de `compagnon.ino` : `SEUIL_ALERTE` (5 % par défaut), `DEFIL_MS` et `DEFIL_PX` (vitesse du bandeau), `MESSAGE_S`, `RETOUR_S`, `ALERTE_NUIT`, `LUM_JOUR` et `LUM_NUIT` (rétroéclairage de 1 à 16), `NUIT_DEBUT` et `NUIT_FIN` (22 h 30 à 7 h par défaut).

Rythme des mises à jour : la station toutes les minutes, les prévisions toutes les 30 minutes, l'actualité toutes les 15 minutes, la bourse une valeur toutes les 4 secondes avec Yahoo (une vingtaine de valeurs relues en 1 min 30), une action toutes les 10 secondes avec Finnhub, l'heure toutes les 6 heures. La page Bourse montre 10 valeurs par écran et passe à l'écran suivant toutes les 6 secondes.

Réglage indispensable de la bibliothèque Wi-Fi : dans `lib/WiFiEspAT/src/utility/EspAtDrvTypes.h` du dépôt LILYGO, la ligne `#define WIFIESPAT1` doit être commentée (`//#define WIFIESPAT1`). L'ESP32-C6 tourne avec un firmware AT récent ; en mode AT 1, la bibliothèque se connecte mais perd toutes les données reçues, et le journal affiche « 0 octets ». `install.sh` fait la modification ; à la main, lance ensuite `pio run -t clean` avant de recompiler.

Second réglage de la bibliothèque Wi-Fi, pour les sites en HTTPS : `compagnon/patch_sni.py` fait annoncer le nom du site (SNI) par le module à l'ouverture de chaque connexion sécurisée. Sans lui, Yahoo répond « 429 » et Finnhub « 403 » à la T-Pico alors qu'ils répondent à un PC. `install.sh` l'applique ; à la main : `python3 patch_sni.py` dans le dossier `Lilygo-T-Pico2-master`, puis `pio run -t clean`.

Limites connues :

- Sans relais, l'offre gratuite de Finnhub ne couvre que les valeurs cotées aux États-Unis : pas de CAC 40 ni d'actions de Paris en direct. Le fonds EWQ (iShares MSCI France, coté à New York) suit le marché français ; TotalEnergies (`TTE`) et Sanofi (`SNY`) y sont aussi cotés.
- La variation affichée est celle du jour, depuis la clôture de la veille. Hors séance, c'est celle de la dernière séance.
- Stooq, utilisé jusqu'à CP-3, demande une clé depuis mars 2026 et répond « 404 » sans elle.
- Le journal série masque la clé Finnhub (`token=***`) : on peut le copier-coller sans risque.
- Bandeau « CLÉ FINNHUB REFUSÉE » (code 401) : la clé de `config.h` est fausse ou incomplète. Une valeur marquée « NON INCLUS » (code 403) n'est pas dans l'offre gratuite : retire-la de `BOURSE_CODES`.
- Un point rouge en bas à droite et la ligne « WI-FI COUPÉ » signalent un Wi-Fi coupé. Le compagnon relance la connexion toutes les 20 s, puis toutes les minutes ; après 6 essais ratés, ou si le module ne répond plus, il le redémarre en coupant son alimentation. Au retour du réseau, tout est relu aussitôt.

## Boîtiers imprimés

Le dossier [`boitiers/`](boitiers/) contient les STL et les scripts Python qui les génèrent : un boîtier à trois compartiments pour la WeatherBox (fermé par 4 vis M2), une coque ouverte sur les côtés pour la télécommande, et pour le compagnon un support de bureau incliné et deux coques au choix ([`boitiers/compagnon/`](boitiers/compagnon/)). Des profils OrcaSlicer pour PETG sont dans `boitiers/profils/`. Voir [`boitiers/README.md`](boitiers/README.md) pour les cotes, l'orientation d'impression et l'état de chaque pièce.

## Licence

MIT, voir [LICENSE](LICENSE). Les bibliothèques de la T-Pico appartiennent à LILYGO et à leurs auteurs respectifs, et ne sont pas redistribuées ici.

## Données personnelles

Aucune donnée personnelle n'est publiée ici : les fichiers `config.h` (Wi-Fi, jeton Home Assistant, clé, lieu) restent sur ta machine et sont ignorés par git. Les adresses et coordonnées des exemples sont fictives (Paris, réseau 192.168.1.x).
