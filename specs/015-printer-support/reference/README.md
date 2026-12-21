# ImageWriter II reference

Sources for `scripts/modelgen/cad_imagewriter2.py`, the 1985 Snow White
ImageWriter II (A9M0320). Photos are not committed.

## Sources

- Apple, ImageWriter II Owner's Manual, specifications page
  (https://www.manualsdir.com/manuals/547740/apple-imagewriter-ii.html?page=34).
  Establishes 431.8 x 304.8 x 127.0 mm (17.0 x 12.0 x 5.0 in), width by
  depth by height; 11.36 kg (25 lb); friction or pin feed; pin-feed hole
  centers 4.0 to 9.5 in apart.
- Apple support, ImageWriter II Technical Specifications
  (https://support.apple.com/kb/SP444). Same 17 x 12 x 5 in; lists 15 lb,
  which disagrees with the manual.
- Owner's manual, control panel pages
  (https://www.manualsdir.com/manuals/547740/apple-imagewriter-ii.html?page=14
  and page 15). Establishes the On/Off button, a green Power light, Select
  button and light, an Error light (steady: out of paper; blinking: cover
  loose), and a Print Quality button with two lights: left alone is draft,
  right alone is standard, both is near letter quality. Line Feed and Form
  Feed buttons are listed.
- Wikipedia, ImageWriter (https://en.wikipedia.org/wiki/ImageWriter), and its
  photo `Imagewriter_ii.jpg`, a front three-quarter view from above. Establishes
  the form: base box; flat front lid; smoked translucent cover over the platen;
  grooved rear deck with grooves running front to back; large platen knob at
  the right end; control strip right of the lid with buttons in a column;
  rainbow Apple and "ImageWriter II" at the left of the front face; green dot
  at the lower left of the front face. Mini-DIN-8 serial port.

- Wikimedia Commons, `Apple ImageWriter II.jpg` and
  `Apple Imagewriter II and ribbon cartridge.jpg`, front three-quarter views
  from the left. Establish the control panel: keys in a column at the body's
  top right, from the back on/off, select, print quality, line feed, form feed
  (paper load/eject); lamps at their left: error (red) and power (green) by
  on/off, select (green), two print quality lamps side by side. Also the clear
  platen window between white end caps, and the knob the same diameter as the
  caps.
- popcorn.cx, ImageWriter II
  (https://computers.popcorn.cx/apple/peripherals/printers/imagewriter-ii/),
  photos 01 (front), 02 (straight rear), and 03 (top cover off). The rear
  establishes two legs at the ends and the paper entry gap between them, the
  tractor housing with its grooved top, the power inlet on the rear of the
  right leg (as seen from the front), and the round serial socket on the left
  leg. In photo 03 are the black platen, clear paper bail with rollers, and
  carriage rails.
- Searched without a usable result: Commons category pages (404), the Service
  Source PDF on ifixit (not fetched), and the owner's manual PDF on
  vintageapple.org (not fetched). No true side view or straight top view was
  found.

## The owner's model

The exterior follows the owner's original Tinkercad model, measured from its
OBJ export. Its dimensions are round inches:

- The case: one slab 17 x 12 x 2.5 in, tilted 10 degrees so it rises toward
  the rear, its front bottom edge on the desk. A block 5 in deep and 0.5 in
  thick under its middle.
- Two legs, 2 x 2.5 in, square to the slab, 8.5 in back from the front,
  half outside the slab's sides. The rear of the slab is in the air on them.
- The platen housing: a 2.6 in cylinder 19 in long, its axis on the slab's
  top over the legs, its ends extending past the slab's sides. End caps
  over the legs, a collar inside each, the smoked cover between the collars.
- A raised frame 0.5 in high, 16 x 5 in, on the slab's top in front of the
  housing, open over the carriage well and filled by the smoked cover.
- Grooves front to back on the slab's top behind the housing, at 12.1 mm.
- Five keys at the slab's right front, 1 in wide at 12.4 mm, the lamps to
  their left.

## Not established (estimated in the model)

- Every fillet radius, the platen diameter (40 mm) and its position in the
  housing, and the knob's protrusion.
- The paper slot between the cover and the rear housing, placed where the
  renderer's sheet crosses the housing.
- The well's depth and the mechanism in it.
- The print head, its carriage, and the ribbon cartridge. The cartridge is
  modeled as a wide flat cassette on the carriage in front of the head, with
  an arm on each side guiding the ribbon past the head's nose. The ribbon is
  the four-band color ribbon: yellow, red, blue, and black from the top.
- The paper bail's arms and pivots. In the photos it is a clear bar
  with rollers; the model uses a metal rod with rubber rollers on an arm at each
  end pivoting on the platen's shaft.
- The legends' size and font. In the photo `c_Apple_ImageWriter_II.jpg`,
  each key's legend is in lower case at its right end ("on/off", "select",
  "print quality", "line feed", "form feed"), "error" and "pwr" above those
  lamps, and a second legend under form feed, likely "paper feed/eject",
  too small to read and not modeled. No marks for the print quality lamps
  are visible; "draft" and "NLQ" are a guess.
- Lamp and key heights.
- Error lamp color (modeled red) and print quality lamp color (modeled green).
- The rear: positions of the serial port and power cord, and whether the
  power cord is fixed or detachable.
- The feet.
- The cover's tint: nearly clear in the photos with a light smoke.
