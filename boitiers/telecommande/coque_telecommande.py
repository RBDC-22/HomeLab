# Coque OUVERTE pour la telecommande T-Pico 2350 (carte 72 x 36 mm) + batterie LiPo
# Les 4 cotes sont ouverts au niveau de la carte : acces a l'USB-C, aux boutons et aux connecteurs.
# Deux pieces : dos (bac batterie + 4 piliers d'angle qui tiennent la carte) et face (cadre + fenetre,
# avec 4 jupes d'angle qui s'emboitent autour des piliers).
# Les cotes marquees (hypothese) sont a verifier sur ta carte et ta batterie : tout est parametre.
# Modelisation SDF + marching cubes : python3 coque_telecommande.py
import numpy as np
from skimage.measure import marching_cubes
import struct

import os
PAS = float(os.environ.get("PAS", "0.4"))   # finesse du maillage en mm : PAS=0.25 python3 ... pour un STL plus fin (et plus lourd)
# --- module mesure le 10/11/2026 : 72,5 x 37 mm, 12 mm d'epaisseur totale
CARTE_L, CARTE_W, PCB = 72.5, 37.0, 1.6
MOD_H    = 12.0    # epaisseur totale du module, de son dessous au dessus de l'ecran
ECRAN_H  = MOD_H - PCB
ECRAN_L, ECRAN_W = 58.0, 29.0       # fenetre (hypothese : zone active ~55 x 26, centree) ; a verifier
ECRAN_DX, ECRAN_DY = 0.0, 0.0       # decalage de la zone active par rapport au centre de la carte (a ajuster)
# --- batterie mesuree : 41 x 20 x 9 mm
BAT_L, BAT_W, BAT_T = 41.0, 20.0, 9.0
BAT_Z  = BAT_T + 1.5               # profondeur sous la carte (gonflement + jeu)
# --- coque
E      = 2.8          # paroi : partagee dans les coins entre le pilier (dos) et la jupe (face)
JEU_C  = 0.6          # jeu carte <-> paroi, de chaque cote
CH_L, CH_W = CARTE_L + 2*JEU_C, CARTE_W + 2*JEU_C
CH_R   = 1.5          # petit rayon interieur : les angles du module sont presque droits
RV     = CH_R + E
RZ     = 3.0
ZB     = E + BAT_Z            # dessous du circuit
ZP     = ZB + PCB             # dessus du circuit
Z_ECR  = ZP + ECRAN_H         # dessus de la dalle
Z_COUPE = Z_ECR + 0.4
H      = Z_COUPE + 2.2        # plafond de la face : 2,2 mm de cadre
COIN_X, COIN_Y = 9.0, 7.0   # taille des coins, le long des grands et des petits cotes (le reste est ouvert)
Z_BORD = ZB - 1.0           # hauteur du rebord entre les coins : 1 mm sous la carte
JUPE   = 1.3                # epaisseur des jupes de la face
JEU_S  = 0.15               # jeu jupe <-> pilier : 0,10 pour serrer plus, 0,25 pour serrer moins
X0, X1 = -E, CH_L + E
Y0, Y1 = -E, CH_W + E

# ------------------------------------------------------------------ primitives SDF
def rrect2d(x, y, x0, x1, y0, y1, r):
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    hx, hy = (x1 - x0) / 2 - r, (y1 - y0) / 2 - r
    qx, qy = np.abs(x - cx) - hx, np.abs(y - cy) - hy
    return np.hypot(np.maximum(qx, 0), np.maximum(qy, 0)) + np.minimum(np.maximum(qx, qy), 0) - r

def galet(x, y, z, x0, x1, y0, y1, z0, z1, rv, rz):
    d2 = rrect2d(x, y, x0, x1, y0, y1, rv)
    wz = np.abs(z - (z0 + z1) / 2) - ((z1 - z0) / 2 - rz)
    wx = d2 + rz
    return np.minimum(np.maximum(wx, wz), 0) + np.hypot(np.maximum(wx, 0), np.maximum(wz, 0)) - rz

def boite(x, y, z, x0, x1, y0, y1, z0, z1, r=0.0):
    d2 = rrect2d(x, y, x0, x1, y0, y1, r) if r > 0 else np.maximum(np.maximum(x0 - x, x - x1), np.maximum(y0 - y, y - y1))
    return np.maximum(d2, np.maximum(z0 - z, z - z1))

def fente_y(x, y, z, xc, y0, y1, z0, z1, w):  # fente verticale traversant une paroi d'axe y
    return np.maximum(rrect2d(x, z, xc - w / 2, xc + w / 2, z0, z1, w / 2 - 0.01), np.maximum(y0 - y, y - y1))

def fente_x(x, y, z, yc, x0, x1, z0, z1, w):  # fente verticale traversant une paroi d'axe x
    return np.maximum(rrect2d(y, z, yc - w / 2, yc + w / 2, z0, z1, w / 2 - 0.01), np.maximum(x0 - x, x - x1))

U = np.minimum                  # union
I = np.maximum                  # intersection
def D(a, b): return np.maximum(a, -b)   # difference

# ------------------------------------------------------------------ pieces
def coque(x, y, z):
    return galet(x, y, z, X0, X1, Y0, Y1, 0, H, RV, RZ)

def cavite(x, y, z, z0, z1):
    return boite(x, y, z, 0, CH_L, 0, CH_W, z0, z1, CH_R)

