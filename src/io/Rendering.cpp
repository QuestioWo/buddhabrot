//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#include "Rendering.hpp"
#include "PNGStream.hpp"
#include "TIFFStream.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>

namespace {

RGB hex(unsigned int v) { return RGB{ (double)((v >> 16) & 255), (double)((v >> 8) & 255), (double)(v & 255) }; }

} // namespace

// ---------------------------------------------------------------------------
// The presets. Add a line to either table and it is available by name, listed
// in the usage text and picked up by -p list / -B list.
// ---------------------------------------------------------------------------

const std::vector<Gradient>& gradientPresets() {
    static const std::vector<Gradient> presets = {
        { "nebula",   "black, indigo, magenta, amber, white",
          { hex(0x000000), hex(0x280a6e), hex(0xbe1ea0), hex(0xff963c), hex(0xfffaeb) } },
        { "heat",     "blackbody heatmap: black, deep red, orange, yellow, white",
          { hex(0x000000), hex(0x5a0a00), hex(0xc83200), hex(0xff9600), hex(0xffe664), hex(0xffffff) } },
        { "thermal",  "thermal camera: black, blue, cyan, green, yellow, red, white",
          { hex(0x000000), hex(0x10107a), hex(0x0a80d0), hex(0x20c060), hex(0xf0e020), hex(0xf03010), hex(0xffffff) } },
        { "inferno",  "perceptually even: black, purple, crimson, orange, pale yellow",
          { hex(0x000004), hex(0x420a68), hex(0x932667), hex(0xdd513a), hex(0xfca50a), hex(0xfcffa4) } },
        { "magma",    "perceptually even: black, violet, rose, peach, cream",
          { hex(0x000004), hex(0x3b0f70), hex(0x8c2981), hex(0xde4968), hex(0xfe9f6d), hex(0xfcfdbf) } },
        { "ice",      "black, navy, azure, cyan, white",
          { hex(0x000000), hex(0x0a1a40), hex(0x1e5aa0), hex(0x5ac8f0), hex(0xe6faff) } },
        { "gold",     "black, bronze, gold, cream",
          { hex(0x000000), hex(0x3a2000), hex(0xa06010), hex(0xf0c050), hex(0xfff8e0) } },
        { "sunset",   "black, plum, rose, coral, apricot, cream",
          { hex(0x000000), hex(0x2a0a3a), hex(0x8a1a5a), hex(0xe8503a), hex(0xffc070), hex(0xfff4e0) } },
        { "aurora",   "black, deep teal, green, mint, lilac",
          { hex(0x000000), hex(0x06283c), hex(0x0a8a6a), hex(0x7ae08a), hex(0xe0c8ff) } },
        { "grey",     "plain greyscale",
          { hex(0x000000), hex(0xffffff) } },
    };
    return presets;
}

const std::vector<BandScheme>& bandSchemes() {
    static const std::vector<BandScheme> schemes = {
        { "rgb",    "classic nebulabrot: blue quick, green middle, red slow",
          { hex(0x285aff), hex(0x28ff5a), hex(0xff3c28) } },
        { "cmy",    "cyan quick, magenta middle, yellow slow",
          { hex(0x00c8ff), hex(0xff00c8), hex(0xffdc00) } },
        { "fire",   "deep red quick, orange middle, pale yellow slow",
          { hex(0xa01408), hex(0xff7800), hex(0xffe68c) } },
        { "ice",    "indigo quick, azure middle, white slow",
          { hex(0x2828a0), hex(0x1ea0e6), hex(0xd2f5ff) } },
        { "aurora", "teal quick, violet middle, rose slow",
          { hex(0x14b478), hex(0x5a50ff), hex(0xff50b4) } },
    };
    return schemes;
}

// ---------------------------------------------------------------------------

static bool parseHexColour(const std::string& s, RGB& out) {
    std::string h = s;
    if (!h.empty() && h[0] == '#')
        h = h.substr(1);
    if (h.size() != 6 || h.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos)
        return false;
    out = hex((unsigned int)strtoul(h.c_str(), NULL, 16));
    return true;
}

