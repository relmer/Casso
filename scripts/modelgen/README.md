# modelgen — parametric device models for the 3D desk scene

Generates the CAD models under `Resources/Models/` as Wavefront OBJ/MTL in
the exact dialect `ObjMeshParser` consumes (the same subset Tinkercad
exports: millimeter units, global vertex indices, fan-triangulated faces,
flat `Kd` materials — no normals, UVs, or textures).

Every model is a small Python program over `meshkit.py` (boxes, tapered
hexahedra, cylinders, spherical-sag panels), so dimensions and details are
named constants — "slot 4 mm lower" is a one-line change and a re-render,
and a Tinkercad-refined model can replace any generated one at any time
without touching the loader.

| Generator | Output | Object |
|---|---|---|
| `cad_diskii.py` | `Resources/Models/DiskII/` | Apple Disk II A2M0003 (155×220×96 mm) |
| `cad_disk2c.py` | `Resources/Models/Disk2c/` | Apple //c external Drive A2M4020 (152×216×70) |
| `cad_monitor2c.py` | `Resources/Models/Monitor2c/` | Apple Monitor //c G090H (248×280×200) |
| `cad_monitor2.py` | `Resources/Models/Monitor2/` | Apple Monitor II A2M2010 (343×348×292) |
| `cad_rq309ds.py` | `Resources/Models/CassetteRecorder/` | Panasonic RQ-309DS cassette recorder (140×260×70) |
| `gen_duodisk.py` | `Resources/Models/DuoDisk/` | Apple DuoDisk A9M0106 (386×89×222) — meshkit, not yet migrated |
| `cad_profile.py` | `Resources/Models/ProFile/` | Apple ProFile 5 MB and 10 MB (439×112×224) |
| `cad_sider.py` | `Resources/Models/Sider/` | First Class Peripherals Sider ][ 20 MB (190×120×330, provisional) |
| `cad_unidisk35.py` | `Resources/Models/UniDisk35/` | Apple UniDisk 3.5, the Apple 3.5 Drive's case in Snow White, on `cad_floppy35.py` |
| `cad_apple35.py` | `Resources/Models/Apple35Drive/` | Apple 3.5 Drive (121×210×57), on `cad_floppy35.py`; also drawn for the //c Plus's built-in drive |
| `cad_badge.py` | (module) | The rainbow Apple badge from `CassoBranding.cpp`, shared by the models |
| `cad_champ.py` | (module) | The 50-contact Centronics SCSI receptacle with bail locks, from SCSI-2 figure 7 |
| `cad_iec.py` | (module) | The IEC C14 mains inlet from its standard sheet, shared by the models with a power inlet |

**The part name is identity.** The desk scene splits a model into
sub-meshes by material name (`glass`, `lamp`, `door`, `slot_back` and the
rest in `DeskSceneModel.h`). Two finishes are matched by `Kd` value within
±0.02 per channel (`DeskSceneModel::kKdEpsilon`): the pebbled black
(`kPlatePebbledKd`) and the recessed black (`kPlateRecessKd`). A color that
drifts inside that epsilon of one of them takes that finish with no
diagnostic, so every other color has to be at least a channel clear of
both.
`DeskModelAssetTests` checks the drive models for it.

The Monitor //c's glass is a true spherical-sag mesh — the surface the
live emulator framebuffer will texture onto in the desk scene, with the
sag radius as a named parameter.

## Usage

```powershell
cd scripts/modelgen
python gen_diskii.py                                   # writes DiskII.mesh/.mtl here
python preview.py DiskII.mesh DiskII.mtl out.png 14 -60 # elev, azim
```

`preview.py` is a small software z-buffer renderer (PIL + numpy) — the
painter's algorithm cannot resolve the interpenetrating CSG-style solids
these generators emit, but a depth buffer (like the real D3D renderer's)
resolves them exactly.

After regenerating, copy the OBJ/MTL pair over the checked-in copy under
`Resources/Models/<Name>/`. Nothing else is needed: the Casso build runs
`MeshCreator` over every model there and embeds the baked result.

**The app never parses this text.** It reads `MeshCreator`'s output, which is the
same triangle list packed with shared positions and one color per material.
The Monitor II is 1.3 million lines of OBJ, and re-reading them at every launch
was most of Casso's startup, 15.6 seconds of a 17.7 second Debug start. Adding
a model means naming its directory in the `BakedMesh` list in
`Casso/Casso.vcxproj` and adding its `RCDATA` line to `Casso.rc`.

## CAD models

`cadkit.py` bridges [CadQuery](https://cadquery.readthedocs.io/) solids to the
same OBJ/MTL dialect above, one `usemtl` group per part, so a CAD-built model
drops into `Resources/Models/` unchanged. Everything the desk scene loads is CAD-built now; `gen_*` remains only for the not-yet-shipped DuoDisk.

Prefer it over hand-emitting geometry. A wall of `add_quad` calls cannot be
reviewed: nothing in the source makes *"this face covers the whole screen
opening"* visible, so shape errors only surface in a screenshot. With a kernel
an opening is a boolean cut — it cannot silently be a solid face — and a
softened edge is a fillet rather than a hand-built chamfer strip.

```powershell
python -m pip install cadquery
python cad_monitor2.py                                     # writes Monitor2.mesh/.mtl here
python preview.py Monitor2.mesh Monitor2.mtl out.png 8 -90  # LOOK at it (elev, azim)
```

**Render the preview before wiring a model into the app.** Two of the desk
scene's model regressions — a case front that hid the entire screen, and a
tube curled tight enough that the raster read as a disc — were visible in a
one-second preview and reached the user instead.

Proportions are worth measuring off a reference photograph as fractions of the
overall case, rather than picked to feel right; `cad_monitor2.py` records the
ones it was built from.

## Sider ][

The First Class Peripherals Sider ][ (November 1985, a 20 MB drive) is the
model; the 10 MB Sider of December 1984 had a different case. The owner
has not yet chosen between the two cases (spec 054, T039).

Dimensions in `cad_sider.py` are provisional: 190 mm wide, 120 mm high and
330 mm deep. They are sized from the full-height 5.25-inch drive inside
(146 x 82.5 x 203 mm) with a power supply behind it, not measured.
The front panel's layout (a dark bezel with the lettering, a lamp at the
right and a vent row below) is a placeholder too.

Sources checked:

- Sider User's Manual, the specifications page: not read. The scan,
  `Sider User's Manual.pdf` under
  https://www.apple.asimov.net/documentation/hardware/storage/disks/, is a
  large download.
- First Class Peripherals on Wikipedia
  (https://en.wikipedia.org/wiki/First_Class_Peripherals): dates and drive
  sizes, no dimensions.
- Creative Computing, August 1985, page 36
  (https://www.atarimagazines.com/creative/v11n8/36_The_Sider_10Mb_of_mass_s.php):
  a review of the 10 MB Sider, no case details.
- Sider D2 user guide on archive.org
  (stx_First_Class_Peripherals_Sider_D2_User_Guide): the text was not
  reachable.

No photograph of a Sider ][ with a known scale was found. Before the model
is final, read the manual's specifications page, find front and back
photographs, and record their links here.
