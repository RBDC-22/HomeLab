# Deux coques "monobloc" pour le compagnon T-Pico 2350 (72,5 x 37 x 12 mm, sans batterie),
# dans l'esprit du boitier de la station S3 : cube tres arrondi, parois de 2,4, 4 vis de portable M2
# aux coins, levre de 2,4 qui s'emboite. Le support est integre : pas de berceau a part.
#   A "galet incline"  : bloc couche dont le dessus est incline a 28 degres ; la carte entre par le dessus,
#                        un cadre visse ferme l'ecran. Bas et discret.             -> A_corps.stl + A_cadre.stl
#   B "petite borne"   : bloc debout, legerement penche en arriere (15 degres) ; la carte entre par
#                        l'arriere, une plaque vissee ferme le dos. Plus haut, lisible de loin.  -> B_corps.stl + B_dos.stl
# python3 coques_s3.py            (PAS=0.5 python3 coques_s3.py pour un essai rapide ; A ou B seul : python3 coques_s3.py A)
import os, sys, struct
import numpy as np
from skimage.measure import marching_cubes

PAS = float(os.environ.get('PAS', '0.25'))
# --- module mesure
CARTE_L, CARTE_W, PCB, MOD_H = 72.5, 37.0, 1.6, 12.0
ECRAN_L, ECRAN_W, ECRAN_DX, ECRAN_DY = 58.0, 29.0, 0.0, 0.0     # fenetre : a verifier sur la dalle
JEU_C   = 0.6
FENTE_COTE = 20.0       # longueur des fentes des grands cotes, a chaque bout (a ajuster sur la carte)
# --- style station S3
E       = 3.2           # parois (la levre loge dans l'epaisseur : 1,6 de levre + 0,3 de jeu + 1,3 de peau)
RV      = 10.4          # aretes verticales
RZ      = 4.0           # aretes haut / bas
LEVRE_H, LEVRE_E, JEU = 3.0, 1.6, 0.30
PEAU = E - LEVRE_E - JEU
VIS_AVANT, VIS_PASSAGE, VIS_TETE, VIS_SOUS_TETE, VIS_PROF = 1.7, 2.4, 4.8, 1.4, 8.0
COL_R, COL_D = 2.5, 3.0
BOUT    = 6.0           # place aux deux bouts de la carte pour les colonnes (USB-C et HDMI sortent par des fentes)
DESSOUS = 1.0           # espace sous la carte
CALE    = 4.0           # largeur des cales d'angle sous la carte
# chambre (repere de la coque : u le long de la carte, v en travers, w normale a l'ecran)
CH_L = CARTE_L + 2 * JEU_C + 2 * BOUT
CH_W = CARTE_W + 2 * JEU_C
CH_R = RV - E
CARTE_U0 = BOUT + JEU_C                 # la carte va de CARTE_U0 a CARTE_U0 + CARTE_L
CARTE_V0 = JEU_C
U0, U1 = -E, CH_L + E
V0, V1 = -E, CH_W + E
FEN_U = CARTE_U0 + CARTE_L / 2 + ECRAN_DX
FEN_V = CARTE_V0 + CARTE_W / 2 + ECRAN_DY
# fentes laterales (hauteur au-dessus du fond de chambre : la carte repose sur DESSOUS)
Z_PCB   = DESSOUS                       # dessous du circuit, au-dessus du fond
FENTE_Z0, FENTE_Z1 = Z_PCB - 0.5, Z_PCB + PCB + 6.5       # USB-C, HDMI, boutons, QWIIC : tout tient dans 8 mm
# --- A : galet incline
A_INCL  = 28.0
A_H_PLAF = 3.0                          # cadre au-dessus de la dalle
# --- B : borne
B_INCL  = 15.0
B_MARGE_V = 13.0                        # matiere au-dessus et au-dessous de la chambre (allure de borne)
B_PROF  = 30.0                          # profondeur totale du bloc
B_DOS   = 3.0                           # plaque arriere

# ------------------------------------------------------------------ primitives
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

def cyl(x, y, z, cx, cy, r, z0, z1):
    return np.maximum(np.hypot(x - cx, y - cy) - r, np.maximum(z0 - z, z - z1))

U_ = np.minimum
I_ = np.maximum
def D_(a, b): return np.maximum(a, -b)

COLONNES = [(COL_D, COL_D), (CH_L - COL_D, COL_D), (COL_D, CH_W - COL_D), (CH_L - COL_D, CH_W - COL_D)]

# Chambre + accessoires communs, dans le repere (u, v, w) ou w = 0 est le fond de la chambre
def chambre(u, v, w, haut):
    return boite(u, v, w, 0, CH_L, 0, CH_W, 0, haut, CH_R)

