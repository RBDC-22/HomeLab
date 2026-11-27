# Desk shell for the T-Pico 2350 companion (no battery)

Three parts, in the spirit of the T-Embed CC1101 Plus: a pebble with well-rounded corners and a thin frame around the screen.

| File | Role | Size |
| --- | --- | --- |
| `coque_dos.stl` | Flat tray, 4 corner posts that hold the board, open sides (USB-C, HDMI, buttons, QWIIC), vent slots | 79 × 44 × 16 mm |
| `coque_face.stl` | Frame + window, 4 corner skirts that snap onto the posts | 79 × 44 × 15 mm |
| `support.stl` | Desk cradle tilted at 28°; the shell sits in it and lifts out by hand | 90 × 38 × 24 mm |

## Printing (PETG, "N4Plus - PETG 0.16mm Finition" profile)

- `coque_dos.stl`: flat, bottom on the bed, no supports.
- `coque_face.stl`: **upside down** (top of the frame on the bed), no supports.
- `support.stl`: flat on its base, no supports, 10-15 % infill.

## Assembly

1. Board in the back, screen facing up; it rests on the 4 corner standoffs.
2. Front on top: the 4 corner skirts snap around the posts, by hand. Too tight or too loose: `JEU_S` in the script (0.15 by default).
3. Shell in the cradle, **Reset/Boot buttons facing up**: the cradle's low lip covers the bottom side. The USB-C and HDMI ports, at both ends, stay free; a gap in the middle of the backrest lets an angled cable through.

## Settings (top of `coque_bureau.py`)

| Setting | Default | Role |
| --- | --- | --- |
| `INCLINAISON` | 28° | Tilt: 25° for a flatter screen, 35° for a more upright view |
| `ECRAN_L`, `ECRAN_W`, `ECRAN_DX`, `ECRAN_DY` | 58 × 29, centred | Screen window: measure it on the panel |
| `JEU_S` | 0.15 | Front/back fit |
| `S_JEU` | 0.3 | Clearance of the shell in the cradle |
| `DESSOUS` | 1.0 | Space under the board (components on the underside) |

To regenerate: `python3 coque_bureau.py` (about 2 min; `PAS=0.4 python3 coque_bureau.py` for a quick test).
