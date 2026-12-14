//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#ifndef SRC_IO_RENDERING_HPP_
#define SRC_IO_RENDERING_HPP_

#include <string>
#include <vector>

// Colouring beyond the original single colour log curve (-c), which stays the
// default and is untouched (PNGWriter). Two kinds, both tables below, so a new
// look is one line in Rendering.cpp:
//
//   gradients (-p)  one render, its brightness mapped through a colour ramp
//   band schemes (-B) a nebulabrot: three renders of different escape-time
//                   bands, each in its own colour, added together

struct RGB { double r, g, b; };

struct Gradient {
    std::string name;
    std::string description;
    std::vector<RGB> stops;     // evenly spaced, first stop for empty cells
};

struct BandScheme {
    std::string name;
    std::string description;
    RGB colours[3];             // quick, middle and slow escaping orbits
};

// How counts become brightness: a log stretch between a black point and a
// white point, each a percentile of the lit pixels, then a gamma. Percentiles
// rather than fixed numbers so the same settings suit any size, sample count
// or fractal.
struct Tone {
    double blackPercentile = 45.0;
    double whitePercentile = 99.95;
    double gamma = 1.8;
    unsigned int block = 1;     // sum block x block cells into each pixel
};

// Bands want a harder black point: the slow bands are sparse, and at the
// gradient's default their stray visits light the whole set and the three
// colours wash out to white.
inline Tone bandTone() {
    Tone t;
    t.blackPercentile = 60.0;
    t.gamma = 2.2;
    return t;
}

const std::vector<Gradient>& gradientPresets();
const std::vector<BandScheme>& bandSchemes();

// A preset's name, or a custom ramp written as hex colours, e.g.
// 000000,ff3000,ffd040,ffffff. Returns false and fills error otherwise.
bool resolveGradient(const std::string& arg, Gradient& out, std::string& error);

// A scheme's name, or three hex colours separated by slashes,
// e.g. 2050ff/30ff60/ff4020.
bool resolveBandScheme(const std::string& arg, BandScheme& out, std::string& error);

std::string gradientList();
std::string bandSchemeList();

// counts is width x width; the png is width / block square.
int writeGradientPng(const std::string& fname, const unsigned int* counts, unsigned int width,
                     const Gradient& gradient, const Tone& tone);

// How the nebulabrot bands become one colour (-N).
//   Add: each band levelled on its own and added in its own colour, with a
//        soft shoulder so overlapping bands brighten instead of clipping.
//        The classic look; best where the bands occupy different places, as
//        in julia sets.
//   Hue: brightness from the total visits, levelled like a palette (so -T's
//        palette defaults), and hue from each band's share of them, pushed
//        apart from the image's average share so small differences show, the
//        brightest pixels easing towards white. Keeps the structure where
//        every band covers the same body and Add would wash it out, as in the
//        mandelbrot family at high iteration counts.
//   HueLevel: as Hue, but the hue comes from each band's own levelled
//        brightness (as Add levels them, with -B's default tone) rather than
//        from raw visit shares, so a band that is a small share everywhere
//        still shows where it is strong for itself. For fractals where one
//        band holds nearly all the visits and Hue comes out one colour, such
//        as the burning ship, celtic, perpendicular and heart.
enum class BandMix { Add, Hue, HueLevel };

int writeBandsPng(const std::string& fname, const std::vector<const unsigned int*>& bands,
                  const unsigned int* total, unsigned int width, const BandScheme& scheme, const Tone& tone,
                  BandMix mix);

// ---------------------------------------------------------------------------
// TIFF output: 16 bits per channel, tiled, with a zoom pyramid (TIFFStream)
// ---------------------------------------------------------------------------

// The visit counts at every zoom level of one output size. Level 0 is the
// counts summed over tone.block x tone.block cells, exactly what the png
// writers show; each further level averages 2 x 2 of the one before, so a
// zoomed-out view is the tone mapping of averaged counts rather than an
// average of already-mapped colours. Built once per size and shared, read
// only, by every look written at that size.
class CountPyramid {
public:
    CountPyramid(const unsigned int* counts, unsigned int width, unsigned int block);

    // The pyramid of counts that are the sum of parts' counts (the total of
    // the nebulabrot bands), with no levels of its own: averaging is linear,
    // so each zoomed-out level is the sum of the parts' levels. Saves a
    // quarter of the counts' memory over building it.
    CountPyramid(const unsigned int* counts, unsigned int width, const std::vector<const CountPyramid*>& parts);

    unsigned int levels() const { return (unsigned int)m_sizes.size(); }
    unsigned int size(unsigned int level) const { return m_sizes[level]; }
    double at(unsigned int level, unsigned int x, unsigned int y) const;

private:
    const unsigned int* m_counts;   // level 0 when block is 1
    unsigned int m_countsWidth;
    std::vector<float> m_base;      // level 0 when block is more than 1
    std::vector<std::vector<float>> m_levels; // levels 1 and up
    std::vector<unsigned int> m_sizes;
    std::vector<const CountPyramid*> m_parts;
};

int writeGradientTiff(const std::string& fname, const CountPyramid& pyramid, const unsigned int* counts,
                      unsigned int width, const Gradient& gradient, const Tone& tone);
int writeBandsTiff(const std::string& fname, const std::vector<const CountPyramid*>& pyramids,
                   const CountPyramid* totalPyramid, const std::vector<const unsigned int*>& bands,
                   const unsigned int* total, unsigned int width, const BandScheme& scheme, const Tone& tone,
                   BandMix mix);

// The raw visit counts as 32-bit unsigned greyscale, one channel per array
// (three for bands: quick, middle, slow), for re-colouring later without
// rendering again. Full size only, no pyramid.
int writeCountsTiff(const std::string& fname, const std::vector<const unsigned int*>& arrays, unsigned int width);

#endif // SRC_IO_RENDERING_HPP_
