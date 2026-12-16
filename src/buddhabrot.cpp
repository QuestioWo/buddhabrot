//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include "Colouring.hpp"
#include "OpenCLKernelHelper.hpp"
#include "Formulas.hpp"
// #include "CUDAKernelHelper.hpp"
#include "CellGeometry.hpp"
#include "io/PNGWriter.hpp"
#include "io/TIFFStream.hpp"
#include "io/Rendering.hpp"
#include "io/CSVReader.hpp"

#if USE_OPENGL
#ifdef __APPLE__
#include <OpenGL/gl.h>
#include <GLUT/glut.h>
#else
#include <GL/gl.h>
#include <GL/glut.h>
#endif
#endif

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <future>
#include <thread>

static const long double GL_CANVAS_MIN_X = -1.0;
static const long double GL_CANVAS_MAX_X = 1.0;
static const long double GL_CANVAS_MIN_Y = -1.0;
//static const long double GL_CANVAS_MAX_Y = 1.0;
// The view: a square of side REAL_DIFF with MIN its lower corner. Set from -v,
// or from the escape radius once the options are known.
static long double REAL_DIFF = 4.0;
static std::pair<long double, long double> MIN = { -2.0, -2.0 };
//static const std::pair<long double, long double> MAX = { MIN.first + REAL_DIFF, MIN.second + REAL_DIFF };
static const std::pair<long double, long double> IMAGE_MIN = { GL_CANVAS_MIN_X, GL_CANVAS_MIN_Y };

#if USE_OPENGL
static void displayCallback();
#endif
static void showUsage(std::string name);

static unsigned int iterations = 500;
static unsigned int iterationsMax = 0;
static unsigned int windowWidth = 501;
static unsigned char colourR = 0;
static unsigned char colourG = 0;
static unsigned char colourB = 255;
static bool anti = false;
static bool load = false;
static bool alpha = false;

// The csv is a full text dump of every cell, around 21 bytes each. That is
// fine at the sizes this program used to reach and ruinous at the sizes it
// reaches now: a -w 48973 render would write roughly 50 GB of it beside a png
// of well under a gigabyte. It stays on by default because -l reads it back,
// which is the only way to recolour a render without recomputing it, but it
// has to be possible to say no.
static bool writeCsv = true;

// -f, -j, -b, -S, -v, -g.
static std::string formulaArg = "mandelbrot";
static bool julia = false;
static double juliaReal = 0.0, juliaImag = 0.0;
static double bailout = 2.0;
static unsigned int samplesSide = 1;
static bool viewGiven = false;
static int deviceIndex = -1;
static unsigned int minEscape = 0;

// -p, -B, -T, -r: colouring beyond -c. See io/Rendering.hpp.
// Each may be given more than once: every look is written from the one
// computation, as NAME_look.png when there is more than one.
static std::vector<Gradient> palettes;
static std::vector<BandScheme> bandSchemesWanted;
static bool useBands = false;
static unsigned int bandEdges[2] = { 0, 0 };
static Tone tone, bandsTone;
static bool toneGiven = false;
static std::vector<unsigned int> blocks = { 1 };

// -F, -R: looks are 16-bit tiled pyramidal tiffs unless -F png asks for the
// 8-bit pngs; -R also keeps the raw visit counts as NAME_counts.tif.
static bool tiffOutput = true;
static bool writeCounts = false;

// -N: how -B's bands are combined. -U: which bands -p colours, when there
// are bands (from -B, or a loaded three-channel counts tif); bit b is band b+1.
static BandMix bandMix = BandMix::Add;
static unsigned int paletteBands = 0;

static std::string loadFileName;
static unsigned int* g_paletteSubset = NULL;   // -U with more than one band

// -l takes a csv, or a NAME_counts.tif saved by -R.
static bool loadingTiff() {
    const size_t n = loadFileName.size();
    return (n > 4 && loadFileName.compare(n - 4, 4, ".tif") == 0) || (n > 5 && loadFileName.compare(n - 5, 5, ".tiff") == 0);
}
#if USE_OPENGL
static bool save = false;
static std::string saveFileName;
#else
static bool save = true;
static std::string saveFileName = "buddhabrot";
#endif

static unsigned int* g_cellsGPU = NULL;
static unsigned int g_maxCount = 0;
static unsigned int* g_bandCells[3] = { NULL, NULL, NULL };

// Options that take a value used to read argv[++i] without checking that the
// value is actually there, so "buddhabrot -w" dereferenced argv[argc] and
// threw out of std::string's constructor.
static const char* nextArgument(int argc, char* argv[], int& i, const char* option) {
    if (i + 1 >= argc) {
        std::cerr << "Option " << option << " requires a value" << std::endl;
        exit(1);
    }

    return argv[++i];
}

static unsigned long parseUnsigned(const char* text, const char* option, unsigned long minimum, unsigned long maximum) {
    try {
        const std::string value(text);
        size_t consumed = 0;
        const unsigned long parsed = std::stoul(value, &consumed);

        if (consumed != value.size())
            throw std::invalid_argument("trailing characters");

        if (parsed < minimum || parsed > maximum)
            throw std::out_of_range("outside the accepted range");

        return parsed;
    } catch (const std::exception&) {
        std::cerr << "Option " << option << " expects a whole number between "
                  << minimum << " and " << maximum << ", but was given '" << text << '\'' << std::endl;
        exit(1);
    }
}

