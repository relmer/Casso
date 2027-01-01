# Contract: desk models

Model space is millimeters, X right, Y back, Z up, front face at y = 0, as
for the existing models. Each model has a generator in `scripts/modelgen/`,
output under `Resources/Models/<Name>/`, a README listing its sources, and a
preview render checked before the model is wired into the app.

## Sources and their order

Photographs and Apple's service and owner's manuals come first. The design
patent's drawings are used only for a view that is missing from the
photographs, and never for a dimension that is in a photograph or a manual.

- **POG**: Apple /// Plus Owner's Guide, appendix D and chapter 2
- **MON**: Monitor III Owner's Manual
- **PFS**: "Apple III ProFile Hard Drive Specifications"
- **TCD**: photographs of a real Apple /// with a ProFile, Trinity College
  Dublin computer science collection, catalog entry TCD-SCSS-T.20251212.001
  (`fig01` to `fig15b`, saved in `%USERPROFILE%\Downloads\Casso\apple3\photos\tcd`,
  never in the repo). `fig06` is a square-on view of the whole rear;
  `fig07` and `fig08` are close-ups of the connector strip; `fig03` is the
  front; `fig13a` is the base.
- **WMC**: Wikimedia Commons photographs, saved in
  `%USERPROFILE%\Downloads\Casso\apple3\photos\commons`: "Apple III+ back.jpg"
  (a square-on studio view of the rear, the best single source for the back
  panel), "Apple III+.jpg" and "Apple Museum (Prague) Apple III (1980).jpg"
  (both with a Monitor /// on top)
- **PAT**: design patent Des. 268,584 (`Apple 3 Design Patent Case.pdf`)
- **MPAT**: the Monitor ///'s design patent, Des. 273,191 (front, top, right
  side, rear and bottom views)

- **SIDE**: `side\a3-side-right-rr3483512.jpg`, a studio photograph of the
  right side from an auction listing. It is nearly square-on, with the camera
  slightly above the top. It is the source of the body's profile.

**Scale of the photographs**: `fig06` has the ProFile resting on the
Apple ///. Apple's figures for the ProFile are 438.9 mm wide and 111.5 mm
high (PFS). Its width and the Apple ///'s 444.5 mm width (POG) produce the
same scale to within 0.5 percent, and the ProFile's height in the photograph
matches that scale, so one scale applies to the whole rear view.

Values marked **measured** are from a photograph, scaled by a documented
dimension. The scale and the image are in the model's README. SC-010's 1 mm
tolerance applies to documented dimensions; a measured dimension has the
tolerance its source supports, about 1 to 3 mm.

## Apple /// body (`Apple3`, `cad_apple3.py`)

| Dimension | Value | Source |
|---|---|---|
| Width | 444.5 mm (17.5 in) | POG appendix D |
| Depth of the whole machine, keyboard included | 462.3 mm (18.2 in) | POG appendix D |
| Height, desk to the top | 141.8 mm, measured | SIDE, 0.265 mm per pixel |
| Apple's stated height | 121.9 mm (4.8 in) | POG appendix D |
| Finned section, height | 32 to 141.8 mm above the desk, measured | WMC "Apple III+ back.jpg", 0.276 mm per pixel |
| Feet | 3 mm, by eye | TCD `fig06`, `fig13a` |
| Construction | cast aluminum base, molded plastic cover | POG appendix D |
| Depth of the upper body, front face to the back of the fins | 282.2 mm, measured; the fins start at 238.5 mm | SIDE |
| Front face | from 44.8 mm above the desk to the top, leaning back 25 to 30 degrees (about 45 to 55 mm), measured. **The model has 10 degrees (17.2 mm)** | SIDE; PAT Fig. 4 |
| Top, front edge | 5 to 9 mm higher than the rest of the top, sloping down over about 40 mm, measured. **The model's top is flat** | SIDE; PAT Fig. 4 |
| Cover's lower edge | slopes from the face down to 27.8 mm at 79.5 mm back, then level, measured | SIDE |
| Keyboard section | 180 mm in front of the face, the rest of the documented depth; slope by eye | SIDE; TCD `fig02` |
| Logo plates | 34.5 to 86 mm and 90.6 to 112 mm from the left, measured | photograph of the body beside a Disk ///, 0.32 mm per pixel |
| Built-in drive | slot 137.8 mm wide, centered 313 mm from the left, measured; latch, recess and lamp as on the Disk /// | the same photograph |
| Text interlace switch (Plus) | left side, about halfway back, just above the bottom of the cover | POG p. 16 |

