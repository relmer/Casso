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
| `cad_disk3.py` | `Resources/Models/Disk3/` | Apple Disk /// A3M0004 (160×229×99) |
| `cad_monitor3.py` | `Resources/Models/Monitor3/` | Apple Monitor /// A3M0039 (437×318×270) |
| `cad_apple3.py` | `Resources/Models/Apple3/` | Apple /// with its keyboard (445×462×142) |
| `cad_apple3_switch.py` | `Resources/Models/Apple3Switch/` | The Apple /// Plus's text interlace switch and green "plus", placed on the Apple /// |
| `cad_apple3_profile_card.py` | `Resources/Models/Apple3ProFileCard/` | The ProFile interface card's DB-25 socket and board edge, in an Apple /// slot opening |
| `cad_profile.py` | `Resources/Models/ProFile/` | Apple ProFile 5 MB and 10 MB (439×112×224) |
| `cad_sider.py` | `Resources/Models/Sider/` | First Class Peripherals Sider (86×191×406) |
| `cad_unidisk35.py` | `Resources/Models/UniDisk35/` | Apple UniDisk 3.5, the Apple 3.5 Drive's case in Snow White, on `cad_floppy35.py` |
| `cad_apple35.py` | `Resources/Models/Apple35Drive/` | Apple 3.5 Drive (121×210×57), on `cad_floppy35.py`; also drawn for the //c Plus's built-in drive |
| `cad_badge.py` | (module) | The rainbow Apple badge from `CassoBranding.cpp`, shared by the models |
| `cad_wordmark.py` | (module) | The "apple", "monitor", "///" and "plus" lettering, drawn from photographs |
| `cad_champ.py` | (module) | The 50-contact Centronics SCSI receptacle with bail locks, from SCSI-2 figure 7 |
| `cad_iec.py` | (module) | The IEC C14 mains inlet from its standard sheet, shared by the models with a power inlet |
| `cad_header.py` | (module) | The 2.54 mm shrouded IDC box header, any even position count |
| `cad_dsub.py` | (module) | The standard-density D-sub socket in shells E, A, B, C and D, from the MIL-DTL-24308 outline |

**The part name is identity.** The desk scene splits a model into
sub-meshes by material name (`glass`, `lamp`, `door`, `slot_back` and the
rest in `DeskSceneModel.h`). Two finishes are matched by `Kd` value within
±0.02 per channel (`DeskSceneModel::kKdEpsilon`): the pebbled black
(`kPlatePebbledKd`) and the recessed black (`kPlateRecessKd`). A color that
drifts inside that epsilon of one of them takes that finish with no
diagnostic, so every other color has to be at least a channel clear of
both.
`DeskModelResourceTests` checks the drive models for it.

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

## Sider

The First Class Peripherals Sider. The Sider User's Guide (First Class
Peripherals, 1985, P/N 106109-01) covers the 10 MB Sider and the 20 MB
Sider //, which share one case.

Dimensions in `cad_sider.py` are from the guide's specifications, page
109: 7.5 inches high, 3.4 inches wide and 16.0 inches deep (190.5 x 86.4
x 406.4 mm). The model takes them as the overall size, plinth included.

The look is from photographs of a 10 MB Sider, model 9710H, in an eBay
listing viewed 2026-12-06: the front, back, top, bottom, both sides and
close-ups of the badge and corners. Positions of the details are measured
on those photographs.

- Colors start from the photographs: the front cap #D9D6CC, the body
  #D0CFC9, the back plate #DEDEDA, the badge #2F5BB0 with silver
  lettering. The case colors move about halfway toward the Apple //e's
  beige, so the drive sits with the computer on the desk. Every part is
  smooth, as the other cases are.
- The badge lettering is Garamond Bold ("Sider") and Garamond Italic
  ("The"), stretched to the photograph's proportions, for the badge's
  ITC Garamond Bold Condensed. The logo is Arial Bold ("FIRST", "CLASS")
  and Arial Bold Italic ("PERIPHERALS"); the logo's outlined capitals are
  solid in the model.
- The back's sockets are two DC-37s (shell C) from `cad_dsub.py`, and the
  inlet is `cad_iec.py`'s C14. The window at the top of the back has a
  20-position box header from `cad_header.py`. Each socket has a hex post
  at each mounting hole, as on the other D sockets on the desk. The
  inlet's molding has an ear on each side, with a rivet through each. The
  sockets' plated shells, the screws and the rivets are a flat metal gray,
  not `chrome`: the desk scene draws chrome only on the cassette recorder.
- Estimated: the rocker switch (a KCD11-style mini rocker, 15 x 10 mm
  bezel, matched to the photograph), the header's wall thickness and pin
  height, the screw heads, the rivets, the plinth's height and the depth
  of the front cap.