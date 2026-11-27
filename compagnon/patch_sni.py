#!/usr/bin/env python3
"""
Retouche de la bibliotheque WiFiEspAT pour les connexions HTTPS de la T-Pico (v4).

  - SNI : annonce le nom du site a l'ouverture d'une connexion SSL (commande AT+CIPSSLCSNI).
  - Liens : un lien que le module a deja ferme est libere (sinon les 5 liens finissent occupes).
  - Diagnostic : lignes [AT] dans le moniteur serie quand une connexion echoue
    (aucun lien libre, commande refusee par le module). Elles ne contiennent ni le Wi-Fi ni de cle.

A lancer depuis le dossier Lilygo-T-Pico2-master :
    python3 patch_sni.py
puis :
    pio run -t clean && pio run -t upload

Le fichier d'origine est garde en EspAtDrv.cpp.origine ; le script repart toujours de lui,
on peut donc le relancer sans risque (y compris par-dessus une version precedente).
"""
import pathlib
import shutil
import sys

CHEMIN = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else ".") / "lib/WiFiEspAT/src/utility/EspAtDrv.cpp"
MARQUE = "// [compagnon]"

# (texte d'origine, texte de remplacement)
RETOUCHES = [
    # 1. Aucun lien libre : on affiche l'etat des 5 liens
    ("""  uint8_t linkId = freeLinkId();
  if (linkId == NO_LINK)
    return NO_LINK;
""",
     """  uint8_t linkId = freeLinkId();
  if (linkId == NO_LINK) {
    // [compagnon] diagnostic : C = connecte, F = en fermeture, D = donnees non lues
    Serial.print("[AT] aucun lien libre :");
    for (int i = 0; i < LINKS_COUNT; i++)
      Serial.printf(" %d=%s%s%s", i, linkInfo[i].isConnected() ? "C" : "-",
                    linkInfo[i].isClosing() ? "F" : "-", linkInfo[i].available ? "D" : "-");
    Serial.println();
    return NO_LINK;
  }
"""),
    # 2. SNI avant l'ouverture d'une connexion SSL
    ("""  cmd->print(F("AT+CIPSTART="));
""",
     """  // [compagnon] SNI : annonce le nom du site avant d'ouvrir une connexion SSL
  if (strcmp(type, "SSL") == 0) {
    cmd->print(F("AT+CIPSSLCSNI="));
    cmd->print(linkId);
    cmd->print(F(",\\""));
    cmd->print(host);
    cmd->print('"');
    bool sniOk = sendCommand();
    Serial.printf("[AT] SNI %s sur le lien %d : %s (code %d)\\n", host, (int)linkId,
                  sniOk ? "ok" : "refuse", (int)lastErrorCode);
  }
  cmd->print(F("AT+CIPSTART="));
"""),
    # 3. Ouverture refusee par le module
    ("""  link.flags = LINK_CONNECTED;
  if (!sendCommand()) {
    link.flags = 0;
""",
     """  link.flags = LINK_CONNECTED;
  if (!sendCommand()) {
    // [compagnon] diagnostic
    Serial.printf("[AT] CIPSTART %s %s:%u refuse (code %d)\\n", type, host, port, (int)lastErrorCode);
    link.flags = 0;
"""),
]

RETOUCHES.append(
    # 4. Fermeture refusee : le module a deja ferme ce lien, on le libere aussi cote bibliotheque
    ("""  cmd->print(F("AT+CIPCLOSE="));
  cmd->print(linkId);
  return sendCommand();
}""",
     """  cmd->print(F("AT+CIPCLOSE="));
  cmd->print(linkId);
  if (sendCommand())
    return true;
  // [compagnon] le module ne connait plus ce lien : sans ceci il resterait occupe pour toujours
  link.flags = 0;
  link.available = 0;
  return false;
}"""))

if not CHEMIN.exists():
    sys.exit(f"Introuvable : {CHEMIN}\nLance le script depuis le dossier Lilygo-T-Pico2-master.")
sauvegarde = CHEMIN.with_name(CHEMIN.name + ".origine")
if sauvegarde.exists():
    texte = sauvegarde.read_text(encoding="utf-8")          # on repart toujours de l'original
else:
    texte = CHEMIN.read_text(encoding="utf-8")
    if MARQUE in texte:
        sys.exit("Fichier deja modifie mais sans copie d'origine : je ne touche a rien.")
    shutil.copy2(CHEMIN, sauvegarde)
for avant, apres in RETOUCHES:
    if texte.count(avant) != 1:
        sys.exit("Version inattendue de EspAtDrv.cpp : je ne touche a rien.")
for avant, apres in RETOUCHES:
    texte = texte.replace(avant, apres)
CHEMIN.write_text(texte, encoding="utf-8")
print(f"Retouches v4 (SNI, liberation des liens, diagnostic) appliquees a {CHEMIN}")
print("Ensuite : pio run -t clean && pio run -t upload")
