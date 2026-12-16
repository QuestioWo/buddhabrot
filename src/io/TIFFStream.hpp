//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#ifndef SRC_IO_TIFFSTREAM_HPP_
#define SRC_IO_TIFFSTREAM_HPP_

#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

// A tiled, pyramidal BigTIFF writer.
//
// Each level is cut into 512 x 512 tiles, every tile is Deflate compressed
// after the horizontal differencing predictor, and both steps are lossless:
// a reader gets back exactly the samples handed in. The first level is the
// image; the rest are its successive halvings, marked as reduced-resolution
// copies, which is the layout libvips writes and big-image viewers (vliv,
// QGIS, libvips itself) use to open a gigapixel image by showing only the
// tiles on screen at the zoom on screen.
//
// BigTIFF's 64-bit offsets lift classic TIFF's 4 GB file limit, which a
// 16-bit full-size render can pass.
//
// Rows arrive a band of 512 at a time from a fill callback, so the memory
// cost is one band whatever the image height. Tiles in a band are
// compressed on several threads.
class TIFFStream {
public:
    // samplesPerPixel 1 (grey) or 3 (rgb); bitsPerSample 8, 16 or 32,
    // unsigned integer samples.
    TIFFStream(const std::string& path, unsigned int samplesPerPixel, unsigned int bitsPerSample);
    ~TIFFStream();

    TIFFStream(const TIFFStream&) = delete;
    TIFFStream& operator=(const TIFFStream&) = delete;

    bool ok() const { return m_ok; }

    // fill(y0, rows, buffer) writes rows x width x samplesPerPixel samples of
    // the native type (uint8_t, uint16_t or uint32_t), row-major, starting at
    // image row y0. Levels are written in order; the first is the full image.
    typedef std::function<void(unsigned int y0, unsigned int rows, void* buffer)> Fill;
    bool writeLevel(unsigned int width, unsigned int height, const Fill& fill);

    // Writes the directories and closes the file.
    bool finish();

    static const unsigned int TILE = 512;

private:
    struct Level {
        unsigned int width, height;
        std::vector<uint64_t> offsets, counts;
    };

    void fail();
    bool writeBytes(const void* data, size_t length);
    uint64_t writeDirectory(const Level& level, bool reduced, uint64_t next);

    FILE* m_fp;
    bool m_ok;
    bool m_finished;
    unsigned int m_spp;
    unsigned int m_bits;
    uint64_t m_position;
    std::vector<Level> m_levels;
    std::string m_path;
};

// Reads back counts written by writeCountsTiff: the first directory of a
// tiled tiff (classic or BigTIFF) of 32-bit unsigned samples, one or three
// per pixel, Deflate or uncompressed, with or without the horizontal
// predictor. Each channel comes back as its own width x width array from
// new[]. Returns false with a reason for anything else, or a non-square image.
bool readCountsTiff(const std::string& path, unsigned int& width, std::vector<unsigned int*>& channels,
                    std::string& error);

// Runs body(i) for i in [0, n) on up to threads threads (0: all cores).
void parallelFor(unsigned int n, const std::function<void(unsigned int)>& body, unsigned int threads = 0);

#endif // SRC_IO_TIFFSTREAM_HPP_
