# OpenDeck slim case: 3-part enclosure with a magnetic board cover

A slim, screw-light case for the Waveshare **ESP32-S3-Touch-LCD-7B** (7", 1024×600), made to sit under a TV. It replaces the original OpenDeck enclosure (mateomodar/Open-Deck): no heat inserts, no bezel, no tall rear legs.

Outline 196.56 × 114.36 mm, 8.9 mm thick at the edges, 22.4 mm deep at the board cover.

## Parts

| File | What it is | Print size | Printer |
|---|---|---|---|
| `opendeck-slim-1-front-frame` | Front frame. The glass drops in from the front (0.2 mm gap per side, 7.5 mm corners) and rests on a 2.5 mm ledge, 0.3 mm below the rim. | 196.6 × 114.4 × 7.3 | U1 |
| `opendeck-slim-2-back-ring` | 1.6 mm back ring. Screws into the frame and presses the edges of the LCD's metal plate. Windows for the board, the 4 steel brackets and the touch flex. | 196.6 × 114.4 × 1.6 | U1 |
| `opendeck-slim-3-board-cover-magnets` | Board cover. Held by 4 magnets that sit on the steel brackets of the metal plate, so it pulls off by hand. Covers every window in the ring; only the USB-C and microSD slots stay open. 15 vents, 14.5 mm long, near the top edge. | 147.4 × 105.9 × 13.5 | A1 mini or U1 |
| `opendeck-slim-4-slot-base` | Low base with a 15° slot for the bottom edge of the case. | 98.6 × 192 × 12 | U1 |

Each part has a `.3mf` (print orientation) and a `.step`. `opendeck-slim-assembly.step` is the whole case assembled around a simplified model of the display module, with the magnets in place.

The STEP files are solids converted from the mesh model: flat faces are real faces, but round edges are many small flats. `source/` has the Python scripts that generate everything (`three.py` is the model; it needs the original OpenDeck 3MF from Printables).

## Hardware

- 4 × M2.5×6 pan-head self-tapping screws (ring to frame)
- 4 × Ø6×3 mm neodymium magnets (cover)
- 0.5 mm foam tape for the edges of the metal plate, under the ring
- Glue for the magnets

## Print settings

0.4 mm nozzle, 0.2 mm layers, no supports on any part.

- **Frame:** back face on the bed, as exported. Brim.
- **Ring:** as exported. Brim; mouse ears on the corners help against warping.
- **Cover:** floor on the bed, as exported.
- **Base:** as exported, 3 walls, 15 % gyroid.
- **Elephant foot compensation:** about 0.15 mm for the frame and the ring. Their seam faces have no chamfer, so a squashed first layer shows as a lip on the seam.

## Assembly

1. Drop the display into the frame, glass first.
2. Stick foam tape on the edges of the metal plate, put the ring on and drive the 4 screws. One screw is offset, so the ring only fits one way.
3. Magnets: put a drop of glue in each pocket of the cover, start a magnet in each one, then press the cover onto the module. Each magnet seats on its bracket and the glue fixes it at that height. A piece of thin tape over each bracket keeps glue off the metal.
4. Stand the bottom edge of the case in the base's slot.

## Fit values found by test prints

- Glass gap 0.20 mm per side (0.35 was loose).
- The board sits off-centre in the glass: 1.5 mm toward the connector side, 0.4 mm toward the touch flex. The ring's windows and the whole cover follow that offset.
- Magnet pockets: Ø6.15 mm holds a Ø6 × 2.95 magnet by itself. Pockets are 3.2 mm deep.
- The steel brackets sit about flush with the back of the ring. The cover's magnet blocks start 0.5 mm above the ring, so a magnet sticks out of its pocket by about 0.5 mm.

## Status

- Frame, ring and magnetic cover: printed and fit-checked on the module; the magnets hold.
- After that print the cover's vents were shortened from 24.5 to 14.5 mm and moved toward the top edge, to clear the DECK lettering. Nothing else on the cover changed.
- Base: no fit result recorded yet. Its rear wall has a notch for the cover's hood over the touch flex.

## tests/

- `magnet-6mm-fit-test-6.00-to-6.25`: strip of 6 pockets in 0.05 mm steps; the cut corner marks the 6.00 end.
- `cover-rim-slice-8mm`: the bottom 8 mm of the cover, to check it on the ring without printing the whole part.
- `base-slice-20mm`: a 20 mm slice of the base, to check the slot fit.

## Design

`design-tag/`: colour artwork "A · TAG" (graffiti) for all 4 parts — SVG/PDF/PNG in each part's 3MF coordinates, colours per part and how to split them into colour bodies for the U1. See `design-tag/README.md`.

## painted/

The same parts split into colour bodies by that artwork, one body per colour, with the filament slot set on each body. The front frame is one colour (pink), so it has no painted file.

| File | Slot 1 | Slot 2 | Slot 3 | Slot 4 |
|---|---|---|---|---|
| `opendeck-slim-3-board-cover-magnets-TAG` | black | pink | green | white |
| `opendeck-slim-4-slot-base-TAG` | black | pink | green | yellow |
| `opendeck-slim-2-back-ring-TAG` | black | pink | cyan | yellow |

Printing in that order needs one spool swap between parts.

- Cover: colour is 1 mm deep in the floor, which is the face on the bed, so do not flip the cover. Against `design-tag/cover-art.svg` the DECK lettering and its drips are 5 mm lower, and the pink splat with the OD tag is 6.5 mm higher and 4.5 mm closer to the side edge, so the tag is not lost in the corner cut-out.
- Ring: colour goes through the whole 1.6 mm.
- Base: colour is 1 mm deep on the front lip and on the up-facing tops. The font OPEN DECK of `design-tag/base-front-art.svg` is not used: the lip carries a hand-drawn throw-up OPEN DECK in the manner of the cover's DECK (`source/lettering.py`), with strokes 1.5-1.8 mm, a 0.6 mm dark line where letters meet and a 1 mm drop shadow. The letters and the shadow are their own parts in the file (`OPEN DECK letters` on slot 2, `OPEN DECK shadow` on slot 3), so their filaments can be changed in the slicer without touching the rest.
- Splats are kept as drawn (sharp corners stay sharp); only what a 0.4 mm nozzle cannot print is changed: a spike end or neck thinner than 1 mm becomes a straight 1 mm rod that ends at the drawn tip, and a separate drop smaller than 2 mm grows to 2 mm and is nudged up to about 1 mm away from a neighbour instead of merging with it. Lettering, drips and bands are as drawn; colour features narrower than 0.5 mm there are dropped and stay black.
- The files use the Bambu/Orca multi-part layout. They had not been opened in a slicer when this was written.
- `source/paint.py` builds them from the SVGs (`artlib.py` reads the SVGs).