// Parses exactly n comma separated numbers for an option, or exits.
static void parseNumbers(const char* text, const char* option, unsigned int n, double* out) {
    std::stringstream stream{std::string(text)};
    std::string part;

    for (unsigned int k = 0; k < n; ++k) {
        char* end = NULL;

        if (!std::getline(stream, part, ',') || part.empty() ||
            (out[k] = std::strtod(part.c_str(), &end), *end != '\0') || !std::isfinite(out[k])) {
            std::cerr << "Option " << option << " expects " << n << " comma separated numbers" << std::endl;
            exit(1);
        }
    }

    if (std::getline(stream, part, ',')) {
        std::cerr << "Option " << option << " expects " << n << " comma separated numbers" << std::endl;
        exit(1);
    }
}

int main(int argc, char* argv[]) {
    // parse arguments
    if (argc < 2)
        showUsage(argv[0]);

    std::string tmp;
    std::stringstream lineStream;

    for (int i = 1; i < argc; ++i) {
        if (argv[i][0] != '-' || argv[i][1] == '\0') {
            std::cerr << "Unknown option: " << argv[i] << std::endl;
            showUsage(argv[0]);
            return 1;
        }

        const char option[3] = { '-', argv[i][1], '\0' };

        switch(argv[i][1]) {
            case 'a' :
                anti = true;
                break;

            case 's' :
                save = true;
                saveFileName = std::string(nextArgument(argc, argv, i, option));
                break;

            case 'l' :
                load = true;
                loadFileName = std::string(nextArgument(argc, argv, i, option));
                break;

            case 'n' :
                writeCsv = false;
                break;

            case 'f' :
                formulaArg = nextArgument(argc, argv, i, option);
                break;

            case 'j' : {
                double v[2];
                parseNumbers(nextArgument(argc, argv, i, option), option, 2, v);
                julia = true;
                juliaReal = v[0];
                juliaImag = v[1];
                break;
            }

            case 'b' : {
                double v[1];
                parseNumbers(nextArgument(argc, argv, i, option), option, 1, v);
                if (!(v[0] > 0.0)) {
                    std::cerr << "Option -b expects a positive radius" << std::endl;
                    return 1;
                }
                bailout = v[0];
                break;
            }

            case 'k' :
                minEscape = (unsigned int)parseUnsigned(nextArgument(argc, argv, i, option), option, 0, std::numeric_limits<unsigned int>::max());
                break;

            case 'S' :
                samplesSide = (unsigned int)parseUnsigned(nextArgument(argc, argv, i, option), option, 1, 256);
                break;

            case 'v' : {
                double v[3];
                parseNumbers(nextArgument(argc, argv, i, option), option, 3, v);
                if (!(v[2] > 0.0)) {
                    std::cerr << "Option -v expects CENTRE_RE,CENTRE_IM,SPAN with a positive SPAN" << std::endl;
                    return 1;
                }
                REAL_DIFF = v[2];
                MIN = { v[0] - v[2] / 2.0, v[1] - v[2] / 2.0 };
                viewGiven = true;
                break;
            }

            case '4' :
                alpha = true;
                break;

            case 'o' :
                // Once chose OpenCL over the cpu path. OpenCL is now the only
                // path, so this is accepted and does nothing, for the sake of
                // existing scripts.
                break;

            case 'g' : {
                const char* value = nextArgument(argc, argv, i, option);

                if (std::string(value) == "list")
                    return listDevices();

                deviceIndex = (int)parseUnsigned(value, option, 0, 1024);
                break;
            }

            case 'w' :
                windowWidth = (unsigned int)parseUnsigned(nextArgument(argc, argv, i, option), option, 1, 100000);
                break;

            case 'i' :
                iterations = (unsigned int)parseUnsigned(nextArgument(argc, argv, i, option), option, 1, std::numeric_limits<unsigned int>::max());
                break;

            case 'm' :
                iterationsMax = (unsigned int)parseUnsigned(nextArgument(argc, argv, i, option), option, 1, std::numeric_limits<unsigned int>::max());
                break;

            case 'c' :
                lineStream = std::stringstream(std::string(nextArgument(argc, argv, i, option)));

                if (!std::getline(lineStream, tmp, ',')) {
                    std::cerr << "Option -c expects COLOUR_R,COLOUR_G,COLOUR_B" << std::endl;
                    return 1;
                }
                colourR = (unsigned char)parseUnsigned(tmp.c_str(), "-c", 0, 255);

                if (!std::getline(lineStream, tmp, ',')) {
                    std::cerr << "Option -c expects COLOUR_R,COLOUR_G,COLOUR_B" << std::endl;
                    return 1;
                }
                colourG = (unsigned char)parseUnsigned(tmp.c_str(), "-c", 0, 255);

                if (!std::getline(lineStream, tmp, ',')) {
                    std::cerr << "Option -c expects COLOUR_R,COLOUR_G,COLOUR_B" << std::endl;
                    return 1;
                }
                colourB = (unsigned char)parseUnsigned(tmp.c_str(), "-c", 0, 255);
                break;

            case 'p' : {
                const std::string arg = nextArgument(argc, argv, i, option);
                std::string error;

                if (arg == "list") {
                    std::cout << "Palettes for -p:\n" << gradientList();
                    return 0;
                }
                Gradient palette;
                if (!resolveGradient(arg, palette, error)) {
                    std::cerr << "Option -p: " << error << std::endl;
                    return 1;
                }
                palettes.push_back(palette);
                break;
            }

            case 'B' : {
                // SCHEME or SCHEME:E1,E2, the escape times splitting the
                // three bands.
                std::string arg = nextArgument(argc, argv, i, option);
                std::string error;

                if (arg == "list") {
                    std::cout << "Band schemes for -B:\n" << bandSchemeList();
                    return 0;
                }

                const size_t colon = arg.rfind(':');
                if (colon != std::string::npos) {
                    double edges[2];
                    parseNumbers(arg.substr(colon + 1).c_str(), "-B", 2, edges);
                    if (edges[0] < 1 || edges[1] <= edges[0] || edges[1] > 4.0e9) {
                        std::cerr << "Option -B expects escape times 1 <= E1 < E2" << std::endl;
                        return 1;
                    }
                    bandEdges[0] = (unsigned int)edges[0];
                    bandEdges[1] = (unsigned int)edges[1];
                    arg = arg.substr(0, colon);
                }

                BandScheme scheme;
                if (!resolveBandScheme(arg, scheme, error)) {
                    std::cerr << "Option -B: " << error << std::endl;
                    return 1;
                }
                bandSchemesWanted.push_back(scheme);
                useBands = true;
                break;
            }

            case 'T' : {
                double values[3];
                parseNumbers(nextArgument(argc, argv, i, option), "-T", 3, values);
                if (values[0] < 0 || values[1] <= values[0] || values[1] > 100 || values[2] <= 0) {
                    std::cerr << "Option -T expects BLACK,WHITE,GAMMA with 0 <= BLACK < WHITE <= 100 and GAMMA > 0" << std::endl;
                    return 1;
                }
                tone.blackPercentile = values[0];
                tone.whitePercentile = values[1];
                tone.gamma = values[2];
                toneGiven = true;
                break;
            }

            case 'r' : {
                // One block size, or several: the first names the files as
                // usual, the rest add _<width>px.
                std::stringstream sizes(nextArgument(argc, argv, i, option));
                std::string size;
                blocks.clear();
                while (std::getline(sizes, size, ','))
                    blocks.push_back((unsigned int)parseUnsigned(size.c_str(), option, 1, 1024));
                if (blocks.empty()) {
                    std::cerr << "Option -r expects BLOCK[,BLOCK...]" << std::endl;
                    return 1;
                }
                tone.block = blocks[0];
                break;
            }

            case 'F' : {
                const std::string format = nextArgument(argc, argv, i, option);
                if (format == "tiff" || format == "tif")
                    tiffOutput = true;
                else if (format == "png")
                    tiffOutput = false;
                else {
                    std::cerr << "Option -F expects tiff or png" << std::endl;
                    return 1;
                }
                break;
            }

            case 'R' :
                writeCounts = true;
                break;

            case 'N' : {
                const std::string mix = nextArgument(argc, argv, i, option);
                if (mix == "add")
                    bandMix = BandMix::Add;
                else if (mix == "hue")
                    bandMix = BandMix::Hue;
                else if (mix == "hue-level")
                    bandMix = BandMix::HueLevel;
                else {
                    std::cerr << "Option -N expects add, hue or hue-level" << std::endl;
                    return 1;
                }
                break;
            }

            case 'U' : {
                const std::string which = nextArgument(argc, argv, i, option);
                paletteBands = 0;
                for (char ch : which) {
                    if (ch < '1' || ch > '3') {
                        std::cerr << "Option -U expects band numbers 1 (quick), 2 (middle) and 3 (slow), e.g. -U 3 or -U 23" << std::endl;
                        return 1;
                    }
                    paletteBands |= 1u << (ch - '1');
                }
                if (paletteBands == 0) {
                    std::cerr << "Option -U expects at least one band" << std::endl;
                    return 1;
                }
                break;
            }

            case 't' :
                // Set the cpu path's thread count, and the cpu path is gone.
                nextArgument(argc, argv, i, option);
                std::cerr << "Note: -t is ignored; the render runs on the OpenCL device (see -g)" << std::endl;
                break;

            case 'h' :
                showUsage(argv[0]);
                return -1;

            default :
                printf("Unknown option: %s\n", argv[i]);
                showUsage(argv[0]);
                return 1;
        }
    }

    std::string formulaExpression;
    bool formulaBuiltin = true;

    if (!resolveFormula(formulaArg, formulaExpression, formulaBuiltin)) {
        std::cerr << "Option -f: \"" << formulaArg << "\" is not a valid preset; multibrot needs a power from 2 to 64, as in multibrot3" << std::endl;
        return 1;
    }

    // Every recorded point of every orbit lies within the escape radius, so
    // the default view is the square around that disc, centred on 0.
    //
    // The mandelbrot used to be framed on -0.75 with span 3.5: the centre of
    // the mandelbrot *set*, not of its buddhabrot. Once orbits are followed
    // until they escape rather than until they leave the view, the
    // buddhabrot fills the disc -- 99.9% of visits within real -1.94 to 1.91
    // and imaginary +-1.91 -- and that framing cut off 5.5% of them, most of
    // it to the right of re = 1.
    if (!toneGiven) {
        const unsigned int block = tone.block;
        bandsTone = bandTone();
        bandsTone.block = block;
    } else {
        bandsTone = tone;
    }

    if (paletteBands && !useBands && !(load && loadingTiff())) {
        std::cerr << "-U picks bands for -p, so it needs -B, or a loaded NAME_counts.tif of a -B render" << std::endl;
        return 1;
    }

    if (useBands) {
        if (load && !loadingTiff()) {
            std::cerr << "-B renders three escape-time bands, so it cannot recolour a loaded csv; use -p, or load\n"
                         "the NAME_counts.tif of a -B render saved with -R" << std::endl;
            return 1;
        }
        if (anti) {
            std::cerr << "-B splits escaping orbits by escape time, which an anti-buddhabrot has none of" << std::endl;
            return 1;
        }
        if (minEscape > 0) {
            std::cerr << "-B sets its own escape-time bands, so it cannot be combined with -k" << std::endl;
            return 1;
        }
        // Default edges at a hundredth and a tenth of the iterations: 50 and
        // 500 for -i 5000, the classic nebulabrot split.
        if (bandEdges[0] == 0) {
            bandEdges[0] = std::max(1u, iterations / 100);
            bandEdges[1] = std::max(bandEdges[0] + 1, iterations / 10);
        }
        if (bandEdges[1] >= iterations) {
            std::cerr << "-B band edges " << bandEdges[0] << ',' << bandEdges[1] << " must be below -i " << iterations << std::endl;
            return 1;
        }
    }

    if (!viewGiven) {
        REAL_DIFF = 2.0 * bailout;
        MIN = { -bailout, -bailout };
    }

    // print what buddhabrot will be generated
    std::string saveLoc = save ? saveFileName.c_str() : "N/A";
    std::cout << std::endl << std::string(load ? "Loading " : "Generating ") + std::string(anti ? "anti-" : "") + "buddhabrot with arguments :" << std::endl;
    printf("\twindow size\t\t %d x %d\n", windowWidth, windowWidth);
    printf("\titerations\t\t %d\n", iterations);
    for (const BandScheme& b : bandSchemesWanted)
        if (load)
            printf("\tcolouring\t\t nebulabrot bands %s, escape times as saved\n", b.name.c_str());
        else
            printf("\tcolouring\t\t nebulabrot bands %s, escape times 1-%u, %u-%u, %u-%u\n", b.name.c_str(),
                   bandEdges[0], bandEdges[0], bandEdges[1], bandEdges[1], iterations);
    for (const Gradient& g : palettes)
        printf("\tcolouring\t\t palette %s\n", g.name.c_str());
    if (palettes.empty() && !useBands)
        printf("\tcolour\t\t\t (%d, %d, %d)\n", colourR, colourG, colourB);
    if (useBands)
        printf("\tband mix\t\t %s\n", bandMix == BandMix::Hue ? "hue (brightness from the total, hue from band shares)"
               : bandMix == BandMix::HueLevel ? "hue-level (brightness from the total, hue from levelled bands)" : "add");
    if (paletteBands && !palettes.empty())
        printf("\tpalettes colour\t\t band%s %s%s%s\n", (paletteBands & (paletteBands - 1)) ? "s" : "",
               paletteBands & 1 ? "1 " : "", paletteBands & 2 ? "2 " : "", paletteBands & 4 ? "3" : "");
    if (!palettes.empty())
        printf("\ttone\t\t\t black %g%%, white %g%%, gamma %g, %ux%u cells per pixel\n",
               tone.blackPercentile, tone.whitePercentile, tone.gamma, tone.block, tone.block);
    if (useBands)
        printf("\tbands tone\t\t black %g%%, white %g%%, gamma %g, %ux%u cells per pixel\n",
               bandsTone.blackPercentile, bandsTone.whitePercentile, bandsTone.gamma, bandsTone.block, bandsTone.block);
    const char* ext = tiffOutput && (!palettes.empty() || useBands) ? "tif" : "png";
    if (writeCsv)
        printf("\tsave to\t\t\t %s.%s and %s.csv\n", saveLoc.c_str(), ext, saveLoc.c_str());
    else
        printf("\tsave to\t\t\t %s.%s (csv suppressed by -n)\n", saveLoc.c_str(), ext);
    if (std::string(ext) == "tif")
        printf("\tformat\t\t\t 16-bit tiled pyramidal tiff%s\n", writeCounts ? ", plus 32-bit counts" : "");
    else if (writeCounts)
        printf("\tcounts\t\t\t %s_counts.tif, 32-bit\n", saveLoc.c_str());
    printf("\tpng with alpha\t\t %s\n", save ? alpha ? "true" : "false" : "N/A");
    if (!load) {
        printf("\tformula\t\t\t %s\n", formulaBuiltin ? "z^2 + c" : formulaExpression.c_str());
        if (julia)
            printf("\tjulia c\t\t\t %.17g %+.17gi\n", juliaReal, juliaImag);
        printf("\tview\t\t\t centre %.17Lg %+.17Lgi, span %.17Lg\n", MIN.first + REAL_DIFF / 2, MIN.second + REAL_DIFF / 2, REAL_DIFF);
        if (bailout != 2.0)
            printf("\tbailout radius\t\t %g\n", bailout);
        if (minEscape > 0)
            printf("\tminimum escape\t\t %u iterations\n", minEscape);
        if (samplesSide > 1)
            printf("\tsamples per cell\t %u (%ux%u stratified)\n", samplesSide * samplesSide, samplesSide, samplesSide);
    }

    std::cout << std::endl;

    // calculate buddhabrot
    long double cellImageWidth = (GL_CANVAS_MAX_X - GL_CANVAS_MIN_X) / double(windowWidth);
    long double cellRealWidth = REAL_DIFF / windowWidth;

    if (load && loadingTiff()) {
        unsigned int width = 0;
        std::vector<unsigned int*> channels;
        std::string error;

        if (!readCountsTiff(loadFileName, width, channels, error)) {
            std::cerr << "Error: cannot load " << loadFileName << ": " << error << std::endl;
            return 1;
        }
        if (useBands && channels.size() != 3) {
            std::cerr << "Error: -B needs the three bands of a -B render, and " << loadFileName << " holds one channel" << std::endl;
            for (unsigned int* c : channels)
                delete[] c;
            return 1;
        }

        const unsigned long long cells = (unsigned long long)width * width;
        if (channels.size() == 3) {
            // The bands, and their sum for -p and the csv, as a render makes them.
            for (int b = 0; b < 3; ++b)
                g_bandCells[b] = channels[b];
            g_cellsGPU = new unsigned int[cells];
            for (unsigned long long c = 0; c < cells; ++c) {
                const unsigned long long sum = (unsigned long long)g_bandCells[0][c] + g_bandCells[1][c] + g_bandCells[2][c];
                g_cellsGPU[c] = sum > 0xFFFFFFFFULL ? 0xFFFFFFFFU : (unsigned int)sum;
            }
        } else {
            g_cellsGPU = channels[0];
        }

        if (width != windowWidth) {
            std::cout << "Note: " << loadFileName << " holds a " << width << " x " << width
                      << " fractal, using that instead of the requested " << windowWidth << std::endl;
            windowWidth = width;
            cellImageWidth = (GL_CANVAS_MAX_X - GL_CANVAS_MIN_X) / double(windowWidth);
            cellRealWidth = REAL_DIFF / windowWidth;
        }

        for (unsigned long long c = 0; c < cells; ++c)
            g_maxCount = std::max(g_maxCount, g_cellsGPU[c]);

        std::cout << "Loaded fractal" << (channels.size() == 3 ? " and its three bands" : "") << std::endl;
    } else if (load) {
        CSVReader csv(loadFileName, windowWidth);
        g_cellsGPU = csv.read();

        if (g_cellsGPU == NULL)
            return 1;

        // The width comes from the file, not from -w. Previously read() only
        // updated its own member and main carried on using windowWidth, so a
        // mismatched -w walked off the end of the array it had just been
        // handed.
        if (csv.getCellsPerRow() != windowWidth) {
            std::cout << "Note: " << loadFileName << " holds a " << csv.getCellsPerRow()
                      << " x " << csv.getCellsPerRow() << " fractal, using that instead of the requested "
                      << windowWidth << std::endl;

            windowWidth = csv.getCellsPerRow();
            cellImageWidth = (GL_CANVAS_MAX_X - GL_CANVAS_MIN_X) / double(windowWidth);
            cellRealWidth = REAL_DIFF / windowWidth;
        }

        for (unsigned int i = 0; i < windowWidth; ++i) {
            for (unsigned int j = 0; j < windowWidth; ++j)
                g_maxCount = std::max(g_maxCount, g_cellsGPU[i * windowWidth + j]);
        }

        std::cout << "Loaded fractal" << std::endl;
    } else {
        setDeviceIndex(deviceIndex);
        setFractal(formulaExpression, julia, juliaReal, juliaImag, bailout);
        setSamplesPerCellSide(samplesSide);
        if (useBands) {
            // Three renders of disjoint escape-time bands. Together they count
            // every escaping orbit exactly once, so their sum is the plain
            // render, which is what the csv gets.
            const unsigned int lows[3] = { 0, bandEdges[0], bandEdges[1] };
            const unsigned int highs[3] = { bandEdges[0], bandEdges[1], iterations };
            const unsigned long long cells = (unsigned long long)windowWidth * windowWidth;

            for (int b = 0; b < 3; ++b) {
                std::cout << std::endl << "Band " << b + 1 << " of 3: orbits escaping in " << (lows[b] ? lows[b] : 1)
                          << " to " << highs[b] << " iterations" << std::endl;

                unsigned int bandIterations = highs[b];
                unsigned int bandIterationsMax = iterationsMax;
                unsigned int bandMax = 0;

                setMinEscapeIterations(lows[b]);
                calculateCells(&g_bandCells[b], &bandMax, &bandIterations, &windowWidth, &MIN, &cellRealWidth, &anti, &bandIterationsMax);
            }

            g_cellsGPU = new unsigned int[cells];
            for (unsigned long long c = 0; c < cells; ++c) {
                const unsigned long long sum = (unsigned long long)g_bandCells[0][c] + g_bandCells[1][c] + g_bandCells[2][c];
                g_cellsGPU[c] = sum > 0xFFFFFFFFULL ? 0xFFFFFFFFU : (unsigned int)sum;
                g_maxCount = std::max(g_maxCount, g_cellsGPU[c]);
            }
        } else {
            setMinEscapeIterations(minEscape);
            calculateCells(&g_cellsGPU, &g_maxCount, &iterations, &windowWidth, &MIN, &cellRealWidth, &anti, &iterationsMax);
        }

        std::cout << "Calculated fractal" << std::endl;
    }

    std::cout << "Max count := " << g_maxCount << std::endl;

    int status = 0;

    // display buddhabrot
#if USE_OPENGL
    if (!save) {
        glutInit(&argc, argv);
        glutInitWindowSize(windowWidth, windowWidth);
        glutInitDisplayMode(GLUT_RGBA);
        glutCreateWindow("Buddhabrot");

        glutDisplayFunc(displayCallback);

        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);

        glutMainLoop();
    } else {
#endif
        CSVReader csv(saveFileName + ".csv", windowWidth);

        if (paletteBands && !(g_bandCells[0] && g_bandCells[1] && g_bandCells[2])) {
            std::cerr << "Error: -U needs bands, and " << loadFileName << " holds one channel" << std::endl;
            return 1;
        }

        const size_t looks = palettes.size() + bandSchemesWanted.size();

        // A custom look's name is its colour list, which makes a poor file
        // name, so those are numbered instead.
        unsigned int customs = 0;
        auto lookFile = [&](const std::string& kind, const std::string& name, const std::string& description) {
            if (looks <= 1)
                return saveFileName;
            const std::string tag = description == "custom" ? kind + "custom" + std::to_string(++customs) : kind + name;
            return saveFileName + "_" + tag;
        };

        // Every look at every size is its own file, and encoding one at full
        // size takes minutes, so they are written in parallel. They only read
        // the counts. Tiffs share a zoom pyramid of the counts per size, built
        // before that size's looks and freed after.
        const std::vector<const unsigned int*> bands = { g_bandCells[0], g_bandCells[1], g_bandCells[2] };
        const size_t parallel = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));

        auto runJobs = [&](std::vector<std::function<int()>>& jobs) {
            for (size_t start = 0; start < jobs.size(); start += parallel) {
                std::vector<std::future<int>> running;
                for (size_t j = start; j < jobs.size() && j < start + parallel; ++j)
                    running.push_back(std::async(std::launch::async, jobs[j]));
                for (std::future<int>& r : running)
                    status |= r.get();
            }
        };

        if (writeCounts) {
            std::vector<const unsigned int*> arrays = { g_cellsGPU };
            if (useBands)
                arrays = bands;
            status |= writeCountsTiff(saveFileName + "_counts.tif", arrays, windowWidth);
        }

        std::vector<std::function<int()>> jobs;

        for (size_t k = 0; k < blocks.size() && looks > 0; ++k) {
            const unsigned int block = blocks[k];
            const std::string suffix = k == 0 ? std::string() : "_" + std::to_string(windowWidth / block) + "px";
            const std::string ext = tiffOutput ? ".tif" : ".png";
            customs = 0;

            const bool haveBands = g_bandCells[0] && g_bandCells[1] && g_bandCells[2];
            const bool hue = useBands && bandMix != BandMix::Add;

            std::unique_ptr<CountPyramid> total;
            std::vector<std::unique_ptr<CountPyramid>> bandPyramids;
            std::vector<const CountPyramid*> bandPtrs;
            if (tiffOutput) {
                // Every band for -B; for -U alone, only the bands it picks
                // (the rest stay NULL), as each costs a third of the counts.
                if (useBands || (paletteBands && haveBands))
                    for (int b = 0; b < 3; ++b) {
                        const bool needed = useBands || (paletteBands & (1u << b));
                        bandPyramids.emplace_back(needed ? new CountPyramid(bands[b], windowWidth, block) : NULL);
                        bandPtrs.push_back(bandPyramids.back().get());
                    }
                // At a block size above 1 the total's level 0 is block sums
                // too, so it is only derived from the bands at full size.
                if ((!palettes.empty() && !paletteBands) || hue)
                    total.reset(useBands && block == 1 ? new CountPyramid(g_cellsGPU, windowWidth, bandPtrs)
                                                       : new CountPyramid(g_cellsGPU, windowWidth, block));
            }

            if (useBands)
                for (const BandScheme& b : bandSchemesWanted) {
                    // The hue mix's brightness is a palette's, so it takes the
                    // palette tone.
                    Tone t = hue ? tone : bandsTone;
                    t.block = block;
                    const std::string file = lookFile("bands_", b.name, b.description) + suffix + ext;
                    const unsigned int* cells = g_cellsGPU;
                    const CountPyramid* totalPtr = total.get();
                    const BandMix mix = bandMix;
                    if (tiffOutput)
                        jobs.push_back([=]() { return writeBandsTiff(file, bandPtrs, totalPtr, bands, cells, windowWidth, b, t, mix); });
                    else
                        jobs.push_back([=]() { return writeBandsPng(file, bands, cells, windowWidth, b, t, mix); });
                }

            // -U: the palettes colour the chosen bands' sum. One band is used
            // as it is; several are added into a new array.
            const unsigned int* paletteCells = g_cellsGPU;
            const CountPyramid* palettePyramid = total.get();
            std::unique_ptr<CountPyramid> subsetPyramid;
            if (paletteBands && !palettes.empty()) {
                int only = -1, n = 0;
                for (int b = 0; b < 3; ++b)
                    if (paletteBands & (1u << b)) {
                        only = b;
                        ++n;
                    }
                if (n == 1) {
                    paletteCells = bands[only];
                    if (tiffOutput)
                        palettePyramid = bandPtrs[only];
                } else {
                    if (!g_paletteSubset) {
                        const unsigned long long cells = (unsigned long long)windowWidth * windowWidth;
                        g_paletteSubset = new unsigned int[cells];
                        for (unsigned long long c = 0; c < cells; ++c) {
                            unsigned long long sum = 0;
                            for (int b = 0; b < 3; ++b)
                                if (paletteBands & (1u << b))
                                    sum += bands[b][c];
                            g_paletteSubset[c] = sum > 0xFFFFFFFFULL ? 0xFFFFFFFFU : (unsigned int)sum;
                        }
                    }
                    paletteCells = g_paletteSubset;
                    if (tiffOutput) {
                        subsetPyramid.reset(new CountPyramid(g_paletteSubset, windowWidth, block));
                        palettePyramid = subsetPyramid.get();
                    }
                }
            }

            for (const Gradient& g : palettes) {
                Tone t = tone;
                t.block = block;
                const std::string file = lookFile("", g.name, g.description) + suffix + ext;
                const unsigned int* cells = paletteCells;
                const CountPyramid* pyramid = palettePyramid;
                if (tiffOutput)
                    jobs.push_back([=]() { return writeGradientTiff(file, *pyramid, cells, windowWidth, g, t); });
                else
                    jobs.push_back([=]() { return writeGradientPng(file, cells, windowWidth, g, t); });
            }

            runJobs(jobs);
            jobs.clear();
        }

        if (looks == 0) {
            PNGWriter picture(saveFileName + ".png", windowWidth, windowWidth, colourR, colourG, colourB, g_maxCount, alpha);
            status |= picture.write(g_cellsGPU);
        }

        if (writeCsv)
            status |= csv.write(g_cellsGPU, &MIN, cellRealWidth);
