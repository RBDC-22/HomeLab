# HomeLab: WeatherBox, remote control and T-Pico desk companion

Three projects for two small boards, two of them built around [Home Assistant](https://www.home-assistant.io/):

- **WeatherBox, weather station** (`weatherbox/`, version S3-4): a DFRobot DFR1154 board (ESP32-S3) with a BME280 and a BH1750. It measures temperature, humidity, pressure and light, computes the dew point and a local forecast, and publishes everything on a web page and as JSON.
- **Remote control** (`telecommande/`, version TC-9): a LILYGO T-Pico 2350 with a touch screen that turns a Home Assistant light (or group of lights) on and off, and shows its state.
- **Desk companion** (`compagnon/`, version CP-6.7): the same T-Pico, sitting on the desk as a station-style LED board: time, WeatherBox readings, forecast, stock prices and news scrolling by, with a 3D animation when a stock moves by 5 %. It works without Home Assistant. See [below](#desk-companion).

The T-Pico runs one program or the other: remote control or companion.

```
WeatherBox ESP32-S3 ──(/json, read every 30 s)──► Home Assistant ◄──(commands, API + token)── Remote control
                                                       └──────────(light state)──────────►
```

The two boards never talk to each other directly: everything goes through Home Assistant.

![The remote control screens](docs/telecommande.png)

*Reconstructed screens. By default only the first page is enabled; the other two are enabled with `UNE_PAGE 0`. The on-screen text is in French.*

## Project status

These firmwares run at the author's home. Confirmed on real hardware: WeatherBox S3-4, the remote control up to version TC-6, and the companion up to version CP-5.9. The newer versions (remote control TC-7 to TC-9, companion CP-5.9.1 to CP-6.7), the `install.sh` script and the enclosures have only been tested on a PC or not printed yet. Feedback is welcome in the *issues*.

The code comments, the on-screen text and the `install.sh` prompts are in French.

## Hardware

| Item | Model | Notes |
| --- | --- | --- |
| WeatherBox board | DFRobot DFR1154 (ESP32-S3 AI Camera Module) | The camera is not used |
| Temperature, humidity, pressure | BME280 module | 3.3 V, I2C |
| Light | BH1750 module (GY-302) | 3.3 V, I2C |
| Remote control or companion | LILYGO T-Pico 2350, 2.33" screen | Optional LiPo battery (remote control) |
| Cables | 8 Dupont wires, 2 USB-C data cables | A "charge only" cable can't flash a board |
| Computer | Linux (Ubuntu, Debian, Fedora, Arch, openSUSE) | To build and flash |
| Network | 2.4 GHz Wi-Fi, a router that can reserve IP addresses | The boards can't see 5 GHz networks |

### WeatherBox wiring

Both sensors are wired in parallel on the same pins.

| Sensor | DFR1154 board |
| --- | --- |
| VCC | 3.3 V |
| GND | GND |
| SDA | GPIO 43 |
| SCL | GPIO 44 |

On revision V1.1 of the board, take 3.3 V from the "+" pin of the Gravity connector. On V1.0 that pin is an input: check the [pinout on the DFRobot wiki](https://wiki.dfrobot.com/DFR1154/). The VIN pin is a power input (3.7 to 15 V), not an output for the sensors.

If the station reports the sensors as "absent" at startup, swap the SDA and SCL wires.

## Quick install

```bash
git clone https://github.com/RBDC-22/HomeLab.git
cd HomeLab
bash install.sh
```

Run the script with your usual account (no `sudo`). It:

1. installs git, Python and [PlatformIO](https://platformio.org/);
2. gives your account access to the boards' USB ports;
3. asks which program to put on the T-Pico (remote control or companion), your Wi-Fi, then that program's settings;
4. writes these settings to two `config.h` files, and downloads the LILYGO repository that holds the T-Pico libraries;
5. offers to flash both boards.

You can run it again at any time to change a setting.

> **Security.** The `config.h` files hold your Wi-Fi password and your Home Assistant token. They are listed in `.gitignore` and must never be published. Create the token on a **non-administrator** Home Assistant account.

## Manual install

### WeatherBox

```bash
cd weatherbox
cp src/config.example.h src/config.h     # then fill in config.h
pio run -t upload
pio device monitor                       # shows the IP address it got
```

The station's page is at `http://<address>/`, the raw readings at `http://<address>/json`.

### Remote control

The program relies on the libraries from the manufacturer's repository.

```bash
git clone --depth 1 https://github.com/Xinyuan-LilyGO/Lilygo-T-Pico2.git
mkdir Lilygo-T-Pico2/examples/Telecommande
cp telecommande/telecommande.ino Lilygo-T-Pico2/examples/Telecommande/
cp telecommande/config.example.h  Lilygo-T-Pico2/examples/Telecommande/config.h   # then fill it in
```

In `Lilygo-T-Pico2/platformio.ini`:

- only one active `src_dir` line: `src_dir = examples/Telecommande`;
- `platform = https://github.com/maxgerhardt/platform-raspberrypi.git`;
- `lib_ignore = Adafruit CPFS, SdFat - Adafruit Fork` in the `[env:...]` section.

To flash, the T-Pico must be in BOOTSEL mode: unplug it, hold **BOOT**, plug it back in, release. Then:

```bash
cd Lilygo-T-Pico2
pio run -t upload
```

## Home Assistant side

For the WeatherBox and the remote control (the companion doesn't need it). First reserve a fixed IP address for each board in your router. The three files in the `home-assistant/` folder must be adapted with these addresses.

| File | Where it goes | Purpose |
| --- | --- | --- |
| `station_rest.yaml` | `configuration.yaml` | Creates the WeatherBox sensors |
| `telecommande_rest_command.yaml` | `configuration.yaml` | Lets Home Assistant send the light state to the remote control |
| `telecommande_automatisation.yaml` | Settings > Automations & scenes > Create > Edit in YAML | Sends that state on every change |

Things to watch:

- Only one `rest:` line and one `rest_command:` line in `configuration.yaml`. With two, Home Assistant keeps only the last one, without any error message.
- The automation must keep the name "Telecommande etat": the remote control calls it as `automation.telecommande_etat`.
- After any change: Developer tools > YAML > "Check configuration", then a full restart.

Sensors created: `sensor.station_s3_temperature`, `_humidite` (humidity), `_pression_mer` (sea-level pressure), `_luminosite` (light), `_point_de_rosee` (dew point), `_tendance_pression` (pressure trend), `_prevision` (forecast), `_signal_wi_fi`.

## What the WeatherBox returns

`GET /json`:

| Field | Unit | Content |
| --- | --- | --- |
| `temperature`, `humidity`, `pressure`, `lux` | °C, %, hPa, lx | Smoothed readings |
| `pressure_sea` | hPa | Pressure reduced to sea level (`ALTITUDE_M`) |
| `dew_point`, `abs_humidity` | °C, g/m³ | Computed values |
| `trend` | hPa / 3 h | Pressure trend, `null` during the first 30 minutes |
| `forecast` | text | Local forecast (Zambretti algorithm), in French |
| `rssi`, `uptime`, `version` | dBm, s | Board status |

The firmware smooths the readings, discards isolated outliers, and returns `null` when a sensor stops responding rather than a frozen value.

## Remote control settings

At the top of `telecommande.ino`:

| Setting | Default | Effect |
| --- | --- | --- |
| `UNE_PAGE` | `1` | `1`: On / Off page only. `0`: adds the Brightness and Presets pages, reached by swiping |
| `PRESET_1`, `_2`, `_3` | 5, 50, 75 | Percentages on the Presets page |
| `VEILLE_MS` | 60000 | Screen timeout, in milliseconds (`0` = never) |
| `LUM_ECRAN` | 12 | Backlight, from 1 to 16 |
| `TOUCH_INVERSER_X`, `_Y` | | Change these if the touch input is reversed |

A red dot in the top right corner of the screen means the Wi-Fi is down or a command couldn't be sent. There is deliberately no other message.

## Troubleshooting

| Symptom | Likely cause | Fix |
| --- | --- | --- |
| `Permission denied` on `/dev/ttyACM0` | Account not yet in the `dialout` group | Log out and log back in |
| No board found when flashing | "Charge only" cable, or T-Pico not in BOOTSEL | Change the cable, redo the BOOT sequence |
| Station: sensors "absent" | SDA and SCL swapped, or power | Swap the wires, check 3.3 V and GND |
| Station: never connects | 5 GHz network, password, weak signal | Use 2.4 GHz, move closer to the router |
| Sensors "Unavailable" in Home Assistant | Two `rest:` lines, wrong address, forgot to restart | See "Home Assistant side" |
| Red dot on the remote control | Home Assistant address or port, missing token | Fix `config.h`, flash again |
| T-Pico: connections succeed but `0 octets` (0 bytes) received | WiFiEspAT library in AT 1 mode | Comment out `#define WIFIESPAT1` (see "Desk companion"), then `pio run -t clean` |
| The light responds but the screen doesn't change | No state feedback | Check `rest_command`, the automation and the reserved address |

To follow what a board is doing: `pio device monitor` in its folder. The remote control's `[HA]` lines show every command sent and every state received.

## Desk companion

The `compagnon/` program (version CP-6.7) turns the T-Pico into a small, always-on, station-style display board:

- at the top, the time in large LEDs, the date and, below it, rotating weather with a flap effect: temperature and humidity, pressure and trend, the station's forecast, then the forecast for today and the following days;
- in the middle, a scrolling LED band with stock prices only, each in its own currency: Paris stocks in euros, the rest in dollars (green when up, red when down);
- at the bottom, news only: 6 world headlines in English ([Google News](https://news.google.com/), World section, in white), then 6 headlines from franceinfo (in amber). Long headlines scroll; a feed that doesn't respond keeps its previous headlines.

A 3D animation plays **inside the middle band**, at most once every 30 minutes, while the time, weather and news stay on screen around it. It shows a stock that moved **5 % or more** during the day (once per stock and per session), otherwise a stock picked at random, and never at night. No text during the scene; at the end, only the value lights up on the band, in green or red ("NVDA 182,34 ▲6,2%").

Six scenes: hyperspace jump with a wireframe ship, flight over a neon grid, first-person maze, voxel terrain flyover, chase behind a muscle car, storm with a war hammer striking the ground. Settings at the top of `compagnon.ino`: `ANIM_ECART_MIN` (30 by default), `INTERMEDE` (0 = animations for alerts only), `SEUIL_ALERTE`.

![The animations in the band](docs/animations_bandeau.gif)

![The companion board, day and night](docs/compagnon.png)

*Images produced by the firmware code itself, built on a PC with a fake screen and sample values.*

Touching the screen opens the detail pages (Home, Weather, Stocks); the board comes back on its own after 45 seconds. A 2-second long press starts a demo animation. Touching during an animation stops it.

| Data | Source |
| --- | --- |
| Time | NTP, Paris time zone, daylight saving included |
| Station | `http://<station>/json` on the local network (Open-Meteo if there's no station) |
| Forecast | [Open-Meteo](https://open-meteo.com/), free, no account |
| News | Google News RSS feed (World section, in English), then franceinfo (`/titres.rss`) |
| Stocks | Yahoo Finance directly, no key: indices, Paris and US stocks, gold, silver, oil, crypto, euro-dollar. Optional: [Finnhub](https://finnhub.io/) with a key, US stocks only |

Between sunrise and sunset (given daily by Open-Meteo for your location), the board switches to a plain beige background with dark LEDs and no unlit LEDs; the rest of the time it has a black background (`THEME_AUTO` set to 0: always black). The detail pages keep their dark background.

It doesn't go through Home Assistant. Networking runs on the RP2350's second core, so the band keeps scrolling smoothly during requests.

Settings in `compagnon/config.h` (a copy of `config.example.h`):

| Setting | Example | Purpose |
| --- | --- | --- |
| `STATION_IP` | `"192.168.1.50"` | WeatherBox address. Empty: Open-Meteo takes over |
| `LATITUDE`, `LONGITUDE` | `"48.85"`, `"2.35"` | Forecast location, in decimal degrees |
| `FINNHUB_KEY` | — | Free key, created at [finnhub.io/register](https://finnhub.io/register). It stays in `config.h`, which is never published |
| `BOURSE_CODES` | `"^GSPC\|S&P500,ORA.PA\|ORANGE,GC=F/SI=F\|OR/ARG"` | `SYMBOL\|CODE`: Yahoo symbol and code shown on the band, 24 at most. `A/B`: ratio of two values from the list. Each price stays in its own currency (indices in points); `EN_USD` set to 1 in `compagnon.ino` converts euro prices to dollars |
| `BOURSE_NOMS` | `"CAC 40,Air Liquide,Apple"` | Long names for the Stocks page, in the same order |

And at the top of `compagnon.ino`: `SEUIL_ALERTE` (alert threshold, 5 % by default), `DEFIL_MS` and `DEFIL_PX` (band speed), `MESSAGE_S`, `RETOUR_S`, `ALERTE_NUIT`, `LUM_JOUR` and `LUM_NUIT` (backlight from 1 to 16), `NUIT_DEBUT` and `NUIT_FIN` (10:30 pm to 7 am by default).

Update rates: the station every minute, the forecast every 30 minutes, the news every 15 minutes, stocks one value every 4 seconds with Yahoo (about twenty values refreshed in 1 min 30), one stock every 10 seconds with Finnhub, the time every 6 hours. The Stocks page shows 10 values per screen and moves to the next screen every 6 seconds.

Required Wi-Fi library setting: in `lib/WiFiEspAT/src/utility/EspAtDrvTypes.h` from the LILYGO repository, the `#define WIFIESPAT1` line must be commented out (`//#define WIFIESPAT1`). The ESP32-C6 runs a recent AT firmware; in AT 1 mode, the library connects but loses all received data, and the log shows "0 octets" (0 bytes). `install.sh` makes this change; if you do it by hand, run `pio run -t clean` before building again.

Second Wi-Fi library tweak, for HTTPS sites: `compagnon/patch_sni.py` makes the module announce the site name (SNI) when it opens each secure connection. Without it, Yahoo answers "429" and Finnhub "403" to the T-Pico, even though they answer a PC. `install.sh` applies it; by hand: `python3 patch_sni.py` in the `Lilygo-T-Pico2-master` folder, then `pio run -t clean`.

Known limitations:

- Finnhub's free plan only covers US-listed stocks: no CAC 40 or Paris stocks. The EWQ fund (iShares MSCI France, listed in New York) tracks the French market; TotalEnergies (`TTE`) and Sanofi (`SNY`) are also listed there.
- The change shown is the day's change since the previous close. Outside trading hours, it's the last session's change.
- Stooq, used up to CP-3, has required a key since March 2026 and answers "404" without one.
- The serial log masks the Finnhub key (`token=***`): it's safe to copy and paste.
- "CLÉ FINNHUB REFUSÉE" on the band (code 401): the key in `config.h` is wrong or incomplete. A value marked "NON INCLUS" (code 403) isn't in the free plan: remove it from `BOURSE_CODES`.
- A red dot in the bottom right corner and the "WI-FI COUPÉ" line mean the Wi-Fi is down. The companion retries the connection every 20 s, then every minute; after 6 failed attempts, or if the module stops responding, it restarts the module by cutting its power. When the network comes back, everything is read again right away.

## 3D-printed enclosures

The [`boitiers/`](boitiers/) folder holds the STL files and the Python scripts that generate them: a three-compartment box for the WeatherBox (closed with 4 M2 screws), a shell with open sides for the remote control, and for the companion a shell with its tilted desk stand ([`boitiers/compagnon/`](boitiers/compagnon/)). OrcaSlicer profiles for PETG are in `boitiers/profils/`. See [`boitiers/README.md`](boitiers/README.md) for dimensions, print orientation and the status of each part.

## License

MIT, see [LICENSE](LICENSE). The T-Pico libraries belong to LILYGO and their respective authors, and are not redistributed here.

## Personal data

No personal data is published here: the `config.h` files (Wi-Fi, Home Assistant token, key, location) stay on your machine and are ignored by git. The addresses and coordinates in the examples are fictitious (Paris, 192.168.1.x network).