def coins(x, y):
    """Les 4 coins (en plan) : COIN_X le long des grands cotes, COIN_Y le long des petits. Negatif dedans."""
    d = np.full(np.broadcast(x, y).shape, 1e3, dtype=np.float32)
    for xa, xb in [(-50, COIN_X), (CH_L - COIN_X, CH_L + 50)]:
        for ya, yb in [(-50, COIN_Y), (CH_W - COIN_Y, CH_W + 50)]:
            d = U(d, np.maximum(np.maximum(xa - x, x - xb), np.maximum(ya - y, y - yb)))
    return d

def base(x, y, z):
    ext = rrect2d(x, y, X0, X1, Y0, Y1, RV)                 # distance au contour exterieur (negatif dedans)
    k = coins(x, y)
    s = I(coque(x, y, z), z - Z_COUPE)
    s = D(s, cavite(x, y, z, E, Z_COUPE + 1))
    # cotes ouverts : entre les coins, la paroi s'arrete sous la carte (acces USB, boutons, connecteurs)
    s = D(s, I(-k, Z_BORD - z))
    # dans les coins, la moitie exterieure de la paroi est laissee a la jupe de la face
    s = D(s, I(I(k, Z_BORD - z), -(ext + JUPE + JEU_S)))
    # cales sous la carte + butees laterales (0,2 mm de jeu) dans les 4 coins
    g = JEU_C - 0.2
    for sx in (0, 1):
        for sy in (0, 1):
            def bx(b): return (-1, b) if sx == 0 else (CH_L - b, CH_L + 1)
            def by(b): return (-1, b) if sy == 0 else (CH_W - b, CH_W + 1)
            pil = ext + JUPE + JEU_S                                              # limite exterieure d'un pilier
            xa, xb = bx(COIN_X + 6.0); ya, yb = by(6.0 + JEU_C)
            s = U(s, I(I(boite(x, y, z, xa, xb, ya, yb, 1, ZB), coque(x, y, z)), U(z - Z_BORD, pil)))   # cale
            xa, xb = bx(COIN_X); ya, yb = by(g)
            s = U(s, I(boite(x, y, z, xa, xb, ya, yb, Z_BORD - 1, Z_COUPE), pil))              # butee y, pleine hauteur
            xa, xb = bx(g); ya, yb = by(COIN_Y)
            s = U(s, I(boite(x, y, z, xa, xb, ya, yb, Z_BORD - 1, Z_COUPE), pil))              # butee x
    return s

def face(x, y, z):
    ext = rrect2d(x, y, X0, X1, Y0, Y1, RV)
    s = I(coque(x, y, z), Z_COUPE - z)                                            # plaque du dessus
    # jupes : dans les 4 coins, la peau exterieure descend autour des piliers du dos (tenue par serrage)
    jupe = I(I(coque(x, y, z), coins(x, y)), I(-(ext + JUPE), I(Z_BORD + 0.3 - z, z - Z_COUPE - 0.5)))
    s = U(s, jupe)
    cx, cy = CH_L / 2 + ECRAN_DX, CH_W / 2 + ECRAN_DY
    fen = np.maximum(rrect2d(x, y, cx - ECRAN_L / 2, cx + ECRAN_L / 2, cy - ECRAN_W / 2, cy + ECRAN_W / 2, 2.0), (Z_COUPE - 1 - z))
    s = D(s, fen)
    return s

# ------------------------------------------------------------------ maillage
def mailler(f, zmin, zmax, nom):
    m = 3 * PAS + 0.0137                              # decalage : aucun noeud pile sur une surface
    xs = np.arange(X0 - m, X1 + m, PAS)
    ys = np.arange(Y0 - m, Y1 + m, PAS)
    zs = np.arange(zmin - m, zmax + m, PAS)
    vol = np.empty((len(xs), len(ys), len(zs)), dtype=np.float32)
    Yg, Zg = np.meshgrid(ys, zs, indexing='ij')
    for i, xv in enumerate(xs):                       # tranche par tranche : memoire raisonnable
        vol[i] = f(np.full_like(Yg, xv), Yg, Zg)
    vol[0, :, :] = vol[-1, :, :] = 1; vol[:, 0, :] = vol[:, -1, :] = 1; vol[:, :, 0] = vol[:, :, -1] = 1
    verts, faces, _, _ = marching_cubes(vol, 0.0, spacing=(PAS, PAS, PAS), allow_degenerate=False)
    verts += np.array([xs[0], ys[0], zs[0]])
    ecrire_stl(nom, verts, faces)
    return verts, faces


def ecrire_stl(nom, v, f):
    t = v[f]
    n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    data = np.zeros(len(f), dtype=[('n', '<f4', 3), ('v', '<f4', (3, 3)), ('a', '<u2')])
    data['n'] = n; data['v'] = t
    with open(nom, 'wb') as fh:
        fh.write(b'Coque telecommande T-Pico'.ljust(80, b' '))
        fh.write(struct.pack('<I', len(f)))
        fh.write(data.tobytes())


if __name__ == '__main__':
    vb, fb = mailler(base, 0, Z_COUPE, 'coque_dos.stl')
    vc, fc = mailler(face, Z_BORD, H, 'coque_face.stl')
    print('dos', vb.min(0).round(1), vb.max(0).round(1), len(fb))
    print('face', vc.min(0).round(1), vc.max(0).round(1), len(fc))
