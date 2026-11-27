# Coque de bureau pour le compagnon T-Pico 2350 (sans batterie)

Trois pièces, dans l'esprit du T-Embed CC1101 Plus : galet aux angles bien arrondis, cadre fin autour de l'écran.

| Fichier | Rôle | Taille |
| --- | --- | --- |
| `coque_dos.stl` | Bac plat, 4 piliers d'angle qui tiennent la carte, cotés ouverts (USB-C, HDMI, boutons, QWIIC), fentes d'aération | 79 × 44 × 16 mm |
| `coque_face.stl` | Cadre + fenêtre, 4 jupes d'angle qui s'emboîtent sur les piliers | 79 × 44 × 15 mm |
| `support.stl` | Berceau de bureau incliné à 28°, la coque s'y pose et s'en retire à la main | 90 × 38 × 24 mm |

## Impression (PETG, profil « N4Plus - PETG 0.16mm Finition »)

- `coque_dos.stl` : à plat, fond sur le plateau, sans support.
- `coque_face.stl` : **retournée** (le dessus du cadre sur le plateau), sans support.
- `support.stl` : à plat sur son socle, sans support, remplissage 10-15 %.

## Montage

1. Carte dans le dos, écran vers le haut ; elle repose sur les 4 cales d'angle.
2. Face par-dessus : les 4 jupes d'angle s'emboîtent autour des piliers, à la main. Trop dur ou trop lâche : `JEU_S` dans le script (0,15 par défaut).
3. Coque dans le berceau, **boutons Reset/Boot vers le haut** : la lèvre basse du berceau recouvre le côté qui est en bas. L'USB-C et le HDMI, aux deux bouts, restent libres ; un passage au milieu du dossier laisse passer un câble coudé.

## Réglages (en haut de `coque_bureau.py`)

| Réglage | Défaut | Rôle |
| --- | --- | --- |
| `INCLINAISON` | 28° | 25° pour un écran plus couché, 35° pour une lecture plus de face |
| `ECRAN_L`, `ECRAN_W`, `ECRAN_DX`, `ECRAN_DY` | 58 × 29, centré | Fenêtre : à mesurer sur la dalle |
| `JEU_S` | 0,15 | Serrage face/dos |
| `S_JEU` | 0,3 | Jeu de la coque dans le berceau |
| `DESSOUS` | 1,0 | Espace sous la carte (composants du dessous) |

Regénérer : `python3 coque_bureau.py` (environ 2 min ; `PAS=0.4 python3 coque_bureau.py` pour un essai rapide).
