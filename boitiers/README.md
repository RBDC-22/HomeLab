# Boîtiers à imprimer

Un boîtier pour la WeatherBox et une coque pour la télécommande, chacun en deux pièces. Les boîtiers du compagnon sont décrits dans [`compagnon/README.md`](compagnon/README.md) et [`compagnon/esprit_s3/README.md`](compagnon/esprit_s3/README.md). Les STL sont générés par un script Python (numpy + scikit-image) : toutes les cotes sont en tête de script, et `python3 <script>.py` régénère les fichiers.

| Boîtier | Fichiers | Dimensions | État |
| --- | --- | --- | --- |
| WeatherBox (`weatherbox/`) | `boitier_s3_base.stl`, `boitier_s3_couvercle.stl` | 117,6 × 61,8 × 36 mm | Fermeture par 4 vis M2, lèvres de 2,4 mm. Pas encore de retour d'impression sur cette version |
| Télécommande (`telecommande/`) | `coque_dos.stl`, `coque_face.stl` | 79,3 × 43,8 × 27,9 mm | Côtés ouverts pour l'USB-C et les boutons. Cotes prises sur un module de 72,5 × 37 × 12 mm et une batterie de 41 × 20 × 9 mm. Pas encore de retour d'impression |

![Boîtier de la station](../docs/boitier_station.png)

![Coque de la télécommande](../docs/coque_telecommande.png)

## Boîtier de la station

Trois compartiments côte à côte : la carte, le capteur de lumière derrière une fenêtre en façade, et le BME280 dans un compartiment aéré.

- La carte DFR1154 (42 × 42 mm) repose sur des cales, la prise USB-C sort à l'arrière par une fente large qui laisse aussi passer les fils.
- 4 vis M2 de 4 mm ou plus, vissées directement dans le plastique. Pour des M2,5 : `VIS_AVANT 2.1`, `VIS_PASSAGE 2.9`, `VIS_TETE 5.6` dans le script.
- Ce boîtier n'est pas étanche : il est fait pour l'intérieur.

## Coque de la télécommande

- Le dos porte la batterie et quatre piliers d'angle qui tiennent le module.
- La face s'emboîte sur les piliers par quatre jupes d'angle, sans vis. Le serrage se règle avec `JEU_S` (0,15 mm par défaut).
- La fenêtre de l'écran (58 × 29 mm) est supposée centrée : `ECRAN_DX` et `ECRAN_DY` la déplacent.

## Impression

- Bases et dos : à plat, sans support.
- Couvercle de la station : retourné, dessus sur le plateau.
- Face de la télécommande : côté écran sur le plateau.
- Imprime d'abord la base ou le dos seul pour vérifier que la carte entre, avant de lancer la deuxième pièce.

## Régénérer ou affiner les STL

```bash
pip install numpy scikit-image
cd weatherbox && python3 boitier_s3.py
PAS=0.25 python3 boitier_s3.py     # maillage plus fin, fichiers environ 2,5 fois plus lourds
```

Les STL du dépôt sont maillés à 0,4 mm pour rester légers.

## Profils d'impression

Le dossier `profils/` contient deux profils OrcaSlicer (version 2.4.2) pour une Elegoo Neptune 4 Plus, buse de 0,4 mm, en PETG. Ils héritent des profils Elegoo fournis avec OrcaSlicer.

| Fichier | Type | Réglages principaux |
| --- | --- | --- |
| `N4Plus - PETG 0.16mm Finition.json` | Procédé | Couches de 0,16 mm (0,2 pour la première), 4 parois (Arachne), 5 couches dessus et 4 dessous, remplissage gyroïde à 15 %, paroi extérieure à 40 mm/s, pas de bordure |
| `PETG - Finition N4Plus.json` | Filament | Buse à 235 °C (245 °C en première couche), plateau à 70 °C (75 °C en première couche), ventilation de 30 à 50 %, rétraction de 0,8 mm, saut en Z de 0,2 mm, débit limité à 8 mm³/s |

Pour les utiliser : dans OrcaSlicer, Fichier > Importer > Importer des configurations, puis sélectionner les deux fichiers.

Ces réglages visent la finition plutôt que la vitesse. Sur une autre imprimante, reprends les valeurs dans tes propres profils plutôt que d'importer les fichiers.