def cales(u, v, w):
    s = None
    for (a, b) in [(CARTE_U0, CARTE_V0), (CARTE_U0 + CARTE_L - CALE, CARTE_V0), (CARTE_U0, CARTE_V0 + CARTE_W - CALE), (CARTE_U0 + CARTE_L - CALE, CARTE_V0 + CARTE_W - CALE)]:
        c = boite(u, v, w, a - 1, a + CALE, b - 1, b + CALE, -1, DESSOUS)
        s = c if s is None else U_(s, c)
    return s

def colonnes(u, v, w, w1):
    s = None
    for (cu, cv) in COLONNES:
        c = D_(cyl(u, v, w, cu, cv, COL_R, -1, w1), cyl(u, v, w, cu, cv, VIS_AVANT / 2, w1 - VIS_PROF, w1 + 1))
        s = c if s is None else U_(s, c)
    return s

def fentes(u, v, w, z0, z1):
    # bouts : USB-C d'un cote, HDMI de l'autre, larges (position exacte inconnue) ; cotes : boutons et QWIIC
    s = boite(u, v, w, -E - 1, CARTE_U0 + 1, CARTE_V0 + 5, CARTE_V0 + CARTE_W - 5, z0, z1, 1.5)
    s = U_(s, boite(u, v, w, CARTE_U0 + CARTE_L - 1, CH_L + E + 1, CARTE_V0 + 5, CARTE_V0 + CARTE_W - 5, z0, z1, 1.5))
    # grands cotes : une fente de FENTE_COTE mm a chaque bout (boutons Reset / Boot, QWIIC) ; le milieu reste plein
    for ua, ub in ((CARTE_U0 + 2, CARTE_U0 + 2 + FENTE_COTE), (CARTE_U0 + CARTE_L - 2 - FENTE_COTE, CARTE_U0 + CARTE_L - 2)):
        s = U_(s, boite(u, v, w, ua, ub, -E - 1, CARTE_V0 + 1, z0, z1, 1.5))
        s = U_(s, boite(u, v, w, ua, ub, CARTE_V0 + CARTE_W - 1, CH_W + E + 1, z0, z1, 1.5))
    return s

def logement_levre(d, w, w_bas):          # creux dans l'epaisseur du mur, du cote interieur, a partir de w_bas
    return I_(-(d + PEAU), w_bas - w)

def levre(d, w, w_bas, w_haut):           # la levre elle-meme, sur le couvercle
    return I_(I_(-(d + E), d + PEAU + JEU), I_(w_bas - w, w - w_haut))

def trous_couvercle(u, v, w, w_dessous, w_dessus):
    # passage de vis + lamage pour la tete, dans une plaque de w_dessous a w_dessus
    s = None
    for (cu, cv) in COLONNES:
        c = U_(cyl(u, v, w, cu, cv, VIS_PASSAGE / 2, w_dessous - 1, w_dessus + 1),
               cyl(u, v, w, cu, cv, VIS_TETE / 2, w_dessous + VIS_SOUS_TETE, w_dessus + 1))
        s = c if s is None else U_(s, c)
    return s

def fenetre(u, v, w, w0, w1, cham_haut=True):
    f = boite(u, v, w, FEN_U - ECRAN_L / 2, FEN_U + ECRAN_L / 2, FEN_V - ECRAN_W / 2, FEN_V + ECRAN_W / 2, w0, w1, 2.5)
    d = rrect2d(u, v, FEN_U - ECRAN_L / 2, FEN_U + ECRAN_L / 2, FEN_V - ECRAN_W / 2, FEN_V + ECRAN_W / 2, 2.5)
    cham = (d - (w - w1 + 1.5)) if cham_haut else (d - (w0 + 1.5 - w))     # chanfrein de 1,5 cote exterieur
    return U_(f, I_(cham, (w1 - 1.6 - w) if cham_haut else (w - w0 - 1.6)))

# ------------------------------------------------------------------ A : galet incline
# repere : u = x ; (v, w) tournes de A_INCL autour de u. Fond de chambre a w = 0 (en dessous : plein jusqu'a la table).
A_T = np.radians(A_INCL); A_CT, A_ST = np.cos(A_T), np.sin(A_T)
A_HC = DESSOUS + MOD_H + 0.4            # hauteur de chambre : dessus de la dalle + 0,4
A_ZC = A_HC                              # plan de coupe corps / cadre
A_HT = A_ZC + A_H_PLAF                   # dessus du cadre
A_W_BAS = -60.0                          # le corps descend jusqu'a la table (coupe par z = 0)
# position dans le monde : l'arete basse (v = V0, w = E_sous) touche la table ; on choisit l'epaisseur sous la chambre au point le plus bas
A_SOUS = 4.0
A_ZO = -((V0) * A_ST + (-A_SOUS) * A_CT)         # z du point (V0, -A_SOUS) = 0
A_YO = 8.0

