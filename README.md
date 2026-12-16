[![Language grade: C/C++](https://img.shields.io/lgtm/grade/cpp/g/QuestioWo/buddhabrot.svg?logo=lgtm&logoWidth=18)](https://lgtm.com/projects/g/QuestioWo/buddhabrot/context:cpp) [![Sponsor](https://img.shields.io/badge/sponsor-%E2%9D%A4-ea4aaa?logo=githubsponsors&logoColor=white)](https://github.com/sponsors/QuestioWo) [![Renders on Zenodo](https://img.shields.io/badge/renders-10.5281%2Fzenodo.25174615-1682D4?logo=zenodo&logoColor=white)](https://doi.org/10.5281/zenodo.25174615) [![Anti-buddhabrots on Zenodo](https://img.shields.io/badge/anti--buddhabrots-10.5281%2Fzenodo.25177965-1682D4?logo=zenodo&logoColor=white)](https://doi.org/10.5281/zenodo.25177965)

## Renders
Render produced for 2001 x 2001 pixels at 2500 iterations :

![Buddhabrot](https://github.com/QuestioWo/buddhabrot/blob/main/assets/2001x2500.png?raw=true)

The command that can be used for getting this result is `./build/buddhabrot -w 2001 -i 2500 -v -0.75,0,3.5 -s 2001x2500 -c 128,0,255`, which takes well under a second on a current GPU. (`-v -0.75,0,3.5` is the classic framing these images were made with; see [The view](#the-view) for why the default is now wider.)

This program also supports [anti-buddhabrot](https://en.wikipedia.org/wiki/Buddhabrot#Nuances) rendering. The below image is using the same 2001x2500 pixels and iterations :

![Anti-buddhabrot](https://github.com/QuestioWo/buddhabrot/blob/main/assets/2001x2500anti.png?raw=true)

The command that can be used for getting this result is `./build/buddhabrot -w 2001 -i 2500 -v -0.75,0,3.5 -s 2001x2500anti -a -c 128,0,255`.

Beyond the mandelbrot, any iteration can be rendered the same way -- burning ship, tricorn, multibrots, julia sets, or a formula of your own given on the command line. See [Formulas](#formulas).

Larger renders, previewed here at 1000 px from 16-bit tiffs of 5000² (two at full 45000² and 48973²), at 9216 samples per pixel and 200000 iterations, or 16384 samples and 5000 iterations for the julia sets. The nebulabrots of the mandelbrot family use `-N hue` (`hue-level` for the burning ship), and the julia palettes colour only the slow band, `-U 3 -T 30,99.5,1.2`. See [Colouring](#colouring) and [Output format](#output-format):

<table>
<tr><td align="center"><img src="https://github.com/QuestioWo/buddhabrot/blob/main/assets/renders/mandelbrot_48973_nebula.png?raw=true" width="240"><br><sub>mandelbrot, 48973², nebula</sub></td><td align="center"><img src="https://github.com/QuestioWo/buddhabrot/blob/main/assets/renders/mandelbrot_05000_bands_rgb.png?raw=true" width="240"><br><sub>mandelbrot, nebulabrot rgb, hue</sub></td><td align="center"><img src="https://github.com/QuestioWo/buddhabrot/blob/main/assets/renders/burningship_05000_bands_rgb.png?raw=true" width="240"><br><sub>burning ship, rgb, hue-level</sub></td><td align="center"><img src="https://github.com/QuestioWo/buddhabrot/blob/main/assets/renders/tricorn_05000_bands_cmy.png?raw=true" width="240"><br><sub>tricorn, nebulabrot cmy, hue</sub></td></tr>
<tr><td align="center"><img src="https://github.com/QuestioWo/buddhabrot/blob/main/assets/renders/multibrot5_05000_inferno.png?raw=true" width="240"><br><sub>multibrot 5, inferno</sub></td><td align="center"><img src="https://github.com/QuestioWo/buddhabrot/blob/main/assets/renders/celtic_05000_ice.png?raw=true" width="240"><br><sub>celtic, ice</sub></td><td align="center"><img src="https://github.com/QuestioWo/buddhabrot/blob/main/assets/renders/julia_spiral_45000_heat.png?raw=true" width="240"><br><sub>julia -0.8+0.156i, 45000², heat, slow band</sub></td><td align="center"><img src="https://github.com/QuestioWo/buddhabrot/blob/main/assets/renders/julia_dendrite_05000_heat.png?raw=true" width="240"><br><sub>julia dendrite, heat, slow band</sub></td></tr>
</table>

A 1000 px preview of every look of every render, the nine 48973² anti-buddhabrots included, is in [assets/renders](assets/renders), with the exact command behind each one and the checks against an independent calculation in [RENDER_SETTINGS.md](assets/renders/RENDER_SETTINGS.md). The full-size 16-bit tiffs and the raw visit counts of every render are archived on Zenodo, in two records: the [buddhabrots](https://doi.org/10.5281/zenodo.25174615) and the [anti-buddhabrots](https://doi.org/10.5281/zenodo.25177965), each with an index of its files. These DOIs always lead to the latest version of a record; to cite a record, Zenodo's page gives the citation.

## Running

### Prerequisites
* OpenCL, with a device to run on: a GPU, or an OpenCL CPU runtime such as
  PoCL (`pocl-opencl-icd`) or Intel's
* zlib
* OpenGL and GLUT, only when building with `-DUSE_OPENGL=ON`

Png writing is done directly over `zlib`, which `cmake` finds with
`find_package(ZLIB)`. Nothing is downloaded and nothing is vendored. OpenCV
used to be required for this and nothing else; `stb_image_write.h` replaced it
and has in turn been replaced, because stb does its size arithmetic in `int`
and so cannot write an image whose rgba bytes reach 2^31 -- a hard ceiling of
23170 x 23170, below what this program can compute. The writer now streams one
scanline at a time, so memory does not scale with the image and the only
remaining limit is png's own, 2^31-1 per side.

`USE_OPENGL` controls the interactive window, and defaults to `ON` on macOS and
`OFF` everywhere else. Without it the program always writes a png and a csv
instead of opening a window. On Debian and Ubuntu the dependencies are an
OpenCL ICD for your GPU plus `opencl-headers` and `zlib1g-dev`, and
`freeglut3-dev` if you want `-DUSE_OPENGL=ON`.

### Building & Usage

```bash
git clone https://github.com/QuestioWo/buddhabrot.git
mkdir -p buddhabrot/build && cd buddhabrot/build
cmake ..
make
cd ../
./build/buddhabrot
```

A OpenGL window titled `Buddhabrot` will appear after the [buddhabrot](https://en.wikipedia.org/wiki/Buddhabrot) has been calculated, if the program was built with `-DUSE_OPENGL=ON`; otherwise the render is written to `buddhabrot.png` and `buddhabrot.csv`. Examples of the program running can be found above

The program does not have to be run from the root of the repository: the OpenCL
kernel is looked for next to the executable, then in `./src/`, and the
`BUDDHABROT_KERNEL` environment variable overrides both.

Exiting the program can be done by pressing `Ctrl + C` in the same terminal window

If the device supports double precision, either through the `cl_khr_fp64` or `cl_amd_fp64` additions to the OpenCL install, then using `cmake` with the `-DOPENCL_DOUBLE_PRECISION=ON` argument will enable the use of double precision floating point numbers. If you are unsure of if your GPU supports double precision, use the `clinfo` command, which should detail whether your GPU does or not.

`./build/buddhabrot -h` lists every option. A progress bar with elapsed time
and an estimate of the time remaining is shown while rendering; when the
output is not a terminal it prints a plain line every 5% instead.

### OpenCL only

Every render runs as an OpenCL kernel. There used to be a multithreaded cpu
path beside it, chosen by leaving out `-o`; it has been removed, because a
formula given at run time (`-f`) can only be compiled into a kernel, and two
implementations of the iteration had to be kept in agreement by hand. `-o` and
`-t` are still accepted, and ignored, so existing scripts keep working.

Rendering on the processor is still possible through an OpenCL cpu runtime.
The device is chosen automatically -- a discrete GPU, then an integrated one,
then a cpu device, the larger memory winning within a kind -- and
`-g list` shows what is available and `-g N` picks one.

### Formulas

`-f` chooses what is iterated. It takes a preset name:

| preset | iteration |
| --- | --- |
| `mandelbrot` | z² + c (default) |
| `burningship` | (\|re z\| + i\|im z\|)² + c |
| `tricorn` | conj(z)² + c |
| `celtic` | \|re z²\| + i im z² + c |
| `perpendicular` | the perpendicular mandelbrot |
| `heart` | the mandelbrot heart |
| `multibrotN` | zᴺ + c, for N from 2 to 64 |

or an OpenCL C expression in the complex `z` and `c` giving the next `z`:

```bash
./build/buddhabrot -w 2001 -f "cpow(z, 3) + c"
./build/buddhabrot -w 2001 -f "cmul(csqr(z), z) - cscale(z, 0.5) + c"
./build/buddhabrot -w 2001 -f "csin(z) * c" -b 10
```

Complex values are `(re, im)` two-vectors, so `+`, `-` and componentwise
functions such as `fabs` already behave. The kernel supplies `cmul`, `cdiv`,
`csqr`, `crecip`, `conj`, `cpow` (integer power), `cpowr` (real power), `cexp`,
`clog`, `csin`, `ccos`, `csinh`, `ccosh`, `cscale`, `cabs2`, `cmod`, `carg`,
`CPLX(re, im)` and `I`. The expression is compiled into the kernel, so it runs
at full speed, and a mistake in it is reported with the compiler's own
message pointing into the formula.

`-j C_RE,C_IM` renders a julia set instead: `c` is fixed at the value given and
each sample is where `z` starts. It combines with any `-f`. `-b RADIUS` sets the
escape radius, for formulas whose orbits do not escape past 2.

### The view

`-v CENTRE_RE,CENTRE_IM,SPAN` sets the square of the plane rendered. It
defaults to the square around the escape disc, centred on 0 with a span of
twice the escape radius, because every recorded orbit point lies inside it.

The mandelbrot used to be framed on -0.75 with a span of 3.5. That is the centre
of the mandelbrot *set*, not of its buddhabrot, and it cut off 5.5% of the
visits, mostly to the right of re = 1. `-v -0.75,0,3.5` reproduces it.

Two corrections came with this, both measured:

* Orbits used to stop when they left the view and were then judged escaping
  if |z| > 2. The view reaches only to 1.0 on the right and 1.75 up and down,
  inside radius 2, so an orbit leaving that way was misjudged as bounded, and
  any excursion out of the view and back was cut short; meanwhile an orbit
  already past radius 2 inside the view's left corners kept being recorded.
  Orbits are now followed until they pass the escape radius, and the view only
  decides which visits are recorded. At `-w 201` that removed 4,280 visits
  recorded after an orbit had escaped and recovered about 24,700 that had been
  cut off -- 30% more signal, with no cell losing any real visit.
* Samples were taken at each cell's corner rather than its centre, which put
  the sample grid half a cell off the bins and broke the fractals' exact
  symmetries. The mandelbrot's mirror symmetry was off by 11% and the
  multibrots' by up to 26%. With samples centred the tricorn, celtic and
  multibrots are below 0.01%, and the mandelbrot at 0.23% is noise rather
  than bias: summed into 77 x 77 blocks it falls to 0.002%.

### Sampling

`-S SIDE` takes SIDE × SIDE starting points in every cell rather than one, all
binned at the same resolution. The points are stratified -- one in each of a
SIDE × SIDE grid of sub-cells, jittered within it -- so every cell gets the
same number, none clump together, and neighbouring cells do not all sample the
same offsets. The jitter is a hash of the cell and sample, so renders are
reproducible and independent of batching.

The sample points are generated on the device, each work item working out its
own from its cell index and sample number, and every orbit's state stays on the
device between launches; the host reads back only how many points escaped. The
host used to build every point single threaded and ship it, with each orbit's
interim state, across PCIe on every launch, which kept the GPU idle between
bursts and the CPU pinned. With identical output the new path took
`-w 12001 -S 3 -i 20000` from 74.7 s to 6.4 s.

This is not the same as raising `-w`. A larger `-w` adds samples and bins in
equal measure, so the visits landing in each bin stay the same: going from
`-w 28001` to `-w 48973` left the visits per cell at 2.2. `-S` adds samples to
the same bins, so the counts per bin grow as SIDE² and the shot noise falls as
1/SIDE, for SIDE² times the compute and no more memory. At the largest `-w` a
device can hold, it is the only way left to improve the image.

### Colouring

Without any of these options the png is the original single colour log curve,
set with `-c`. Two kinds of look are built in, each a table in
`src/io/Rendering.cpp`, so adding one is a single line there:

* `-p PALETTE` maps brightness through a colour gradient. The presets are
  `nebula`, `heat`, `thermal`, `inferno`, `magma`, `ice`, `gold`, `sunset`,
  `aurora` and `grey` (`-p list` describes them). A custom gradient is a list
  of hex colours from dark to light, `-p 000000,203060,c04080,ffe0a0`.
* `-B SCHEME[:E1,E2]` makes a nebulabrot. The fractal is rendered three times,
  counting orbits that escape in 1–E1, E1–E2 and E2–`-i` iterations, and the
  three are added in three colours. The schemes are `rgb` (the classic: blue
  quick, green middle, red slow), `cmy`, `fire`, `ice` and `aurora`, or any
  three hex colours, `-B 3050ff/ff3080/ffe080`. E1,E2 default to i/100 and
  i/10, which gives the classic 50/500/5000. The bands are disjoint, so the
  three together cost about one plain render, and their sum, which is what the
  csv gets, equals the plain render exactly. Julia sets want much earlier
  edges: `-j 0,1 -B rgb:6,16`, `-j -0.123,0.745 -B rgb:8,24`.
* `-N MIX` sets how `-B` combines its bands. `add`, the default, is the
  classic above: each band levelled on its own and the three added. It suits
  julia sets, whose bands sit in different places. In the mandelbrot family
  at a high `-i` every band covers the whole body, so adding three
  full-brightness layers washes it out. `hue` takes the brightness from the
  total visits, exactly as a palette would, and only the hue from each band's
  share of them, stretched apart from the image's average mix. The picture
  keeps the plain render's structure and is tinted by escape time.
  `hue-level` is the same, except that the hue comes from each band's own
  levelled brightness instead of its raw share. Use it where one band holds
  nearly every visit and `hue` comes out one colour: the burning ship,
  celtic, perpendicular and heart. Both take `-p`'s tone.
* `-U BANDS` makes `-p` colour only the bands listed, `-U 3` for the slow
  band, `-U 23` for the middle and slow together. It needs `-B` or a loaded
  counts tiff. In a julia set the quick orbits lay a bright haze over
  everything; the slow band alone shows the set's own filaments.
  `-U 3 -T 30,99.5,1.2` is what the julia renders above use.

Both levels themselves. Black and white points are percentiles of the lit
pixels, followed by a log stretch and a gamma, so the same settings suit any
size, sample count or fractal. `-T BLACK,WHITE,GAMMA` overrides the defaults,
which are `45,99.95,1.8` for `-p` and `60,99.95,2.2` for `-B` (bands need a
harder black, or the sparse slow bands' stray visits wash everything to
white). `-r BLOCK` sums BLOCK × BLOCK cells into each pixel, which gives a
smaller, smoother picture from a large `-w`.

Repeat `-p` and `-B` to get several looks from one computation, saved as
`NAME_look.tif`. `-r` takes several sizes, `-r 1,9`, and writes every look at
each, the later ones as `NAME_look_<width>px.tif`:

    buddhabrot -w 10000 -S 12 -i 5000 -r 1,2 -n -R -s mandel -B rgb -B cmy -p nebula -p heat

`-l NAME_counts.tif` (see `-R` below) recolours a render without computing it
again, with any `-p`, `-T`, `-r`, `-F`; and with `-B`, `-N` and `-U` too when
it holds the three bands of a `-B` render (the band edges stay as saved). A
render recoloured with its original settings is bit-identical to the first.
`-p` also recolours a saved csv; `-B` cannot, because the csv holds only the
sum of the bands.

### Output format

Looks are written as 16-bit tiffs by default (`-F tiff`):

* **Lossless.** Deflate compression after the horizontal predictor, both
  exactly reversible. Rounded to 8 bits a tiff is identical, pixel for pixel,
  to the png `-F png` writes; the extra 8 bits keep the smooth gradients of a
  deep render free of banding.
* **Tiled with a zoom pyramid.** 512 px tiles, and after the full image its
  halvings down to one tile, the layout libvips writes. Big-image viewers
  read only the tiles on screen, so a 49000² render opens at once, where a
  png of it must be decoded whole (about 7 GB of memory) first. A zoomed-out
  level is the tone map of averaged visit counts.
* **BigTIFF**, so the 4 GB limit of classic tiff does not apply.

`-R` also saves the raw visit counts as `NAME_counts.tif`, 32-bit unsigned
greyscale with one channel per band for `-B` (quick, middle, slow) — the same
numbers as the csv in a tenth of the space, to colour again later without
rendering (`-l`, under [Colouring](#colouring)).

**Viewing.** On Windows, the recommended viewer is
[vliv](https://github.com/delhoume/vliv): it reads only the tiles on screen
from the pyramid, so even the 49000² renders open at once and pan and zoom
smoothly. On Linux use [vipsdisp](https://github.com/jcupitt/vipsdisp).
Ordinary image viewers and browsers decode the whole image first, which is
fine for the smaller sizes but runs out of memory on the gigapixel ones.
GitHub and most browsers cannot show tiff, so convert for the web with
libvips, which streams and never holds the image:

    vips colourspace mandel_nebula.tif preview.png srgb    # full size, 8-bit png
    vips thumbnail mandel_nebula.tif preview.png 1600       # 1600 px, 8-bit png

and back: `vips tiffsave preview.png x.tif --tile --pyramid --compression deflate --predictor horizontal`.
Both directions are lossless for the same bit depth.

`-F png` writes 8-bit pngs instead, and a plain `-c` render is always a png.

### The csv

Every render writes a csv beside the png unless `-n` says not to. It holds one
line per cell, around 21 bytes each, so it scales with the cell count rather
than with anything the image compresses away: at `-w 201` it is already 47
times the size of the png, and a `-w 48973` render would write roughly 50 GB of
it beside a png of well under a gigabyte. Pass `-n` for anything large.

It is not redundant with the png. The png is a *rendering*: counts go through
`cellBrightness()`, which takes a log, applies a cutoff and quantises to eight
bits, none of which can be undone. The csv is the only output that preserves
the counts themselves, and so the only way `-l` can recolour a render without
recomputing it.

### Memory and batching

Running with `-o` no longer sizes its working buffers to the whole image. The
counting pass writes into a buffer covering every cell, because a trajectory
started anywhere may visit anywhere, and that one cannot be split; everything
else is per starting point and is processed in batches. The batch size is
chosen from the device's reported `CL_DEVICE_GLOBAL_MEM_SIZE` and
`CL_DEVICE_MAX_MEM_ALLOC_SIZE`, and `BUDDHABROT_BATCH` overrides it with a
number of points if you want to force the split.

The counts buffer is spread over as many allocations ("banks") of whole rows
as `CL_DEVICE_MAX_MEM_ALLOC_SIZE` requires, so it is limited by the device's
total memory rather than its largest single allocation: on a 12 GiB card the
ceiling is `-w 48975`. The buffer stays on the device for the whole render and
is read back once at the end; it used to be zeroed, read back and summed on
the host once per iteration group per batch, which at full resolution was
about 111 TiB of transfers and is what made device memory use saw up and down. Host side the program keeps one count
per cell; the cells' coordinates are derived from their index rather than
stored, so the csv's two coordinate columns are reconstructed when it is
written rather than carried through the whole run.

### Iteration Groups

For running with the `-o` argument, on the GPU, to avoid the GPU hanging, the program runs groups of iterations across all the cells. This is because with larger numbers of pixels and iterations, the computation time to run all iterations maybe too great to not hang the GPU

To find the maximum value, and thus the most effiecient method of grouping, an equation is employed that was calculated from maximum values obtained from experimentation

![Graph of maximum values](https://github.com/QuestioWo/buddhabrot/blob/main/assets/batch_calculation.png?raw=true)

To override the value calculated with this equation, namely to run without or with far more lax groupings, the `-m ITERATION_MAX` argument can be used when running the program

The equation predates batching and assumes a single launch covers the whole image, so at large `-w` it is far too cautious: batches now cap the points per launch, and the work in each launch at `-w 48973` is 50 times smaller than at `-w 12001`. On an RTX 5070 that is not driving a display, `-w 28001 -i 10000` took 253.8 s with the estimate and 14.4 s with `-m 10000`, with identical output. A GPU that is also driving a display has a watchdog that resets it if one launch runs for more than about two seconds, so raise `-m` gradually there.

### Google Colab

This project also successfully build and runs on Google Colab, Google's free cloud computing service. An example of this can be found [here](https://colab.research.google.com/drive/1cejpU7ADF30m_PSY2Mdh1M0MBTgHYzyT?usp=sharing) and its results can be found [here](https://drive.google.com/drive/folders/1q31810a88D1tNCGpoFf338rNu6K4gIFS?usp=sharing)

## Gallery

A collection of results of the program that were not quite buddhabrots, but still interesting can be found [here](https://drive.google.com/drive/folders/1y0yev1y6pWNXeVT7l7yXxJzKpcF0Bow-?usp=sharing)

## Sponsoring

If you enjoy the program or its renders, you can support its development
through [GitHub Sponsors](https://github.com/sponsors/QuestioWo), monthly or
one-time, for any amount. The **Sponsor** button at the top of the repository
leads to the same page.

## Author

This buddhabrot rendering program has been and is being written by [Jim Carty](https://questiowo.github.io). Email: cartyjim1@gmail.com

## License

This project is licensed under the terms of the MIT license. See `LICENSE.txt` file for the full license.