**The stated height and the photographs differ.** Apple's 4.8 inches is not
the height of the body. The side and rear photographs, each scaled by a
documented dimension, put the top 142 to 151 mm above the desk. The 4.8
inches may be measured at another point of the case. The model uses the side
photograph.

**The model's front face is too upright.** The earlier reading of the side
photograph was wrong, and the patent's side view has the same slope as the
photograph. A correction moves `FACE_TOP_Y` in `cad_apple3.py`, the top's
profile, the drive's place on the face, `DeskSceneLayout::kApple3FaceTopYMm`,
the latch's pivot and the drive's click box. The ProFile and the monitor move
back with the top edge. The owner deferred it on 2026-12-31.

The keyboard section is modeled, with every key and its legend.

## Back panel

The rear is a dark finned casting above a light connector strip. Labels on
the strip, left to right from the rear: FLOPPY DISKS, PORT A, PORT B,
OUTPUT (COLOR VIDEO, B/W VIDEO, AUDIO), PORT C RS-232-C; then, on a
separate plate at the right, the power inlet and a POWER rocker switch
marked O and I (TCD `fig07`, `fig08`; POG Figure 2-1).

Horizontal positions are of each item's center, from the left edge of the
case as seen from the rear. They are measured from WMC "Apple III+
back.jpg": the plates and openings at 0.276 mm per pixel, and the connectors
from close-ups at 0.083 mm per pixel.

| Item | Form | Center from left | Source of the form |
|---|---|---|---|
| Floppy disks | 26-pin shrouded header (a D connector on the Plus) | 66.8 mm | TCD `fig07`; POG chapter 2 |
| Port A | 9-pin D, female | 107.9 mm | TCD `fig07`; SPEC |
| Port B | 9-pin D, female | 141.0 mm | TCD `fig07`; SPEC |
| Color video | 15-pin D, female | 178.0 mm | TCD `fig07`; SPEC |
| B/W video | RCA jack | 207.0 mm | TCD `fig07`; SPEC |
| Audio | miniature phone jack | 220.3 mm | TCD `fig07`; SPEC |
| Port C, RS-232-C | 25-pin D, female | 251.6 mm | TCD `fig08`; SPEC |
| Power inlet | 3-pin IEC, two screws | 341.6 mm | TCD `fig08` |
| Slot openings 1 to 4 | four tall openings in the finned section, between ribs | 172.5 to 269 mm, from 42.8 to 125.6 mm above the desk | TCD `fig06`, `fig07` |
| Connector plate | light, with printed labels | 34.5 to 285.7 mm | TCD `fig06` |
| Power plate, with the rocker switch at its right | light, separate | 316 to 407 mm | TCD `fig06` |

The fins are vertical ribs across the whole rear at a pitch of 12.7 mm,
measured. A few have light tabs at the top.

The ProFile interface card's connector is a separate model,
`Apple3ProFileCard` (`cad_apple3_profile_card.py`), drawn in the opening of
each slot with the card. Slot 4 is the leftmost opening from the rear, by the
ProFile Owner's Manual. The connector is a DB-25 socket on its side in a gold
flange, from a photograph of an Apple /// sold with a ProFile. Its center is
180.7 mm from the left and 96.3 mm above the desk.

## Apple Monitor /// (`Monitor3`, `cad_monitor3.py`)

