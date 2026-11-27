# Boitier "cube tres arrondi" pour la station WeatherBox (DFR1154) + BH1750 + BME280
# Trois compartiments cote a cote : carte | lumiere | environnement
# Lumiere : meme prise de lumiere en facade que la station T-Display S3 Pro (boitier_couvercle2.stl) :
#   module plaque contre l'interieur de la facade dans un logement 32,6 x 24,6 x 8 mm,
#   trou conique 15 -> 11 mm a 26,3 mm du mur cote fils (6,3 mm du mur oppose), centre en hauteur,
#   deux gorges decoratives autour, ouverture de 12 mm pour les fils sur le cote du logement.
# VERSION VIS : 4 vis de portable (M2) aux quatre coins, colonnes dans la base, lamages dans le couvercle.
#   La chambre est 3 mm plus profonde (57 au lieu de 54) pour loger la colonne avant gauche devant la carte.
# Genere boitier_s3_base.stl et boitier_s3_couvercle.stl (millimetres).
# Modelisation par champs de distance (SDF) + marching cubes : python3 boitier_s3.py
import numpy as np
from skimage.measure import marching_cubes
import struct, sys

# ------------------------------------------------------------------ parametres
import os
PAS = float(os.environ.get("PAS", "0.4"))   # finesse du maillage en mm : PAS=0.25 python3 ... pour un STL plus fin (et plus lourd)
E       = 2.4           # epaisseur des parois
RV      = 10.4          # rayon des aretes verticales exterieures
RZ      = 4.0           # arrondi des aretes haut / bas
# chambre principale (carte DFR1154 42 x 42, 3 mm de jeu par cote)
CH_L    = 48.0          # largeur (x) de la chambre carte
CH_P    = 57.0          # profondeur (y) de toutes les chambres
CARTE_Y0 = 6.0          # la carte est a 6 mm de la facade (place de la colonne de vis) ...
# ... et a CH_P - CARTE_Y0 - 42 = 9 mm de la paroi arriere : place pour le faisceau Gravity
# (4 fils) qui se replie du cote du port USB-C. La fiche USB-C entre par la fente.
CH_R    = RV - E        # rayon interieur concentrique : paroi d'epaisseur constante
CARTE   = 42.0
CALE_Z  = 5.0           # hauteur des cales sous la carte (composants du dessous)
PCB     = 1.6
# chambres capteurs, a la suite de la carte (modules montes debout dans une rainure)
SEP     = 2.4           # parois de separation
LUM_L   = 36.0          # largeur interieure de la chambre lumiere (logement de 35,8 mm)
CS_L    = 24.0          # largeur interieure de la chambre environnement
RAIN_W  = 1.9           # rainure pour un circuit de 1,6 mm
RAIN_H  = 4.0           # hauteur du rail qui tient le module debout
# hauteurs
H       = 36.0          # hauteur totale (logement lumiere de 27,8 mm debout + cables)
Z_COUPE = 30.0          # plan de separation base / couvercle
LEVRE_H = 3.0           # levre du couvercle qui s'emboite dans la base
LEVRE_E = 2.4          # 6 passages de buse de 0,4 : assez epais pour ne pas accrocher
JEU     = 0.30
# vis de portable : M2 par defaut (M2,5 : VIS_AVANT 2.1, VIS_PASSAGE 2.9, VIS_TETE 5.6)
VIS_AVANT   = 1.7       # avant-trou dans la colonne (la vis taille son filet dans le plastique)
VIS_PASSAGE = 2.4       # trou de passage dans le couvercle
VIS_TETE    = 4.8       # lamage pour la tete
VIS_SOUS_TETE = 1.4     # matiere sous la tete : une vis de 4 mm prend 2,6 mm dans la colonne
VIS_PROF    = 9.0       # profondeur de l'avant-trou
COL_R       = 2.5       # rayon des colonnes
COL_D       = 3.0       # distance du centre aux deux parois du coin
# fente USB-C (paroi arriere, au-dessus de la chambre principale)
USB_X0, USB_X1 = 6.0, 42.0          # large : le port est decale, position exacte inconnue
USB_ZC  = E + CALE_Z + PCB + 1.7    # centre du port ~1,7 mm au-dessus du circuit
USB_H   = 10.0          # la fiche (surmoulage compris) entre dans le boitier jusqu'au port