bool resolveGradient(const std::string& arg, Gradient& out, std::string& error) {
    for (const Gradient& g : gradientPresets())
        if (g.name == arg) {
            out = g;
            return true;
        }

    Gradient custom;
    custom.name = arg;
    custom.description = "custom";
    std::stringstream stream(arg);
    std::string part;

    while (std::getline(stream, part, ',')) {
        RGB c;
        if (!parseHexColour(part, c)) {
            error = "'" + arg + "' is neither a palette (-p list) nor a list of hex colours such as 000000,ff3000,ffffff";
            return false;
        }
        custom.stops.push_back(c);
    }

    if (custom.stops.size() < 2) {
        error = "a custom palette needs at least two colours";
        return false;
    }

    out = custom;
    return true;
}

bool resolveBandScheme(const std::string& arg, BandScheme& out, std::string& error) {
    for (const BandScheme& s : bandSchemes())
        if (s.name == arg) {
            out = s;
            return true;
        }

    BandScheme custom;
    custom.name = arg;
    custom.description = "custom";
    std::stringstream stream(arg);
    std::string part;
    unsigned int n = 0;

    while (std::getline(stream, part, '/')) {
        if (n == 3 || !parseHexColour(part, custom.colours[n])) {
            error = "'" + arg + "' is neither a band scheme (-B list) nor three hex colours such as 2050ff/30ff60/ff4020";
            return false;
        }
        ++n;
    }

    if (n != 3) {
        error = "a custom band scheme needs exactly three colours, quick/middle/slow";
        return false;
    }

    out = custom;
    return true;
}

std::string gradientList() {
    std::string s;
    for (const Gradient& g : gradientPresets())
        s += "\t\t   " + g.name + std::string(g.name.size() < 10 ? 10 - g.name.size() : 1, ' ') + g.description + "\n";
    return s;
}

std::string bandSchemeList() {
    std::string s;
    for (const BandScheme& b : bandSchemes())
        s += "\t\t   " + b.name + std::string(b.name.size() < 10 ? 10 - b.name.size() : 1, ' ') + b.description + "\n";
    return s;
}

// ---------------------------------------------------------------------------
// Tone mapping
// ---------------------------------------------------------------------------

namespace {

// Pixel oy of the output: block x block cells summed.
void blockRow(const unsigned int* counts, unsigned int width, unsigned int block, unsigned int oy,
              std::vector<unsigned long long>& acc) {
    std::fill(acc.begin(), acc.end(), 0ULL);
    const unsigned int used = (unsigned int)acc.size() * block;

    for (unsigned int r = 0; r < block; ++r) {
        const unsigned int* src = counts + ((size_t)oy * block + r) * width;
        for (unsigned int x = 0; x < used; ++x)
            acc[x / block] += src[x];
    }
}

// Black and white points as logs, from percentiles of the lit pixels. The
// histogram is over log(count) in 1/256ths, which is finer than the stretch
// can show and covers any 64-bit sum in a few thousand bins.
struct Levels { double logBlack, logWhite; };

const int LOG_STEPS = 256;

Levels levelsFor(const unsigned int* counts, unsigned int width, const Tone& tone) {
    const unsigned int outW = width / tone.block;
    std::vector<unsigned long long> acc(outW), hist(64 * LOG_STEPS, 0);
    unsigned long long lit = 0;

    for (unsigned int oy = 0; oy < outW; ++oy) {
        blockRow(counts, width, tone.block, oy, acc);
        for (unsigned long long v : acc)
            if (v) {
                ++lit;
                ++hist[(size_t)(std::log((double)v) * LOG_STEPS)];
            }
    }

    Levels l = { 0.0, 1.0 };
    unsigned long long run = 0;
    bool blackSet = false;

    for (size_t b = 0; b < hist.size() && lit > 0; ++b) {
        run += hist[b];
        if (!blackSet && run >= lit * (tone.blackPercentile / 100.0)) {
            l.logBlack = (double)b / LOG_STEPS;
            blackSet = true;
        }
        if (run >= lit * (tone.whitePercentile / 100.0)) {
            l.logWhite = (double)(b + 1) / LOG_STEPS;
            break;
        }
    }

    if (l.logWhite <= l.logBlack)
        l.logWhite = l.logBlack + 1.0 / LOG_STEPS;

    return l;
}

// 0..1 brightness of a pixel.
inline double brightness(unsigned long long v, const Levels& l, double gamma) {
    if (!v)
        return 0.0;
    double t = (std::log((double)v) - l.logBlack) / (l.logWhite - l.logBlack);
    t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
    return std::pow(t, gamma);
}

inline unsigned char toByte(double v) {
    return v <= 0.0 ? 0 : v >= 255.0 ? 255 : (unsigned char)std::lround(v);
}

int report(const std::string& fname, bool ok) {
    if (!ok) {
        std::cout << "Error: failed to save fractal to " << fname << std::endl;
        return 1;
    }
    std::cout << "Saved fractal to " << fname << std::endl;
    return 0;
}

bool checkBlock(unsigned int width, const Tone& tone) {
    if (tone.block == 0 || width / tone.block == 0) {
        std::cout << "Error: -r " << tone.block << " leaves no pixels of a " << width << " wide render" << std::endl;
        return false;
    }
    return true;
}

} // namespace