| Dimension | Value | Source |
|---|---|---|
| Width | 436.6 mm (17 3/16 in) | MON p. 6 |
| Height | 269.9 mm (10 5/8 in) | MON p. 6 |
| Depth | 317.5 mm (12 1/2 in) | MON p. 6 |
| Display zone | 214.3 by 160.3 mm (8 7/16 by 6 5/16 in) | MON p. 6 |
| Tube | 12 in (30.5 cm) diagonal; 78 degrees horizontal, 61 vertical, 90 diagonal deflection | MON p. 6 |
| Glare filter | a microporous filter in front of the tube | MON p. 4 |
| Front | power switch and contrast knob, right of the tube | MON p. 3 |
| Back | hand grip, brightness, vertical hold, vertical size, RCA video input, power cord | MON p. 3 |
| Front face | leans back 4 degrees, measured | photographs listed in the README |
| Feet | four, each 16 by 17 mm and 11 mm high, 12 mm in from each side and 54 and 170 mm behind the front | as modeled, from MPAT's bottom view |
| Case form | a front face tilted back, the tube and a control panel to its right behind one bezel, four feet, and a tapered tube housing at the rear | MPAT Fig. 2 to Fig. 6; WMC photographs |

Phosphor: green (A3M0039). The catalog entry is `AppleMonitorIII`, default
color mode green. The monitor weighs 16.5 pounds and rests directly on the
Apple /// (MON p. 4, p. 6). Its width is 7.9 mm less than the body's.

The monitor in the TCD photographs is a Monitor II, so they are not a
source for this model.

## Disk /// (`Disk3`, `cad_disk3.py`)

The Disk /// (A3M0004) is the external drive, a separate unit on a cable.
Up to three daisy-chain from the FLOPPY DISKS connector as `.D2` to `.D4`.
The drive built into the chassis is the same mechanism and is part of the
body model, not this one.

| Dimension | Value | Source |
|---|---|---|
| Width | 159.9 mm, measured: 1.163 times the slot's 137.8 mm | square-on front photograph |
| Height, feet included | 98.9 mm, measured | the same photograph |
| Depth | 229 mm, measured | square-on photograph of the bottom |
| Slot, latch, lamp and label positions | measured, in the model's README | the front photograph, 0.148 mm per pixel |

No Apple document with the Disk ///'s dimensions has been found. The Computer
History Museum's catalog entry, 6 1/4 by 4 by 8 1/2 in, is a cross-check.

## ProFile

From 048. Apple's figures are 438.9 mm wide, 111.5 mm high and 223.8 mm
deep (PFS), against the generator's 439 by 110 by 226 for the 5 MB; the
generator is checked against PFS when 048 arrives. The ProFile's rear, with
its 25-pin connector, power inlet and switch, is in TCD `fig06`.

## Fit rules (unit-tested on the measured metrics)

- The ProFile is centered on the body in X, and its front is at the top edge
  of the body's sloped face (owner, 2026-12-26). TCD `fig06` has the backs
  flush instead.
- The monitor's front is in line with the ProFile's, or at the top edge of
  the body's face with no ProFile.
- The monitor's feet are inside the top of whatever it rests on. The
  monitor is deeper than the ProFile and the modeled body, so its case may
  overhang the item below.
- Each item's bottom is at the top surface height of the item below. No gap
  and no intersection.
- Side-row devices do not overlap the stack's bounding box.

## Color identity

Sub-meshes are split by material color, per `scripts/modelgen/README.md`.
The body uses the existing drive lamp, door and latch colors for its
built-in drive so the existing interaction code applies. New colors, each
at least one channel step clear of the palette: the dark casting of the
rear fins, the light connector plates, the connector shells, and the badge.

## Interactions

| Target | Behavior |
|---|---|
| Built-in drive door, external Disk /// door | the Disk II model's open, close, drop and eject |
| Drive lamps | lit while that drive is selected with the motor on |
| Monitor power lamp | as on the other monitors |
| ProFile | from 048 |
