# Coque de bureau pour le compagnon T-Pico 2350 (carte 72,5 x 37 mm), SANS batterie,
# dans l'esprit du T-Embed CC1101 Plus : galet aux angles bien arrondis, cadre fin autour de l'ecran.
# Trois pieces :
#   coque_dos.stl    : bac plat + 4 piliers d'angle qui tiennent la carte (cotes ouverts : USB-C, HDMI, boutons, QWIIC)
#   coque_face.stl   : cadre + fenetre, 4 jupes d'angle qui s'emboitent autour des piliers
#   support.stl      : berceau de bureau incline (INCLINAISON degres), la coque s'y pose et s'en retire a la main
# Modelisation SDF + marching cubes : python3 coque_bureau.py   (PAS=0.4 python3 coque_bureau.py pour un essai rapide)
import os, struct
import numpy as np
from skimage.measure import marching_cubes

PAS = float(os.environ.get('PAS', '0.25'))
# --- module mesure : 72,5 x 37 mm, 12 mm d'epaisseur totale (dessous de la carte -> dessus de l'ecran)
CARTE_L, CARTE_W, PCB = 72.5, 37.0, 1.6
MOD_H   = 12.0
ECRAN_H = MOD_H - PCB
ECRAN_L, ECRAN_W = 58.0, 29.0       # fenetre (zone active ~55 x 26, centree) ; a verifier sur la carte
ECRAN_DX, ECRAN_DY = 0.0, 0.0       # decalage de la zone active par rapport au centre de la carte
# --- coque
E      = 2.8          # paroi, partagee dans les coins entre pilier (dos) et jupe (face)
DESSOUS = 1.0         # espace sous la carte (composants du dessous), sans batterie
JEU_C  = 0.6          # jeu carte <-> paroi, de chaque cote
CH_L, CH_W = CARTE_L + 2*JEU_C, CARTE_W + 2*JEU_C
CH_R   = 1.5          # rayon interieur : les angles du module sont presque droits
RV     = 7.0          # rayon des angles exterieurs (esprit T-Embed : bien arrondi)
RZ     = 2.6          # arrondi des aretes haut et bas
ZB     = E + DESSOUS          # dessous du circuit
ZP     = ZB + PCB             # dessus du circuit
Z_ECR  = ZP + ECRAN_H         # dessus de la dalle
Z_COUPE = Z_ECR + 0.4
H      = Z_COUPE + 2.0        # plafond de la face : 2 mm de cadre
COIN_X, COIN_Y = 9.0, 7.0     # taille des coins (le reste des cotes est ouvert)
Z_BORD = ZB - 1.0             # hauteur du rebord entre les coins : 1 mm sous la carte
JUPE   = 1.3                  # epaisseur des jupes de la face
JEU_S  = 0.15                 # jeu jupe <-> pilier : 0,10 serre plus, 0,25 serre moins
X0, X1 = -E, CH_L + E
Y0, Y1 = -E, CH_W + E
# --- support de bureau
INCLINAISON = 28.0    # degres par rapport a la table (25-35 : lecture assise a 50-70 cm)
S_EP   = 3.2          # epaisseur du dossier et de la levre
S_LEVRE = 7.0         # hauteur de la levre avant, au-dessus du dessous de la coque
S_BOUT = 3.4          # hauteur des butees aux deux bouts (sous la carte : l'USB-C et le HDMI restent libres)
S_JEU  = 0.3          # jeu coque <-> berceau
S_SOCLE = 3.0         # epaisseur du socle
S_RV   = 8.0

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

U = np.minimum
I = np.maximum
def D(a, b): return np.maximum(a, -b)

# ------------------------------------------------------------------ coque
def coque(x, y, z):
    return galet(x, y, z, X0, X1, Y0, Y1, 0, H, RV, RZ)

def cavite(x, y, z, z0, z1):
    return boite(x, y, z, 0, CH_L, 0, CH_W, z0, z1, CH_R)