namespace {

// -N hue: share stretch and highlight glow.
const double HUE_SPREAD = 2.0;
const double HUE_GLOW = 0.35;

struct HueSetup {
    Levels total;       // levels of the total visits, as for a palette
    double mean[3];     // each band's share of all visits in the image
    bool levelled;      // HueLevel: hue from per-band brightness instead
    Levels band[3];
    double bandGamma;
};

HueSetup hueSetup(const std::vector<const unsigned int*>& bands, const unsigned int* total, unsigned int width,
                  const Tone& tone, BandMix mix) {
    HueSetup h;
    h.total = levelsFor(total, width, tone);
    h.levelled = mix == BandMix::HueLevel;
    Tone bt = bandTone();
    bt.block = tone.block;
    h.bandGamma = bt.gamma;
    if (h.levelled)
        for (int b = 0; b < 3; ++b)
            h.band[b] = levelsFor(bands[b], width, bt);
    unsigned long long sums[3] = { 0, 0, 0 };
    for (size_t b = 0; b < 3; ++b)
        for (unsigned long long c = 0; c < (unsigned long long)width * width; ++c)
            sums[b] += bands[b][c];
    const double all = (double)(sums[0] + sums[1] + sums[2]);
    for (int b = 0; b < 3; ++b)
        h.mean[b] = all > 0.0 ? sums[b] / all : 1.0 / 3.0;
    return h;
}

// 0..255 colour of a pixel with total visits s split v[0..2] across the bands.
void hueColour(double s, const double v[3], const HueSetup& h, const BandScheme& scheme, double gamma, double out[3]) {
    out[0] = out[1] = out[2] = 0.0;
    if (s <= 0.0)
        return;

    double t = (std::log(s) - h.total.logBlack) / (h.total.logWhite - h.total.logBlack);
    t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
    const double L = std::pow(t, gamma);

    double share[3], sum = 0.0;
    bool levelled = h.levelled;
    double lev[3], all = 0.0;
    if (levelled) {
        // Each band's own brightness, as a share of the three. A pixel bright
        // enough overall can have every band below its own black point; it
        // takes its hue from the raw shares instead, so that it is never
        // dropped and brightness always follows the total.
        for (int b = 0; b < 3; ++b) {
            lev[b] = 0.0;
            if (v[b] > 0.0) {
                double u = (std::log(v[b]) - h.band[b].logBlack) / (h.band[b].logWhite - h.band[b].logBlack);
                u = u < 0.0 ? 0.0 : u > 1.0 ? 1.0 : u;
                lev[b] = std::pow(u, h.bandGamma);
            }
            all += lev[b];
        }
        levelled = all > 0.0;
    }
    if (levelled) {
        for (int b = 0; b < 3; ++b) {
            share[b] = std::max(0.0, 1.0 / 3.0 + (lev[b] / all - 1.0 / 3.0) * HUE_SPREAD);
            sum += share[b];
        }
    } else {
        for (int b = 0; b < 3; ++b) {
            share[b] = std::max(0.0, h.mean[b] + (v[b] / s - h.mean[b]) * HUE_SPREAD);
            sum += share[b];
        }
    }
    if (sum <= 0.0)
        return;

    double col[3] = { 0.0, 0.0, 0.0 };
    for (int b = 0; b < 3; ++b) {
        const RGB& c = scheme.colours[b];
        col[0] += c.r * share[b] / sum;
        col[1] += c.g * share[b] / sum;
        col[2] += c.b * share[b] / sum;
    }
    const double peak = std::max(col[0], std::max(col[1], col[2]));
    if (peak <= 0.0)
        return;

    for (int c = 0; c < 3; ++c) {
        const double o = L * col[c] / peak;                  // full-strength hue, 0..1
        out[c] = 255.0 * (o + (1.0 - o) * L * L * L * HUE_GLOW);
    }
}

} // namespace

