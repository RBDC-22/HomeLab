# Deux coques « esprit station S3 » pour le compagnon T-Pico 2350 (sans batterie)

Même langage que le boîtier de la station S3 : bloc très arrondi (arêtes de 10,4 mm), lèvre qui s'emboîte, 4 vis de portable M2 aux coins, gorges décoratives. Le support est intégré : pas de berceau à part.

| Modèle | Pièces | Taille | Allure |
| --- | --- | --- | --- |
| **A « galet incliné »** | `A_corps.stl` + `A_cadre.stl` | 92 × 49 × 36 mm | Bloc couché, dessus incliné à 28°. La carte entre par le dessus, un cadre vissé tient l'écran. Bas et discret. |
| **B « petite borne »** | `B_corps.stl` + `B_dos.stl` | 92 × 43 × 68 mm | Bloc debout, penché de 15° en arrière, 13 mm de façade au-dessus et au-dessous de l'écran. La carte entre par l'arrière, une plaque vissée la presse contre la façade. Lisible de plus loin. |

## Impression (PETG, profil « N4Plus - PETG 0.16mm Finition »)

- `A_corps.stl` : posé sur sa base, sans support ; remplissage 10-15 % (le dessous est plein).
- `A_cadre.stl` : retourné, le dessus sur le plateau.
- `B_corps.stl` : à tourner dans le slicer pour le poser **sur sa façade** (fenêtre au plateau), sans support.
- `B_dos.stl` : à poser sur sa face extérieure, plots vers le haut.

Le slicer peut proposer de « poser sur une face » (OrcaSlicer : outil *Poser sur la face*, touche F).

## Montage

- **A** : carte dans le corps, écran vers le haut, sur les 4 cales d'angle. Cadre par-dessus, 4 vis M2 de 4 à 6 mm.
- **B** : carte posée écran contre la façade (fenêtre), par l'arrière. Plaque de dos par-dessus : ses 4 plots appuient sur les coins du circuit. 4 vis M2.

## Connecteurs

USB-C et HDMI sortent par une large fente à chaque bout. Sur les grands côtés, une fente de 20 mm à chaque bout pour les boutons Reset / Boot et les QWIIC : le schéma de LilyGO ne donne pas de cotes mécaniques, donc vérifie les positions sur ta carte et ajuste `FENTE_COTE` au besoin.

## Réglages (en haut de `coques_s3.py`)

| Réglage | Défaut | Rôle |
| --- | --- | --- |
| `A_INCL` | 28° | Inclinaison du galet |
| `B_INCL` | 15° | Inclinaison de la borne |
| `ECRAN_L`, `ECRAN_W`, `ECRAN_DX`, `ECRAN_DY` | 58 × 29, centrée | Fenêtre, à mesurer sur la dalle |
| `FENTE_COTE` | 20 mm | Longueur des fentes des grands côtés |
| `JEU` | 0,30 | Jeu de la lèvre |
| `VIS_*` | M2 | Vis (M2,5 : `VIS_AVANT` 2.1, `VIS_PASSAGE` 2.9, `VIS_TETE` 5.6) |

Regénérer : `python3 coques_s3.py` (les deux), `python3 coques_s3.py A` ou `B` pour un seul ; `PAS=0.5` pour un essai rapide.