LUM_X0 = CH_L + SEP                 # chambre lumiere
LUM_X1 = LUM_X0 + LUM_L
# logement du module lumiere (repris de la station T-Display S3 Pro)
POCHE_L, POCHE_H, POCHE_P, POCHE_E = 32.6, 24.6, 8.0, 1.6   # interieur long x haut, profondeur, parois
POCHE_X0 = LUM_X0 + (LUM_L - POCHE_L) / 2                    # bord interieur cote fils (cote carte)
POCHE_Z0 = E                                                 # le module repose sur le fond
TROU_X   = POCHE_X0 + 26.3                                   # centre de la puce
TROU_Z   = POCHE_Z0 + POCHE_H / 2
ENV_X0 = LUM_X1 + SEP               # chambre environnement
ENV_X1 = ENV_X0 + CS_L
X0, X1 = -E, ENV_X1 + E             # exterieur
Y0, Y1 = -E, CH_P + E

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

# ------------------------------------------------------------------ vis
VIS = [(COL_D, COL_D, -1, -1), (COL_D, CH_P - COL_D, -1, 1),
       (ENV_X1 - COL_D, COL_D, 1, -1), (ENV_X1 - COL_D, CH_P - COL_D, 1, 1)]   # (x, y, cote x, cote y)

def colonnes(x, y, z, z0, z1, r):
    """Colonnes rondes, raccordees au coin du boitier par un bloc plein."""
    d = np.full(np.broadcast(x, y, z).shape, 1e3, dtype=np.float32)
    for (px, py, sx, sy) in VIS:
        cyl = np.hypot(x - px, y - py) - r
        coin = boite(x, y, z, min(px, px + sx * 9), max(px, px + sx * 9), min(py, py + sy * 9), max(py, py + sy * 9), -1e3, 1e3)
        d = U(d, U(cyl, I(coin, np.hypot(x - px, y - py) - (r + 9))))
    return I(d, np.maximum(z0 - z, z - z1))

def percages(x, y, z, r, z0, z1):
    d = np.full(np.broadcast(x, y, z).shape, 1e3, dtype=np.float32)
    for (px, py, sx, sy) in VIS:
        d = U(d, np.hypot(x - px, y - py) - r)
    return I(d, np.maximum(z0 - z, z - z1))

# ------------------------------------------------------------------ pieces
def coque(x, y, z):
    return galet(x, y, z, X0, X1, Y0, Y1, 0, H, RV, RZ)

def chambres(x, y, z, z0, z1):
    ch  = boite(x, y, z, 0, CH_L, 0, CH_P, z0, z1, CH_R)
    lum = boite(x, y, z, LUM_X0, LUM_X1, 0, CH_P, z0, z1, 1.5)   # coins vifs : le logement va jusqu'aux parois
    env = boite(x, y, z, ENV_X0, ENV_X1, 0, CH_P, z0, z1, CH_R)
    return U(ch, U(lum, env))

def rail(x, y, z, xc, yc, long_x, longueur):
    """Rail pose au fond, avec une rainure ou le module se tient debout (axe x ou y)."""
    if long_x:
        bloc = boite(x, y, z, xc - longueur / 2, xc + longueur / 2, yc - 2.6, yc + 2.6, 1, E + RAIN_H)
        rain = boite(x, y, z, xc - longueur / 2 - 1, xc + longueur / 2 + 1, yc - RAIN_W / 2, yc + RAIN_W / 2, E + 0.6, E + RAIN_H + 1)
    else:
        bloc = boite(x, y, z, xc - 2.6, xc + 2.6, yc - longueur / 2, yc + longueur / 2, 1, E + RAIN_H)
        rain = boite(x, y, z, xc - RAIN_W / 2, xc + RAIN_W / 2, yc - longueur / 2 - 1, yc + longueur / 2 + 1, E + 0.6, E + RAIN_H + 1)
    return D(bloc, rain)