int writeGradientPng(const std::string& fname, const unsigned int* counts, unsigned int width,
                     const Gradient& gradient, const Tone& tone) {
    if (!checkBlock(width, tone))
        return 1;

    const Levels levels = levelsFor(counts, width, tone);
    const unsigned int outW = width / tone.block;
    const size_t segments = gradient.stops.size() - 1;

    printf("%s: palette %s, black %.4g, white %.4g visits per pixel, gamma %g\n", fname.c_str(), gradient.name.c_str(),
           std::exp(levels.logBlack), std::exp(levels.logWhite), tone.gamma);

    PNGStream png(fname, outW, outW);
    std::vector<unsigned long long> acc(outW);
    std::vector<unsigned char> row((size_t)outW * 4, 255);

    for (unsigned int oy = 0; oy < outW && png.ok(); ++oy) {
        blockRow(counts, width, tone.block, oy, acc);

        for (unsigned int x = 0; x < outW; ++x) {
            const double t = brightness(acc[x], levels, tone.gamma) * segments;
            const size_t k = std::min((size_t)t, segments - 1);
            const double f = t - (double)k;
            const RGB& a = gradient.stops[k];
            const RGB& b = gradient.stops[k + 1];
            unsigned char* p = &row[(size_t)x * 4];

            p[0] = toByte(a.r + (b.r - a.r) * f);
            p[1] = toByte(a.g + (b.g - a.g) * f);
            p[2] = toByte(a.b + (b.b - a.b) * f);
        }

        png.writeRow(row.data());
    }

    return report(fname, png.finish());
}