#if USE_OPENGL
    }
#endif

    delete[] g_cellsGPU;
    g_cellsGPU = NULL;

    for (int b = 0; b < 3; ++b)
        delete[] g_bandCells[b];
    delete[] g_paletteSubset;

    return status;
}

#if USE_OPENGL
static void displayCallback() {
    glClear(GL_COLOR_BUFFER_BIT);

    long double cellRealWidth = REAL_DIFF / windowWidth;
    long double cellImageWidth = (GL_CANVAS_MAX_X - GL_CANVAS_MIN_X) / double(windowWidth);

    for (unsigned int i = 0; i < windowWidth; ++i) {
        for (unsigned int j = 0; j < windowWidth; ++j) {
            const Real realx = cellRealPart(i, windowWidth, (Real)MIN.first, (Real)cellRealWidth);
            const Real realy = cellImagPart(j, (Real)MIN.second, (Real)cellRealWidth);

            long double imagex = std::fabs(((MIN.first - realx) / cellRealWidth) * cellImageWidth) + IMAGE_MIN.first;
            long double imagey = std::fabs(((MIN.second - realy) / cellRealWidth) * cellImageWidth) + IMAGE_MIN.second;

            const double brightness = cellBrightness((double)g_cellsGPU[i * windowWidth + j], (double)g_maxCount);
            glColor4f(colourR / 255.0f, colourG / 255.0f, colourB / 255.0f, (GLfloat)brightness);
            glRectd(imagey, imagex, imagey + cellImageWidth, imagex + cellImageWidth); // x and y flipped to render it vertically
        }
    }

    glFlush();
}
#endif