def coins(x, y):
    d = np.full(np.broadcast(x, y).shape, 1e3, dtype=np.float32)
    for xa, xb in [(-50, COIN_X), (CH_L - COIN_X, CH_L + 50)]:
        for ya, yb in [(-50, COIN_Y), (CH_W - COIN_Y, CH_W + 50)]:
            d = U(d, np.maximum(np.maximum(xa - x, x - xb), np.maximum(ya - y, y - yb)))
    return d

def dos(x, y, z):
    ext = rrect2d(x, y, X0, X1, Y0, Y1, RV)
    k = coins(x, y)
    s = I(coque(x, y, z), z - Z_COUPE)
    s = D(s, cavite(x, y, z, E, Z_COUPE + 1))
    s = D(s, I(-k, Z_BORD - z))                                   # cotes ouverts entre les coins
    s = D(s, I(I(k, Z_BORD - z), -(ext + JUPE + JEU_S)))          # place pour la jupe dans les coins
    # 4 rainures d'aeration sous la carte (le RP2350 chauffe un peu avec les animations)
    for i in range(4):
        xc = CH_L / 2 + (i - 1.5) * 10
        s = D(s, boite(x, y, z, xc - 1.2, xc + 1.2, 8, CH_W - 8, -1, E + 1, 1.1))
    g = JEU_C - 0.2
    for sx in (0, 1):
        for sy in (0, 1):
            def bx(b): return (-1, b) if sx == 0 else (CH_L - b, CH_L + 1)
            def by(b): return (-1, b) if sy == 0 else (CH_W - b, CH_W + 1)
            pil = ext + JUPE + JEU_S
            xa, xb = bx(COIN_X + 6.0); ya, yb = by(6.0 + JEU_C)
            s = U(s, I(I(boite(x, y, z, xa, xb, ya, yb, 1, ZB), coque(x, y, z)), U(z - Z_BORD, pil)))   # cale
            xa, xb = bx(COIN_X); ya, yb = by(g)
            s = U(s, I(boite(x, y, z, xa, xb, ya, yb, Z_BORD - 1, Z_COUPE), pil))              # butee y
            xa, xb = bx(g); ya, yb = by(COIN_Y)
            s = U(s, I(boite(x, y, z, xa, xb, ya, yb, Z_BORD - 1, Z_COUPE), pil))              # butee x
    return s

def face(x, y, z):
    ext = rrect2d(x, y, X0, X1, Y0, Y1, RV)
    s = I(coque(x, y, z), Z_COUPE - z)
    jupe = I(I(coque(x, y, z), coins(x, y)), I(-(ext + JUPE), I(Z_BORD + 0.3 - z, z - Z_COUPE - 0.5)))
    s = U(s, jupe)
    cx, cy = CH_L / 2 + ECRAN_DX, CH_W / 2 + ECRAN_DY
    fen = np.maximum(rrect2d(x, y, cx - ECRAN_L / 2, cx + ECRAN_L / 2, cy - ECRAN_W / 2, cy + ECRAN_W / 2, 2.5), Z_COUPE - 1 - z)
    s = D(s, fen)
    # chanfrein interieur de la fenetre (esprit T-Embed : le cadre "plonge" vers la dalle)
    cham = rrect2d(x, y, cx - ECRAN_L / 2, cx + ECRAN_L / 2, cy - ECRAN_W / 2, cy + ECRAN_W / 2, 2.5) - (z - Z_COUPE)
    s = D(s, I(cham, Z_COUPE - 1 - z))
    return s

# ------------------------------------------------------------------ support
TH = np.radians(INCLINAISON)
CT, ST = np.cos(TH), np.sin(TH)
# repere de la coque dans le berceau : u = x (grand cote, horizontal), v = y (vers le haut de l'ecran), w = normale a l'ecran
# monde : y = v*cos - w*sin + YO, z = v*sin + w*cos + ZO.  L'arete basse arriere du corps touche le socle.
V_MIN, W_MIN = Y0 - S_EP, -S_EP
ZO = S_SOCLE - (V_MIN * ST + W_MIN * CT)
YO = 10.0 - (V_MIN * CT - W_MIN * ST)