def logement(x, y, z):
    """Cadre de 1,6 mm autour du module, profond de 8 mm, colle a l'interieur de la facade (y = 0)."""
    ext = boite(x, y, z, POCHE_X0 - POCHE_E, POCHE_X0 + POCHE_L + POCHE_E, -1, POCHE_P,
                1, POCHE_Z0 + POCHE_H + POCHE_E)
    intr = boite(x, y, z, POCHE_X0, POCHE_X0 + POCHE_L, -2, POCHE_P + 1, POCHE_Z0, POCHE_Z0 + POCHE_H)
    fils = boite(x, y, z, POCHE_X0 - POCHE_E - 1, POCHE_X0 + 0.5, -2, POCHE_P + 1,
                 POCHE_Z0 + 6.3, POCHE_Z0 + 18.3)                  # ouverture de 12 mm cote carte
    return D(D(ext, intr), fils)

def prise_lumiere(x, y, z):
    """Trou conique 15 -> 11 mm a travers la facade + deux gorges decoratives en V."""
    r = np.hypot(x - TROU_X, z - TROU_Z)
    prof = np.clip(y - Y0, 0, E)                                   # 0 en facade, E a l'interieur
    trou = np.maximum(r - (7.5 - 2.0 * prof / E), np.maximum(Y0 - 1 - y, y - 1))
    def gorge(rc, demi_l, h):                                      # V : profondeur h au centre
        return np.maximum((y - Y0) - h * (1 - np.abs(r - rc) / demi_l), Y0 - 1 - y)
    return U(trou, U(gorge(10.0, 1.8, 0.7), gorge(13.5, 1.1, 0.5)))

def base(x, y, z):
    s = I(coque(x, y, z), z - Z_COUPE)
    # trois chambres ouvertes vers le haut ; les parois de separation sont la matiere laissee entre elles
    s = D(s, chambres(x, y, z, E, Z_COUPE + 1))
    # passages des fils en haut des parois : carte -> lumiere, puis lumiere -> environnement
    s = D(s, boite(x, y, z, CH_L - 1, LUM_X0 + 1, CH_P - 18, CH_P - 6, Z_COUPE - 10, Z_COUPE + 1, 0))
    s = D(s, boite(x, y, z, LUM_X1 - 1, ENV_X0 + 1, CH_P - 18, CH_P - 6, Z_COUPE - 10, Z_COUPE + 1, 0))
    # cales (sous la carte) + nervures de centrage (0,3 mm de jeu)
    zc = E + CALE_Z
    cy0, cy1 = CARTE_Y0, CARTE_Y0 + CARTE                      # la carte en y
    cym = (cy0 + cy1) / 2
    xg, xd = (CH_L - CARTE) / 2, (CH_L + CARTE) / 2            # la carte en x (3 .. 45)
    pieces_ = [
        boite(x, y, z, -1, xg + 2, cym - 6, cym + 6, 1, zc),               # gauche
        boite(x, y, z, -1, xg - 0.3, cym - 6, cym + 6, 1, zc + PCB + 3),
        boite(x, y, z, xd - 2, CH_L + 1, cym - 6, cym + 6, 1, zc),         # droite
        boite(x, y, z, xd + 0.3, CH_L + 1, cym - 6, cym + 6, 1, zc + PCB + 3),
        boite(x, y, z, CH_L / 2 - 6, CH_L / 2 + 6, -1, cy0 + 2, 1, zc),    # facade
        boite(x, y, z, CH_L / 2 - 6, CH_L / 2 + 6, -1, cy0 - 0.3, 1, zc + PCB + 3),
    ]
    # arriere : deux butees basses aux coins (au ras de la carte) pour laisser passer
    # la fiche USB-C et le faisceau au-dessus, ou que soit le port sur le bord
    for x0_, x1_ in [(xg, xg + 5), (xd - 5, xd)]:
        pieces_.append(boite(x, y, z, x0_, x1_, cy1 - 2, cy1 + 2.5, 1, zc))
        pieces_.append(boite(x, y, z, x0_, x1_, cy1 + 0.3, cy1 + 2.5, 1, zc + PCB))
    for pc in pieces_:
        s = U(s, I(pc, coque(x, y, z)))
    # BH1750 : logement plaque contre la facade + prise de lumiere (comme la station T-Display S3 Pro)
    s = U(s, I(logement(x, y, z), coque(x, y, z)))
    s = D(s, prise_lumiere(x, y, z))
    # BME280 debout au centre de sa chambre, ventilee sur trois cotes
    ex = (ENV_X0 + ENV_X1) / 2
    s = U(s, rail(x, y, z, ex, CH_P / 2, True, 20.0))
    for yc in np.arange(6, CH_P - 4, 5.0):
        if min(abs(yc - COL_D), abs(yc - (CH_P - COL_D))) < COL_R + 1.2: continue
        s = D(s, fente_x(x, y, z, yc, ENV_X1 - 1, X1 + 1, 4.5, 26.0, 1.8))
    for xc in np.arange(ENV_X0 + 4, ENV_X1 - 2, 4.5):
        if abs(xc - (ENV_X1 - COL_D)) < COL_R + 1.2: continue
        s = D(s, fente_y(x, y, z, xc, Y0 - 1, 1, 4.5, 26.0, 1.8))
        s = D(s, fente_y(x, y, z, xc, CH_P - 1, Y1 + 1, 4.5, 26.0, 1.8))
    # fente USB-C (paroi arriere, chambre principale)
    usb = np.maximum(rrect2d(x, z, USB_X0, USB_X1, USB_ZC - USB_H / 2, USB_ZC + USB_H / 2, 3.0),
                     np.maximum(CH_P - 1 - y, y - (Y1 + 1)))
    s = D(s, usb)
    # colonnes de vis + avant-trous
    s = U(s, I(colonnes(x, y, z, 1, Z_COUPE, COL_R), coque(x, y, z)))
    s = D(s, percages(x, y, z, VIS_AVANT / 2, Z_COUPE - VIS_PROF, Z_COUPE + 1))
    return s