def A_vers(y, z):
    v = (y - A_YO) * A_CT + (z - A_ZO) * A_ST
    w = -(y - A_YO) * A_ST + (z - A_ZO) * A_CT
    return v, w

def A_corps(x, y, z):
    v, w = A_vers(y, z); u = x
    s = galet(u, v, w, U0, U1, V0, V1, A_W_BAS, A_HT, RV, RZ)
    s = I_(s, w - A_ZC)                                              # on garde le dessous du plan de coupe
    s = I_(s, -z)                                                     # rien sous la table
    s = D_(s, chambre(u, v, w, A_HC + 2))
    s = D_(s, logement_levre(rrect2d(u, v, U0, U1, V0, V1, RV), w, A_ZC - LEVRE_H))
    s = U_(s, I_(cales(u, v, w), galet(u, v, w, U0, U1, V0, V1, A_W_BAS, A_HT, RV, RZ)))
    s = U_(s, colonnes(u, v, w, A_ZC - LEVRE_H))
    s = D_(s, fentes(u, v, w, Z_PCB - 0.5, Z_PCB + PCB + 6.5))
    # deux gorges decoratives sur le nez (comme les gorges autour de la prise de lumiere de la station)
    for wc in (-1.0, 2.2):
        s = D_(s, boite(u, v, w, U0 + 14, U1 - 14, V0 - 2, V0 + 0.7, wc - 0.6, wc + 0.6))
    return s                                                          # plein sous la chambre : remplissage 10 % au slicer

def A_cadre(x, y, z):
    v, w = A_vers(y, z); u = x
    s = I_(galet(u, v, w, U0, U1, V0, V1, A_W_BAS, A_HT, RV, RZ), A_ZC - w)
    s = U_(s, levre(rrect2d(u, v, U0, U1, V0, V1, RV), w, A_ZC - LEVRE_H + JEU, A_ZC + 0.5))
    s = D_(s, fenetre(u, v, w, A_ZC - 2, A_HT))
    s = D_(s, trous_couvercle(u, v, w, A_ZC, A_HT))
    return s

# ------------------------------------------------------------------ B : petite borne
# repere : u = x ; v vers le haut de l'ecran ; w vers le spectateur. Fond de chambre (contre la paroi avant) a w = 0 :
# la chambre va de w = -A_HC (cote dos) a w = 0 ; la paroi avant de 0 a E ; la fenetre dans cette paroi.
B_T = np.radians(B_INCL); B_CT, B_ST = np.cos(B_T), np.sin(B_T)
B_HC = DESSOUS + MOD_H + 0.4
B_W_AV = E                               # face avant
B_W_AR = B_W_AV - B_PROF                 # face arriere
B_ZC = B_W_AR + B_DOS                    # plan de coupe corps / plaque de dos
B_V0, B_V1 = V0 - B_MARGE_V, V1 + B_MARGE_V
B_COUPE = 6.0                            # on tronque le bas de 6 mm : l'assise fait 6 / tan(15) = 22 mm de profondeur
B_ZO = -B_V0 * B_CT + B_W_AV * B_ST - B_COUPE
B_YO = 0.0
# dans la borne, l'ecran est contre la paroi avant : dalle de m = 0,4, circuit au fond, connecteurs vers l'avant
B_M_DALLE = 0.4
B_M_PCB = B_M_DALLE + MOD_H              # dessous du circuit

def B_vers(y, z):
    # monde : y = -w*cos - v*sin*0 ... la borne est penchee de B_INCL vers l'arriere : l'axe v penche vers -y (arriere = +y)
    # v = axe vertical penche, w = axe horizontal (vers le spectateur = -y)
    v = (z - B_ZO) * B_CT - (y - B_YO) * B_ST
    w = -((y - B_YO) * B_CT + (z - B_ZO) * B_ST)
    return v, w

def B_bloc(u, v, w):
    # chambre retournee : on utilise -w pour reutiliser chambre()/colonnes() avec un fond a 0 et une hauteur positive
    return galet(u, v, w, U0, U1, B_V0, B_V1, B_W_AR, B_W_AV, RV, RZ)

