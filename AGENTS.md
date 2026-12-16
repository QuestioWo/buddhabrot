# AGENTS.md

Notes for AI coding agents (and people) on installing, building and running
this project. The [README](README.md) explains every option in depth; this file
is the short path to a working build plus the conventions to keep.

## What it is

A [Buddhabrot](https://en.wikipedia.org/wiki/Buddhabrot) renderer in C++11.
Every render runs as an OpenCL kernel (`src/EscapeKernel.cl`); there is no CPU
path apart from an OpenCL CPU runtime. Output is 16-bit tiled pyramidal
BigTIFF by default, or png.

## Install the dependencies

* An OpenCL runtime with a device: a GPU driver's ICD, or a CPU runtime such
  as PoCL.
* OpenCL headers and loader, zlib, CMake and a C++11 compiler.
* OpenGL and GLUT, only for `-DUSE_OPENGL=ON` (the interactive window).

Debian/Ubuntu:

```bash
sudo apt install build-essential cmake opencl-headers ocl-icd-opencl-dev zlib1g-dev clinfo
# plus a device: your GPU vendor's OpenCL ICD, or `pocl-opencl-icd` for the CPU
# plus `freeglut3-dev` only if building with -DUSE_OPENGL=ON
```

macOS has OpenCL built in, and `buddhabrot.xcodeproj` is in the repository.

Check that a device is visible with `clinfo`, or, once the program is built,
with `buddhabrot -g list`. WSL normally has no OpenCL device: build there, but
run on Windows (see below).

## Build (Linux, macOS)

```bash
mkdir -p build && cd build
cmake ..            # options: -DUSE_OPENGL=ON|OFF, -DOPENCL_DOUBLE_PRECISION=ON|OFF
make
```

* Sources are collected by `file(GLOB_RECURSE ...)`, so **re-run `cmake ..`
  after adding a source file**, or it will not be compiled.
* The build copies `EscapeKernel.cl` next to the executable. At run time the
  kernel is looked for there, then in `./src/`, and the `BUDDHABROT_KERNEL`
  environment variable overrides both.
* Only enable `OPENCL_DOUBLE_PRECISION` if `clinfo` lists `cl_khr_fp64` or
  `cl_amd_fp64` for the device.

## Build for Windows (cross-compiled from Linux or WSL)

This is how the Windows binary is built with mingw-w64. It links against an
import library made from the system's own `OpenCL.dll`:

```bash
# 1. copy C:\Windows\System32\OpenCL.dll here, then make an import library from it
{ echo EXPORTS; x86_64-w64-mingw32-objdump -p OpenCL.dll \
    | sed -n '/\[Ordinal\/Name Pointer\] Table/,/^$/p' \
    | awk '$1 ~ /^\[/ && $1 != "[Ordinal/Name" {print $NF}'; } > OpenCL.def
x86_64-w64-mingw32-dlltool -d OpenCL.def -l libOpenCL.a -D OpenCL.dll

# 2. headers: the Khronos OpenCL-Headers
git clone --depth 1 https://github.com/KhronosGroup/OpenCL-Headers.git

# 3. compile (static, so the exe needs only OpenCL.dll, which Windows has)
S=path/to/buddhabrot/src
x86_64-w64-mingw32-g++-posix -O2 -std=c++11 -static -o buddhabrot.exe \
    $S/buddhabrot.cpp $S/OpenCLKernelHelper.cpp $S/io/*.cpp \
    -I$S -IOpenCL-Headers -DCL_TARGET_OPENCL_VERSION=120 \
    -DUSE_OPENGL=false -DDOUBLE_SUPPORT_AVAILABLE=false -L. -lOpenCL -lz
```

On Debian/Ubuntu the compiler and zlib come from:

```bash
sudo apt install g++-mingw-w64-x86-64-posix binutils-mingw-w64-x86-64 libz-mingw-w64-dev
```

Put `src/EscapeKernel.cl` next to `buddhabrot.exe`. From
WSL, run it with `cmd.exe /c "buddhabrot.exe ..."`. Windows paths need
backslashes.

## Run

`buddhabrot -h` lists every option. A quick check that everything works takes
about a second on a desktop GPU:

```bash
./build/buddhabrot -g list                                   # devices; -g N picks one
./build/buddhabrot -w 1001 -i 1000 -n -s smoke -p nebula -B rgb -F png
# -> smoke_nebula.png and smoke_bands_rgb.png (grainy: raise -S for smooth images)
```

Typical renders (`-s` does not create directories, so make them first):

```bash
mkdir -p out

# 5000 x 5000, 9216 samples per pixel, two nebulabrot looks and two palettes,
# plus the raw counts for recolouring later
./build/buddhabrot -w 5000 -S 96 -i 200000 -B rgb:50,500 -B cmy:50,500 -N hue \
    -p nebula -p heat -n -R -s out/mandelbrot

# a julia set: earlier band edges; then, from its counts, a palette of the slow
# band only (-T in the first run would change the band look too)
./build/buddhabrot -w 5000 -S 128 -i 5000 -j -0.123,0.745 -B rgb:8,24 -n -R -s out/julia_rabbit
./build/buddhabrot -l out/julia_rabbit_counts.tif -U 3 -T 30,99.5,1.2 -p nebula -n -s out/julia_rabbit_slow

# other iterations: a preset or any OpenCL C expression in z and c
./build/buddhabrot -w 2001 -S 8 -i 5000 -f burningship -p heat -n -s out/ship
./build/buddhabrot -w 2001 -S 8 -i 5000 -f "cmul(csqr(z), z) - cscale(z, 0.5) + c" -p ice -n -s out/cubic
```

Key options: `-w` width in pixels (square), `-i` max iterations, `-S` samples
per pixel side, `-f` formula, `-j` julia constant, `-p` palette look,
`-B` nebulabrot look, `-N add|hue|hue-level` band mixing, `-U` bands for the
palettes, `-T` tone, `-r` downsampled sizes, `-F tiff|png`, `-R` raw counts,
`-l` load, `-s` output name, `-n` no csv, `-m` iterations per GPU launch
(raise it on a GPU not driving a display; see the README).

## Outputs

* One look is saved as `NAME.tif`; several are saved as `NAME_<look>.tif`.
  `-r 1,9` adds `NAME_<look>_<width>px.tif` copies.
* A csv of every cell is written **unless `-n` is given**. At large sizes it
  runs to many gigabytes, so pass `-n` by default.
* `-R` writes `NAME_counts.tif`: 32-bit visit counts, with three channels
  (quick, middle, slow) for `-B` renders.

## Conventions for agents

* **Recolour from counts; don't re-render.** `-l NAME_counts.tif` with new
  `-p`/`-B`/`-N`/`-U`/`-T`/`-r` options takes seconds to minutes, against hours
  for a large render. With the original settings it reproduces the original
  looks bit for bit, which is also the regression check for colouring code:
  re-run and compare with `cmp`. The counts of every render in
  [assets/renders](assets/renders) are on Zenodo, in the
  [buddhabrots](https://doi.org/10.5281/zenodo.25174615) and
  [anti-buddhabrots](https://doi.org/10.5281/zenodo.25177965) records, so download
  one there rather than rendering it again.
* **There is no unit-test suite.** Verify changes by building with zero
  warnings and rendering a small case, before and after, to compare. For
  changes to the kernel or sampling, compare the counts statistically
  (normalised, shrunk) against an independent CPU calculation.
* **Never open a gigapixel render in a browser or an ordinary image viewer,
  and never decode one whole in memory.** A 45000² image is about 12 GB as
  16-bit RGB. Use a tiled viewer (vliv on Windows, vipsdisp on Linux), or
  libvips commands that stream (`vips thumbnail big.tif small.png 1600`).
  Process big files tile by tile. The pyramid levels in each tiff are there
  for quick previews.
* Keep it **OpenCL only**: no CUDA or other backend. One kernel serves every
  formula, because `-f` expressions are compiled into it at run time.
* Image rows run along the real axis and columns along the imaginary; the
  default view is the square around the escape disc, centre 0, span 4.
* Keep the existing command-line flags working; scripts depend on them (`-o`
  and `-t` are accepted and ignored for that reason).
