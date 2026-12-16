# Buddhabrot renders: settings and verification

Every render has `NAME_counts.tif` (raw 32-bit visit counts; three channels,
quick/middle/slow, for the banded renders) and looks coloured from it. Any look
can be made again, bit for bit, with `buddhabrot -l NAME_counts.tif ...`, and
no GPU time is needed.

The full files are archived on Zenodo, in two records: the buddhabrots,
[10.5281/zenodo.25174616](https://doi.org/10.5281/zenodo.25174616), and the
anti-buddhabrots, [10.5281/zenodo.25177966](https://doi.org/10.5281/zenodo.25177966).
A 1000 px png preview of every look is in this folder, under the same name as
its tiff; this file is kept identical to `0_RENDER_SETTINGS.md` in both records.

## File names

`FRACTAL_WIDTH_LOOK.tif`, and `FRACTAL_anti_WIDTH_LOOK.tif` for an
anti-buddhabrot, with the width in pixels zero-padded to five digits:
`mandelbrot_05000_heat.tif`, `mandelbrot_48973_heat.tif`,
`mandelbrot_anti_48973_heat.tif`, `julia_spiral_45000_bands_rgb.tif`. A sort
by name groups the files by fractal, then size (the anti last), and these are
the names the renderer writes itself with `-s FRACTAL_WIDTH`. `_counts` is the
raw data and the rest are looks; `_4897px` and `_5000px` are the small copies
of a full-size look that `-r` makes. In the Zenodo records the support files
start with `0_` so they sort first: `0_RENDER_SETTINGS.md`, and
`0_preview_RECORD.png` (every look on one sheet) and `0_quick_looks_RECORD.zip`
(the small copies), RECORD being `buddhabrots` or `anti_buddhabrots`. The two
records share only `0_RENDER_SETTINGS.md`, the same file in both, so both can be
downloaded into one folder.

All views are the default: centre 0, span 4 (the square around the escape
disc |z| ≤ 2). Rows of the image are the real axis, columns the imaginary.

## Computation (counts)

| render (`-s`) | command (all also `-m 50000 -n -R`) |
|---|---|
| mandelbrot_05000 | `-w 5000 -S 96 -i 200000 -B rgb:50,500 -B cmy:50,500` |
| burningship_05000, tricorn_05000, celtic_05000, perpendicular_05000, heart_05000, multibrot3_05000, multibrot5_05000 | as mandelbrot_05000, plus `-f FRACTAL` |
| custom_cubic_05000 | as mandelbrot_05000, plus `-f "cmul(csqr(z),z) - cscale(z,0.5) + c"` |
| julia_rabbit_05000 | `-w 5000 -S 128 -i 5000 -j -0.123,0.745 -B rgb:8,24 -B cmy:8,24` |
| julia_dendrite_05000 | `-w 5000 -S 128 -i 5000 -j 0,1 -B rgb:6,16 -B cmy:6,16` |
| julia_spiral_45000 | `-w 45000 -r 1,9 -S 8 -i 5000 -j -0.8,0.156 -B rgb:256,1024 -B cmy:256,1024` |
| mandelbrot_48973 | `-w 48973 -r 1,10 -S 20 -i 200000` |
| FRACTAL_anti_48973, for the nine Mandelbrot-family fractals above | `-w 48973 -r 1,10 -S 16 -i 5000 -a`, plus `-f` as above, and `-p nebula -p heat -p ice` |

## Looks (recoloured 2026-12-10 from the counts)

| looks | command |
|---|---|
| mandelbrot, tricorn, multibrot3, multibrot5, custom_cubic (`_05000`): `_bands_rgb`, `_bands_cmy` | `-l NAME_counts.tif -B rgb -B cmy -N hue -n -s NAME` |
| burningship, celtic, perpendicular, heart (`_05000`): `_bands_rgb`, `_bands_cmy` | `-l NAME_counts.tif -B rgb -B cmy -N hue-level -n -s NAME` |
| mandelbrot family (`_05000`): `_nebula`, `_heat`, `_inferno`, `_ice` | unchanged from the render (`-p` on the total) |
| julia_rabbit_05000, julia_dendrite_05000: `_nebula`, `_heat`, `_inferno`, `_ice` | `-l NAME_counts.tif -U 3 -T 30,99.5,1.2 -p nebula -p heat -p inferno -p ice -n -s NAME` |
| julia_spiral_45000: palettes, full size and `_5000px` | the same, plus `-r 1,9` (run on Windows) |
| julias: `_bands_rgb`, `_bands_cmy` | unchanged from the render (`-N add`) |
| mandelbrot_48973 | unchanged (`_heat` regenerated from its counts earlier, identical settings) |
| FRACTAL_anti_48973: `_nebula`, `_heat`, `_ice` and their `_4897px` | unchanged from the render; more palettes (e.g. `-p inferno`) can be made from the counts |

## Scope: why only two buddhabrots are full size

Only `mandelbrot_48973` and `julia_spiral_45000` are full size; the other ten
buddhabrots are 5000 × 5000. Rendering those ten, and the spiral again, at
48973 × 48973 was measured on 2026-12-16 and not done, for time and storage.

Time: each fractal was run at full size with bands, at 4 samples per pixel,
and stopped half way through the slow band, before anything was written; a
sample pass costs the same whatever `-S` is, so this times the full render.
The same measurement gives `mandelbrot_48973` 67 minutes at `-S 20`, which is
what it took. Hours on the RTX 5070:

| fractal | `-S 16` (the antis' 256 per pixel) | as smooth as `mandelbrot_48973` |
|---|---|---|
| burningship | 7.9 | 7.9 (`-S 16`) |
| tricorn | 2.0 | 3.1 (`-S 20`) |
| celtic | 6.3 | 6.3 (`-S 16`) |
| perpendicular | 6.2 | 7.8 (`-S 18`) |
| heart | 1.5 | 4.0 (`-S 26`) |
| multibrot3 | 6.4 | 21 (`-S 29`) |
| multibrot5 | 8.6 | 51 (`-S 39`) |
| custom_cubic | 6.3 | 21 (`-S 29`) |
| julia rabbit, dendrite, spiral | 1.3 together | 1.5 together |
| total | 46 | 123 |

"As smooth" means the same median visits per lit pixel as `mandelbrot_48973`
(384), from the 5000 × 5000 counts: visits per pixel scale with samples per
pixel whatever the width. The iterations cannot be cut to save time: in
1001 × 1001 test renders, orbits escaping after 20 000 iterations give 69%,
72% and 63% of the visits of the burning ship, celtic and perpendicular, and
9–49% of the others'. The julias lose nothing at 5000: none of their orbits
escapes later, even with 50 000 allowed.

Storage: with three-channel counts (so that nebulabrots can be made from them),
the antis' three palettes and one nebulabrot each, the eleven would come to
about 215 GB: about 55 GB of counts, 112 GB of palettes and 47 GB of
nebulabrots. Zenodo allows 50 GB per record, so even the counts alone would
not fit in one. The sizes are modelled from the 5000 × 5000 counts (the
entropy of the expected visits) and calibrated on `mandelbrot_05000` and
`mandelbrot_48973`, whose files are 1.77 and 1.47 times the model.

The 5000 × 5000 renders have 9216 samples per pixel (16 384 for the julias),
far smoother than full size could affordably be, and their counts let any look
be made again.

The anti-buddhabrots are the Mandelbrot family only: the spiral and the
dendrite have no interior, so their antis are empty, and the rabbit's would
show little more than its attracting 3-cycle. They have no nebulabrots, which
colour orbits by how fast they escape, since these orbits never escape, and
three palettes rather than four keep their record within 50 GB; `-p inferno`
or any other can be made from the counts.

## Verification that the shapes are the true fractals

The counts were compared with an independent CPU calculation: plain C, with
uniform random samples over the same view, the same formula, the same escape
radius, and visits recorded with the same rules, shrunk to 250 × 250. TV is
the total-variation distance between the two normalised images (0 = identical,
1 = disjoint). The noise floor is the TV between two CPU runs with different
seeds, so a render that matches lands at about 0.7 of it.

| render | quantity | TV vs reference | noise floor | wrong config |
|---|---|---|---|---|
| mandelbrot_05000 | escape ≤ 500 | 0.0065 | 0.0094 | 0.24 (other formula) |
| burningship_05000 | escape ≤ 500 | 0.0045 | 0.0063 | 0.24 |
| tricorn_05000 | escape ≤ 500 | 0.0070 | 0.0098 | 0.28 |
| celtic_05000 | escape ≤ 500 | 0.0050 | 0.0071 | 0.30 |
| perpendicular_05000 | escape ≤ 500 | 0.0055 | 0.0077 | 0.24 |
| heart_05000 | escape ≤ 500 | 0.0101 | 0.0143 | 0.44 |
| multibrot3_05000 | escape ≤ 500 | 0.0092 | 0.0130 | 0.32 |
| multibrot5_05000 | escape ≤ 500 | 0.0131 | 0.0184 | 0.34 |
| custom_cubic_05000 | escape ≤ 500 | 0.0094 | 0.0133 | 0.28 |
| julia_rabbit_05000 | escape ≤ 24 | 0.0039 | 0.0055 | 0.54 (conjugate c) |
| julia_dendrite_05000 | escape ≤ 16 | 0.0039 | 0.0055 | 0.45 |
| julia_spiral_45000 | escape ≤ 1024 | 0.0011 | 0.0014 | 0.83 |
| julia_rabbit_05000 | slow band 24–5000 | 0.026 | 0.036 | 0.60 (bands 1+2) |
| julia_dendrite_05000 | slow band 16–5000 | 0.039 | 0.054 | 0.57 |
| julia_spiral_45000 | slow band 1024–5000 | 0.012 | 0.016 | 0.30 |
| mandelbrot_05000 | slow band 500–200000 | 0.13 | 0.17 | 0.43 |
| mandelbrot_48973 | everything, vs mandelbrot_05000 | 0.0011 | | 0.19 (500 iterations) |

Also: the unvisited interior of the rabbit matches direct iteration of
z² + c in 99.6% of pixels (the rest are on the boundary). Every look was
checked against its counts. In the hue and hue-level looks, brightness is the
same function of the total visits as a palette (within 16-bit rounding), and
unvisited pixels are black. The `-U 3` palettes are the palette of the slow
band exactly.

### Anti-buddhabrots

An anti-buddhabrot records the orbits of the points that do not escape: a
point counts if |z| ≤ 2 for all 5000 iterations, and its orbit points z₂ …
z₄₉₉₉ are recorded (z₀ = 0 and z₁ = c are skipped, as for the buddhabrots).
The same kernel renders them at any size, so all nine were rendered at
2001 × 2001 with the settings of the full-size renders and compared with an
independent CPU calculation of exactly those rules (plain C, double precision,
2 × 20 million uniform samples, shrunk to 87 × 87). The reference is the mean of
the two CPU runs, so a render that matches lands at about half the noise floor.
The bounded fraction of the plain mandelbrot's samples gives the set an area of
1.508, against the known 1.5066.

| render | TV vs reference | noise floor | wrong config (nearest other formula) |
|---|---|---|---|
| mandelbrot_anti | 0.0044 | 0.0090 | 0.19 |
| burningship_anti | 0.0035 | 0.0074 | 0.29 |
| tricorn_anti | 0.0055 | 0.0124 | 0.30 |
| celtic_anti | 0.0039 | 0.0079 | 0.28 |
| perpendicular_anti | 0.0040 | 0.0076 | 0.19 |
| heart_anti | 0.0058 | 0.0132 | 0.30 |
| multibrot3_anti | 0.0045 | 0.0091 | 0.42 |
| multibrot5_anti | 0.0050 | 0.0099 | 0.43 |
| custom_cubic_anti | 0.0041 | 0.0080 | 0.31 |

The sharp seam along the real axis in the burning ship's anti is real: its
`|re z|` and `|im z|` folds make the map non-smooth there. The palettes of an
anti remake bit for bit from its counts (checked), which is why only the
counts must be kept.