def B_corps(x, y, z):
    v, w = B_vers(y, z); u = x
    m = -w                                                           # profondeur mesuree depuis la paroi avant interieure
    s = B_bloc(u, v, w)
    s = I_(s, -z)
    s = I_(s, B_ZC - w)                                              # on garde l'avant du plan de coupe
    s = D_(s, chambre(u, v, m, B_PROF))                               # chambre jusqu'au dos
    s = D_(s, logement_levre(rrect2d(u, v, U0, U1, B_V0, B_V1, RV), m, -B_ZC - LEVRE_H))
    s = U_(s, colonnes(u, v, m, -B_ZC - LEVRE_H))
    s = D_(s, fentes(u, v, m, B_M_PCB - PCB - 6.5, B_M_PCB + 0.5))
    s = D_(s, fenetre(u, v, m, -E - 1, 0.6, cham_haut=False))        # fenetre a travers la paroi avant
    # gorges decoratives en facade : deux au-dessus de l'ecran, deux en dessous
    for vc in (B_V1 - 5.5, B_V1 - 8.5, B_V0 + 8.5, B_V0 + 11.5):
        s = D_(s, boite(u, v, m, U0 + 12, U1 - 12, vc - 0.6, vc + 0.6, -E - 2, -E + 0.7))
    return s

def B_dos(x, y, z):
    v, w = B_vers(y, z); u = x
    m = -w
    s = I_(B_bloc(u, v, w), w - B_ZC)
    s = U_(s, levre(rrect2d(u, v, U0, U1, B_V0, B_V1, RV), m, -B_ZC - LEVRE_H + JEU, -B_ZC + 0.5))
    # 4 plots qui pressent les coins du circuit contre la paroi avant (la dalle affleure la fenetre)
    for (a, b) in [(CARTE_U0, CARTE_V0), (CARTE_U0 + CARTE_L - CALE, CARTE_V0), (CARTE_U0, CARTE_V0 + CARTE_W - CALE), (CARTE_U0 + CARTE_L - CALE, CARTE_V0 + CARTE_W - CALE)]:
        s = U_(s, boite(u, v, m, a, a + CALE, b, b + CALE, B_M_PCB + 0.3, -B_ZC + 1))
    s = D_(s, trous_couvercle(u, v, m, -B_ZC, -B_W_AR))
    return s

# ------------------------------------------------------------------ maillage
def mailler(f, x0, x1, y0, y1, z0, z1, nom):
    m = 3 * PAS + 0.0137
    xs, ys, zs = (np.arange(a - m, b + m, PAS) for a, b in ((x0, x1), (y0, y1), (z0, z1)))
    vol = np.empty((len(xs), len(ys), len(zs)), dtype=np.float32)
    Yg, Zg = np.meshgrid(ys, zs, indexing='ij')
    for i, xv in enumerate(xs):
        vol[i] = f(np.full_like(Yg, xv), Yg, Zg)
    vol[0], vol[-1] = 1, 1; vol[:, 0], vol[:, -1] = 1, 1; vol[:, :, 0], vol[:, :, -1] = 1, 1
    verts, faces, _, _ = marching_cubes(vol, 0.0, spacing=(PAS, PAS, PAS), allow_degenerate=False)
    verts += np.array([xs[0], ys[0], zs[0]])
    t = verts[faces]
    n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]); n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
    data = np.zeros(len(faces), dtype=[('n', '<f4', 3), ('v', '<f4', (3, 3)), ('a', '<u2')]); data['n'] = n; data['v'] = t
    with open(nom, 'wb') as fh:
        fh.write(b'Coque compagnon T-Pico'.ljust(80, b' ')); fh.write(struct.pack('<I', len(faces))); fh.write(data.tobytes())
    print(nom, 'de', verts.min(0).round(1), 'a', verts.max(0).round(1), '->', (verts.max(0) - verts.min(0)).round(1), 'mm,', len(faces), 'triangles')
    return verts, faces

def etendue_A():
    cs = [(v, w) for v in (V0, V1) for w in (-A_SOUS, A_HT)]
    ys = [v * A_CT - w * A_ST + A_YO for v, w in cs]; zs = [v * A_ST + w * A_CT + A_ZO for v, w in cs]
    return min(ys) - 2, max(ys) + 2, 0, max(zs) + 1

def etendue_B():
    cs = [(v, w) for v in (B_V0, B_V1) for w in (B_W_AR, B_W_AV)]
    ys = [-w * B_CT - v * B_ST + B_YO for v, w in cs]; zs = [v * B_CT - w * B_ST + B_ZO for v, w in cs]
    return min(ys) - 2, max(ys) + 2, 0, max(zs) + 1

if __name__ == '__main__':
    quoi = sys.argv[1] if len(sys.argv) > 1 else 'AB'
    if 'A' in quoi:
        y0, y1, z0, z1 = etendue_A()
        mailler(A_corps, U0, U1, y0, y1, z0, z1, 'A_corps.stl')
        mailler(A_cadre, U0, U1, y0, y1, z0, z1, 'A_cadre.stl')
    if 'B' in quoi:
        y0, y1, z0, z1 = etendue_B()
        mailler(B_corps, U0, U1, y0, y1, z0, z1, 'B_corps.stl')
        mailler(B_dos, U0, U1, y0, y1, z0, z1, 'B_dos.stl')