int writeBandsPng(const std::string& fname, const std::vector<const unsigned int*>& bands,
                  const unsigned int* total, unsigned int width, const BandScheme& scheme, const Tone& tone,
                  BandMix mix) {
    if (!checkBlock(width, tone))
        return 1;

    const unsigned int outW = width / tone.block;
    std::vector<Levels> levels;

    if (mix != BandMix::Add) {
        const HueSetup h = hueSetup(bands, total, width, tone, mix);
        printf("%s: %s mix, black %.4g, white %.4g visits per pixel, band shares %.3f %.3f %.3f\n", fname.c_str(),
               h.levelled ? "hue-level" : "hue", std::exp(h.total.logBlack), std::exp(h.total.logWhite), h.mean[0], h.mean[1], h.mean[2]);

        PNGStream png(fname, outW, outW);
        std::vector<std::vector<unsigned long long>> acc(3, std::vector<unsigned long long>(outW));
        std::vector<unsigned char> row((size_t)outW * 4, 255);
        for (unsigned int oy = 0; oy < outW && png.ok(); ++oy) {
            for (int b = 0; b < 3; ++b)
                blockRow(bands[b], width, tone.block, oy, acc[b]);
            for (unsigned int x = 0; x < outW; ++x) {
                const double v[3] = { (double)acc[0][x], (double)acc[1][x], (double)acc[2][x] };
                double out[3];
                hueColour(v[0] + v[1] + v[2], v, h, scheme, tone.gamma, out);
                for (int c = 0; c < 3; ++c)
                    row[(size_t)x * 4 + c] = toByte(out[c]);
            }
            png.writeRow(row.data());
        }
        return report(fname, png.finish());
    }

    for (size_t b = 0; b < bands.size(); ++b) {
        levels.push_back(levelsFor(bands[b], width, tone));
        printf("%s: band %u, black %.4g, white %.4g visits per pixel\n", fname.c_str(), (unsigned int)b + 1,
               std::exp(levels.back().logBlack), std::exp(levels.back().logWhite));
    }

    PNGStream png(fname, outW, outW);
    std::vector<unsigned long long> acc(outW);
    std::vector<double> added((size_t)outW * 3);
    std::vector<unsigned char> row((size_t)outW * 4, 255);

    for (unsigned int oy = 0; oy < outW && png.ok(); ++oy) {
        std::fill(added.begin(), added.end(), 0.0);

        for (size_t b = 0; b < bands.size(); ++b) {
            const RGB& c = scheme.colours[b % 3];
            blockRow(bands[b], width, tone.block, oy, acc);

            for (unsigned int x = 0; x < outW; ++x) {
                const double t = brightness(acc[x], levels[b], tone.gamma);
                added[(size_t)x * 3 + 0] += c.r * t;
                added[(size_t)x * 3 + 1] += c.g * t;
                added[(size_t)x * 3 + 2] += c.b * t;
            }
        }

        // A soft shoulder rather than a hard clip: where bands overlap the
        // sum can pass 255 and would otherwise flatten into white.
        for (unsigned int x = 0; x < outW; ++x)
            for (int c = 0; c < 3; ++c)
                row[(size_t)x * 4 + c] = toByte(255.0 * (1.0 - std::exp(-added[(size_t)x * 3 + c] / 255.0 * 1.4)));

        png.writeRow(row.data());
    }

    return report(fname, png.finish());
}

// ---------------------------------------------------------------------------
// TIFF output
// ---------------------------------------------------------------------------

CountPyramid::CountPyramid(const unsigned int* counts, unsigned int width, unsigned int block)
    : m_counts(counts), m_countsWidth(width) {
    const unsigned int outW = width / block;
    m_sizes.push_back(outW);

    if (block > 1) {
        m_base.resize((size_t)outW * outW);
        parallelFor(outW, [&](unsigned int oy) {
            std::vector<unsigned long long> acc(outW);
            blockRow(counts, width, block, oy, acc);
            for (unsigned int x = 0; x < outW; ++x)
                m_base[(size_t)oy * outW + x] = (float)acc[x];
        });
    }

    // Halve until the whole image fits in one tile.
    while (m_sizes.back() > TIFFStream::TILE) {
        const unsigned int level = (unsigned int)m_sizes.size();
        const unsigned int below = m_sizes.back();
        const unsigned int s = (below + 1) / 2;
        std::vector<float> next((size_t)s * s);

        parallelFor(s, [&](unsigned int y) {
            for (unsigned int x = 0; x < s; ++x) {
                double sum = 0.0;
                int n = 0;
                for (unsigned int dy = 0; dy < 2; ++dy)
                    for (unsigned int dx = 0; dx < 2; ++dx)
                        if (2 * y + dy < below && 2 * x + dx < below) {
                            sum += at(level - 1, 2 * x + dx, 2 * y + dy);
                            ++n;
                        }
                next[(size_t)y * s + x] = (float)(sum / n);
            }
        });

        m_levels.push_back(std::move(next));
        m_sizes.push_back(s);
    }
}