static void showUsage(std::string name) {
    std::cerr << "Usage: " << name << " <option(s)>\n"
        << "Options:\n"
        << "\t-h\n\t\t Show this help message\n\n"
        << "\t-a\n\t\t Generate an anti-buddhabrot\n\t\t defaults to false\n\n"
        << "\t-g DEVICE\n\t\t The OpenCL device to render on, by number; -g list shows them.\n\t\t Without a GPU, an OpenCL CPU runtime such as PoCL renders on\n\t\t the processor\n\t\t defaults to the best: a discrete GPU, then integrated, then CPU\n\n"
        << "\t-4\n\t\t Generate png with alpha based-brightness; viewer dependant\n\t\t defaults to false\n\n"
        << "\t-n\n\t\t Do not write the csv, only the png. The csv holds one line per\n\t\t cell, so a large -w makes it far larger than the image: a\n\t\t 48973 wide render writes around 50 GB of it\n\t\t defaults to writing it\n\n"
#if USE_OPENGL
        << "\t-s FILE_NAME\n\t\t Saves buddhabrot as a png and csv to the specified\n\t\t (FILE_NAME + '.png'/'.csv')\n\t\t defaults to not save\n\n"
#else
        << "\t-s FILE_NAME\n\t\t Saves buddhabrot as a png and csv to the specified\n\t\t (FILE_NAME + '.png'/'.csv')\n\t\t defaults to 'buddhabrot'\n\n"
#endif
        << "\t-l FILE_NAME\n\t\t Loads buddhabrot from specified plaintext file. The width is\n\t\t taken from the file itself, as sqrt(lines in FILE_NAME - 1).\n\t\t A NAME_counts.tif saved with -R loads too, and one from a -B\n\t\t render brings its bands, so -B and -p both recolour it\n\t\t defaults to not load\n\n"
        << "\t-w WINDOW_WIDTH\n\t\t Specify the width and pixels of the window and buddhabrot\n\t\t defaults to 501\n\n"
        << "\t-i ITERATIONS\n\t\t Specify the number of iterations to be performed on each point\n\t\t defaults to 500\n\n"
        << "\t-m ITERATIONS_MAX\n\t\t Specify the number of iterations per group to be ran by the\n\t\t GPU. Important as prevents hanging GPU for larger ITERATIONS\n\t\t values. WINDOW_WIDTH is the largest influence of how large the\n\t\t ITERATION_MAX value can be. e.g 2001 can run at around 50000\n\t\t per group and 4501 at around 10000\n\t\t defaults to use estimation for maximum\n\n"
        << "\t-f FORMULA\n\t\t What to iterate. A preset name:\n"
        << formulaPresetList()
        << "\t\t   multibrotN    z^N + c, for N from 2 to 64\n"
        << "\t\t or an OpenCL C expression in the complex z and c giving the\n\t\t next z, e.g \"cpow(z, 3) + c\" or \"csqr(fabs(z)) + c\".\n"
        << "\t\t Complex values are (re, im) two-vectors: +, - and fabs work\n\t\t per component, and there are cmul cdiv csqr crecip conj cpow\n\t\t (integer power) cpowr (real power) cexp clog csin ccos csinh\n\t\t ccosh cscale cabs2 cmod carg, CPLX(re, im) and I\n\t\t defaults to mandelbrot\n\n"
        << "\t-j C_RE,C_IM\n\t\t Render the julia set's buddhabrot for the fixed c given: orbits\n\t\t start at each sample instead. Works with any -f. Without -v the\n\t\t view is the square around the escape disc as usual\n\t\t defaults to off\n\n"
        << "\t-v CENTRE_RE,CENTRE_IM,SPAN\n\t\t The square of the complex plane rendered. -0.75,0,3.5 is the\n\t\t classic mandelbrot framing, which crops the buddhabrot's edges\n\t\t defaults to the square around the escape disc, 0,0,2*RADIUS\n\n"
        << "\t-b RADIUS\n\t\t Escape radius: an orbit is followed until |z| passes it.\n\t\t Formulas such as csin(z) * c want a larger one\n\t\t defaults to 2\n\n"
        << "\t-k MIN_ITERATIONS\n\t\t Count an orbit only if it took at least MIN_ITERATIONS to escape.\n\t\t Removes the haze of orbits that escape at once and leaves the\n\t\t structure traced by slow ones -- what makes a julia set's shape\n\t\t visible. With -i it selects a band of escape times, as used for\n\t\t nebulabrot colouring\n\t\t defaults to 0, every escaping orbit\n\n"
        << "\t-S SIDE\n\t\t Sample each cell SIDE x SIDE times, stratified and jittered, all\n\t\t binned at the same resolution: SIDE^2 times the compute, the same\n\t\t memory, and the noise falls as 1/SIDE\n\t\t defaults to 1\n\n"
        << "\t-c COLOUR_R,COLOUR_G,COLOUR_B\n\t\t Specify the render's colour\n\t\t defaults to 0,0,255\n\n"
        << "\t-p PALETTE\n\t\t Colour through a gradient instead of -c, with automatic levels\n\t\t (see -T). A name, \"list\", or hex colours from dark to light,\n\t\t e.g. -p 000000,402080,ff60a0,ffffff. Repeat -p (and -B) for\n\t\t several looks from one render, saved as NAME_look.tif (see -F). Presets:\n" << gradientList() << "\n"
        << "\t-B SCHEME[:E1,E2]\n\t\t Nebulabrot: render three times, counting orbits that escape in\n\t\t 1-E1, E1-E2 and E2-i iterations, and add them in three colours.\n\t\t Costs about one extra render. SCHEME is a name, \"list\", or three\n\t\t hex colours quick/middle/slow, e.g. 2050ff/30ff60/ff4020.\n\t\t E1,E2 default to i/100,i/10. Schemes:\n" << bandSchemeList() << "\n"
        << "\t-T BLACK,WHITE,GAMMA\n\t\t Tone for -p and -B: the black and white points as percentiles of\n\t\t the lit pixels, then a gamma (above 1 darkens the midtones)\n\t\t defaults to 45,99.95,1.8 for -p and 60,99.95,2.2 for -B\n\n"
        << "\t-r BLOCK[,BLOCK...]\n\t\t For -p and -B: sum BLOCK x BLOCK cells into each pixel, a\n\t\t smoother picture BLOCK times smaller than -w. Several sizes write\n\t\t every look at each, the later ones named NAME_look_<width>px\n\t\t defaults to 1\n\n"
        << "\t-N MIX\n\t\t How -B combines its bands: add (each band levelled on its own and\n\t\t added in its colour, the classic look, best for julia sets) or hue\n\t\t (brightness from the total visits, hue from each band's share:\n\t\t keeps the structure where the bands overlap, as in the mandelbrot\n\t\t family at high -i). hue-level takes the hue from each band's\n\t\t levelled brightness instead, for fractals where one band holds\n\t\t nearly every visit and hue comes out one colour (burning ship).\n\t\t Both take -p's tone\n\t\t defaults to add\n\n"
        << "\t-U BANDS\n\t\t With -B, or a loaded counts tif of one: -p colours only these\n\t\t bands, 1 quick, 2 middle, 3 slow, e.g. -U 3. For julia sets the\n\t\t slow band traces the set where the total is all haze\n\t\t defaults to all three\n\n"
        << "\t-F FORMAT\n\t\t For -p and -B: tiff (16 bits per channel, lossless Deflate, tiled\n\t\t 512px with a zoom pyramid so big-image viewers open it at once) or\n\t\t png (8 bits per channel). Plain -c renders are always png\n\t\t defaults to tiff\n\n"
        << "\t-R\n\t\t Also save the raw visit counts as NAME_counts.tif, 32-bit greyscale\n\t\t (three channels with -B: quick, middle, slow), to colour again\n\t\t later without rendering\n\n"
        << "\t-o, -t NUM_THREADS\n\t\t Accepted and ignored: they chose and sized the cpu path, which\n\t\t has been replaced by OpenCL on any device (see -g)\n"
        << std::endl;
}