V_HAUT = Y1 - 12                                    # le dossier tient les deux tiers bas de la coque
_cs = [(v, w) for v in (V_MIN, Y1) for w in (W_MIN, S_LEVRE)]
_ys = [v * CT - w * ST + YO for v, w in _cs]
Y_AV = min(_ys) - 2.0
Y_AR = V_HAUT * CT + YO + 2.0                        # le socle va 2 mm derriere le haut du dossier

def vers_coque(y, z):
    v = (y - YO) * CT + (z - ZO) * ST
    w = -(y - YO) * ST + (z - ZO) * CT
    return v, w

def support(x, y, z):
    v, w = vers_coque(y, z)
    u = x
    # corps du berceau, dans le repere de la coque : dossier + levre basse + butees aux bouts
    # dossier plein : tout ce qui est derriere la coque, jusqu'a la table (le slicer le remplit a 10-15 %)
    dossier = boite(u, v, w, X0 - S_EP, X1 + S_EP, V_MIN, V_HAUT, -60, 0.0)
    levre   = boite(u, v, w, X0 - S_EP, X1 + S_EP, V_MIN, Y0 + S_EP, -60, S_LEVRE)
    bouts   = U(boite(u, v, w, X0 - S_EP, X0, V_MIN, Y1 - 10, -60, S_BOUT),
                boite(u, v, w, X1, X1 + S_EP, V_MIN, Y1 - 10, -60, S_BOUT))
    corps = U(U(dossier, levre), bouts)
    corps = I(corps, galet(u, v, w, X0 - S_EP, X1 + S_EP, V_MIN, V_HAUT, -60, S_LEVRE + 0.01, S_RV, 1.5))
    corps = I(corps, y - Y_AR + 1.5)                               # dos vertical, a l'aplomb du socle
    # passage de cable au milieu du dossier, pour un USB-C coude ou un cable qui longe la coque
    corps = D(corps, boite(u, v, w, CH_L / 2 - 7, CH_L / 2 + 7, V_MIN - 1, Y0 + 14, -60, -S_EP, 3.0))
    # empreinte de la coque, avec du jeu
    corps = D(corps, coque(u, v, w) - S_JEU)
    # socle : de 2 mm devant la levre jusque sous le dossier (le haut de la coque surplombe un peu)
    socle = galet(x, y, z, X0 - S_EP - 2, X1 + S_EP + 2, Y_AV, Y_AR, 0, S_SOCLE, S_RV, 1.2)
    return np.maximum(U(corps, socle), -z)                     # rien sous la table

# ------------------------------------------------------------------ maillage
def mailler(f, x0, x1, y0, y1, zmin, zmax, nom):
    m = 3 * PAS + 0.0137
    xs = np.arange(x0 - m, x1 + m, PAS)
    ys = np.arange(y0 - m, y1 + m, PAS)
    zs = np.arange(zmin - m, zmax + m, PAS)
    vol = np.empty((len(xs), len(ys), len(zs)), dtype=np.float32)
    Yg, Zg = np.meshgrid(ys, zs, indexing='ij')
    for i, xv in enumerate(xs):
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
        fh.write(b'Coque bureau T-Pico'.ljust(80, b' '))
        fh.write(struct.pack('<I', len(f)))
        fh.write(data.tobytes())

if __name__ == '__main__':
    vb, fb = mailler(dos, X0, X1, Y0, Y1, 0, Z_COUPE, 'coque_dos.stl')
    vc, fc = mailler(face, X0, X1, Y0, Y1, Z_BORD, H, 'coque_face.stl')
    # etendue du support : on calcule les coins du corps dans le monde
    zs = [v * ST + w * CT + ZO for v, w in _cs]
    vs, fs = mailler(support, X0 - S_EP - 2, X1 + S_EP + 2, Y_AV - 2, Y_AR + 2, 0, max(zs), 'support.stl')
    for nom, v, f in (('dos', vb, fb), ('face', vc, fc), ('support', vs, fs)):
        print(nom, 'de', v.min(0).round(1), 'a', v.max(0).round(1), '->', (v.max(0) - v.min(0)).round(1), 'mm,', len(f), 'triangles')