CountPyramid::CountPyramid(const unsigned int* counts, unsigned int width, const std::vector<const CountPyramid*>& parts)
    : m_counts(counts), m_countsWidth(width), m_parts(parts) {
    for (unsigned int l = 0; l < parts[0]->levels(); ++l)
        m_sizes.push_back(parts[0]->size(l));
}

double CountPyramid::at(unsigned int level, unsigned int x, unsigned int y) const {
    if (level > 0 && !m_parts.empty()) {
        double sum = 0.0;
        for (const CountPyramid* p : m_parts)
            sum += p->at(level, x, y);
        return sum;
    }
    if (level > 0)
        return m_levels[level - 1][(size_t)y * m_sizes[level] + x];
    if (!m_base.empty())
        return m_base[(size_t)y * m_sizes[0] + x];
    return m_counts[(size_t)y * m_countsWidth + x];
}

namespace {

// 0..1 brightness of a possibly fractional (averaged) count.
inline double brightnessOf(double v, const Levels& l, double gamma) {
    if (v <= 0.0)
        return 0.0;
    double t = (std::log(v) - l.logBlack) / (l.logWhite - l.logBlack);
    t = t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
    return std::pow(t, gamma);
}

// 0..255 colour arithmetic to the full 16-bit range: 255 * 257 = 65535.
inline uint16_t toWord(double v) {
    v *= 257.0;
    return v <= 0.0 ? 0 : v >= 65535.0 ? 65535 : (uint16_t)std::lround(v);
}

int reportTiff(const std::string& fname, bool ok) {
    if (!ok) {
        std::cout << "Error: failed to save fractal to " << fname << std::endl;
        return 1;
    }
    std::cout << "Saved fractal to " << fname << std::endl;
    return 0;
}

} // namespace

int writeGradientTiff(const std::string& fname, const CountPyramid& pyramid, const unsigned int* counts,
                      unsigned int width, const Gradient& gradient, const Tone& tone) {
    if (!checkBlock(width, tone))
        return 1;

    const Levels levels = levelsFor(counts, width, tone);
    const size_t segments = gradient.stops.size() - 1;

    printf("%s: palette %s, black %.4g, white %.4g visits per pixel, gamma %g, 16-bit, %u zoom levels\n",
           fname.c_str(), gradient.name.c_str(), std::exp(levels.logBlack), std::exp(levels.logWhite), tone.gamma,
           pyramid.levels());

    TIFFStream tiff(fname, 3, 16);
    for (unsigned int level = 0; level < pyramid.levels() && tiff.ok(); ++level) {
        const unsigned int s = pyramid.size(level);
        tiff.writeLevel(s, s, [&](unsigned int y0, unsigned int rows, void* buffer) {
            uint16_t* out = (uint16_t*)buffer;
            parallelFor(rows, [&](unsigned int r) {
                uint16_t* p = out + (size_t)r * s * 3;
                for (unsigned int x = 0; x < s; ++x, p += 3) {
                    const double t = brightnessOf(pyramid.at(level, x, y0 + r), levels, tone.gamma) * segments;
                    const size_t k = std::min((size_t)t, segments - 1);
                    const double f = t - (double)k;
                    const RGB& a = gradient.stops[k];
                    const RGB& b = gradient.stops[k + 1];
                    p[0] = toWord(a.r + (b.r - a.r) * f);
                    p[1] = toWord(a.g + (b.g - a.g) * f);
                    p[2] = toWord(a.b + (b.b - a.b) * f);
                }
            });
        });
    }

    return reportTiff(fname, tiff.finish());
}

