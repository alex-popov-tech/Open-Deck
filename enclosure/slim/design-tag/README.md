# OpenDeck slim — design "A · TAG" (graffiti)

Colour artwork for the 4 parts of the slim case. The 3MF geometry does not change; the job is to split each part into colour bodies (or paint it) by these SVGs.
3D preview: https://claude.ai/artifact/NKS1GyPyG8XZ5tS8pjbv2m

## Orientation (important)

The case stands in the base **with the touch flex / cover hood at the bottom**. The hood drops into the notch in the base's rear wall. So the "top" of the artwork is the edge away from the hood.

## Files

All SVGs are in mm (1 unit = 1 mm). Text is already converted to paths, so no fonts are needed. Each SVG is drawn in **its own part's 3MF coordinates**, as exported: SVG (x, y) = 3MF (x, −y). The exception is base-front, see below. `*.png` are previews.

| SVG | Part (3MF) | Which faces | Depth |
|---|---|---|---|
| `cover-art.svg` | `opendeck-slim-3-board-cover-magnets` | floor, z = 0 (face on the bed) | ~1 mm (5 layers) |
| `ring-art.svg` | `opendeck-slim-2-back-ring` | whole ring | through all 1.6 mm, so the colour shows on the edges too |
| `base-front-art.svg` | `opendeck-slim-4-slot-base` | front lip, the sloped face at x −50 … −40 | ~1 mm into the slope |
| `base-top-art.svg` | `opendeck-slim-4-slot-base` | up-facing faces above z = 4 (plate + lip top) | ~1 mm |

- `cover-art.svg` is on the face that lies on the bed, so in the slicer top view it looks mirrored. That is correct: from behind the case it reads DECK.
- `base-front-art.svg` is a front view of the base: SVG x = −y (3MF), SVG y = −z (3MF). Project it along +x onto the lip.

## Colours per part (U1, max 4 heads per print)

| Part | Colours |
|---|---|
| Front frame | neon pink `#ff2e88`, the whole part |
| Back ring | black (base), pink drips `#ff2e88`, yellow `#ffd21a`, cyan `#19c6ff` splats |
| Cover | black (base), pink `#ff2e88`, neon green `#39ff6a`, white |
| Base | black (base), pink drips `#ff2e88`, green text `#39ff6a`, yellow `#ffd21a` splats |

Six filaments in total: black, pink, green, white, yellow, cyan.

## Strokes to turn into areas

Later elements are painted over earlier ones (SVG order).

- Cover `deck-outline-white`: white, stroke 1.6 under the pink fill, so ~0.8 mm of white shows outside the letters.
- Cover arrow (2 paths): white, stroke 1.4, round caps.
- Base `text-outline-black`: black, stroke 0.8 (~0.4 mm outside the letters), keeps the text readable over the pink drips.

## Printability

- Smallest dot ≈ 1.5 mm, drip necks ≈ 1.5 mm. Anything thinner can be dropped.
- Colours are flush with the surface, no relief.
- Pink and green over black need ≥ 1 mm (or a white under-layer) so the black does not show through.
- The cover's art comes from the first layers on a smooth plate, so the face comes out glossy.