def couvercle(x, y, z):
    s = I(coque(x, y, z), Z_COUPE - z)
    # memes chambres que la base : les parois de separation se prolongent jusqu'au plafond
    s = D(s, chambres(x, y, z, Z_COUPE - 1, H - E))
    # levre interieure (anneau le long de chaque chambre) qui s'emboite dans la base
    d_in = chambres(x, y, z, -1e3, 1e3)                     # distance a la cavite (negative dedans)
    anneau = I(I(d_in + JEU, -(d_in + JEU + LEVRE_E)), I(Z_COUPE - LEVRE_H - z, z - (Z_COUPE + 0.5)))
    anneau = D(anneau, boite(x, y, z, POCHE_X0 - POCHE_E - 0.5, POCHE_X0 + POCHE_L + POCHE_E + 0.5, -2,
                             POCHE_P + 0.5, 0, POCHE_Z0 + POCHE_H + POCHE_E + 0.5))   # place du logement
    anneau = D(anneau, colonnes(x, y, z, -1e3, 1e3, COL_R + JEU))     # la levre contourne les colonnes
    s = U(s, anneau)
    # bossages au-dessus des colonnes, trou de passage et lamage pour la tete
    s = U(s, I(colonnes(x, y, z, Z_COUPE, H - 1, VIS_TETE / 2 + 1.2), coque(x, y, z)))
    s = D(s, percages(x, y, z, VIS_PASSAGE / 2, Z_COUPE - 1, H + 1))
    s = D(s, percages(x, y, z, VIS_TETE / 2, Z_COUPE + VIS_SOUS_TETE, H + 1))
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
        fh.write(b'Boitier station DFR1154'.ljust(80, b' '))
        fh.write(struct.pack('<I', len(f)))
        fh.write(data.tobytes())

if __name__ == '__main__':
    vb, fb = mailler(base, 0, Z_COUPE, 'boitier_s3_base.stl')
    vc, fc = mailler(couvercle, Z_COUPE - LEVRE_H - 0.5, H, 'boitier_s3_couvercle.stl')
    print('base', vb.min(0).round(1), vb.max(0).round(1), len(fb), 'triangles')
    print('couvercle', vc.min(0).round(1), vc.max(0).round(1), len(fc), 'triangles')