int writeBandsTiff(const std::string& fname, const std::vector<const CountPyramid*>& pyramids,
                   const CountPyramid* totalPyramid, const std::vector<const unsigned int*>& bands,
                   const unsigned int* total, unsigned int width, const BandScheme& scheme, const Tone& tone,
                   BandMix mix) {
    if (!checkBlock(width, tone))
        return 1;

    if (mix != BandMix::Add) {
        const HueSetup h = hueSetup(bands, total, width, tone, mix);
        printf("%s: %s mix, black %.4g, white %.4g visits per pixel, band shares %.3f %.3f %.3f, %u zoom levels\n",
               fname.c_str(), h.levelled ? "hue-level" : "hue", std::exp(h.total.logBlack), std::exp(h.total.logWhite),
               h.mean[0], h.mean[1], h.mean[2], pyramids[0]->levels());

        TIFFStream tiff(fname, 3, 16);
        for (unsigned int level = 0; level < pyramids[0]->levels() && tiff.ok(); ++level) {
            const unsigned int s = pyramids[0]->size(level);
            tiff.writeLevel(s, s, [&](unsigned int y0, unsigned int rows, void* buffer) {
                uint16_t* out = (uint16_t*)buffer;
                parallelFor(rows, [&](unsigned int r) {
                    uint16_t* p = out + (size_t)r * s * 3;
                    for (unsigned int x = 0; x < s; ++x, p += 3) {
                        double v[3];
                        for (int b = 0; b < 3; ++b)
                            v[b] = pyramids[b]->at(level, x, y0 + r);
                        double c[3];
                        hueColour(totalPyramid->at(level, x, y0 + r), v, h, scheme, tone.gamma, c);
                        for (int k = 0; k < 3; ++k)
                            p[k] = toWord(c[k]);
                    }
                });
            });
        }
        return reportTiff(fname, tiff.finish());
    }

    std::vector<Levels> levels;
    for (size_t b = 0; b < bands.size(); ++b) {
        levels.push_back(levelsFor(bands[b], width, tone));
        printf("%s: band %u, black %.4g, white %.4g visits per pixel\n", fname.c_str(), (unsigned int)b + 1,
               std::exp(levels.back().logBlack), std::exp(levels.back().logWhite));
    }

    TIFFStream tiff(fname, 3, 16);
    for (unsigned int level = 0; level < pyramids[0]->levels() && tiff.ok(); ++level) {
        const unsigned int s = pyramids[0]->size(level);
        tiff.writeLevel(s, s, [&](unsigned int y0, unsigned int rows, void* buffer) {
            uint16_t* out = (uint16_t*)buffer;
            parallelFor(rows, [&](unsigned int r) {
                uint16_t* p = out + (size_t)r * s * 3;
                for (unsigned int x = 0; x < s; ++x, p += 3) {
                    double mix[3] = { 0.0, 0.0, 0.0 };
                    for (size_t b = 0; b < pyramids.size(); ++b) {
                        const RGB& c = scheme.colours[b % 3];
                        const double t = brightnessOf(pyramids[b]->at(level, x, y0 + r), levels[b], tone.gamma);
                        mix[0] += c.r * t;
                        mix[1] += c.g * t;
                        mix[2] += c.b * t;
                    }
                    // The same soft shoulder as the png writer.
                    for (int c = 0; c < 3; ++c)
                        p[c] = toWord(255.0 * (1.0 - std::exp(-mix[c] / 255.0 * 1.4)));
                }
            });
        });
    }

    return reportTiff(fname, tiff.finish());
}

int writeCountsTiff(const std::string& fname, const std::vector<const unsigned int*>& arrays, unsigned int width) {
    const unsigned int spp = (unsigned int)arrays.size();
    TIFFStream tiff(fname, spp, 32);
    tiff.writeLevel(width, width, [&](unsigned int y0, unsigned int rows, void* buffer) {
        uint32_t* out = (uint32_t*)buffer;
        parallelFor(rows, [&](unsigned int r) {
            uint32_t* p = out + (size_t)r * width * spp;
            for (unsigned int x = 0; x < width; ++x)
                for (unsigned int c = 0; c < spp; ++c)
                    *p++ = arrays[c][(size_t)(y0 + r) * width + x];
        });
    });
    return reportTiff(fname, tiff.finish());
}
