//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#include "TIFFStream.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iostream>
#include <thread>

#include <zlib.h>

namespace {

enum : uint16_t { SHORT = 3, LONG = 4, LONG8 = 16 };

// Seeking past 2 GB needs the 64-bit call on Windows.
int seekTo(FILE* fp, uint64_t pos) {
#ifdef _WIN32
    return _fseeki64(fp, (long long)pos, SEEK_SET);
#else
    return fseeko(fp, (off_t)pos, SEEK_SET);
#endif
}

// Horizontal differencing (TIFF predictor 2): each sample becomes its
// difference from the same channel of the pixel to its left, modulo the
// sample size, which a reader undoes with a running sum.
template <typename T>
void predict(T* row, unsigned int width, unsigned int spp) {
    for (size_t i = (size_t)width * spp - 1; i >= spp; --i)
        row[i] = (T)(row[i] - row[i - spp]);
}

} // namespace

const unsigned int TIFFStream::TILE;

void parallelFor(unsigned int n, const std::function<void(unsigned int)>& body, unsigned int threads) {
    if (threads == 0)
        threads = std::max(1u, std::thread::hardware_concurrency());
    threads = std::min(threads, n);

    if (threads <= 1) {
        for (unsigned int i = 0; i < n; ++i)
            body(i);
        return;
    }

    std::atomic<unsigned int> next(0);
    std::vector<std::thread> pool;
    for (unsigned int t = 0; t < threads; ++t)
        pool.emplace_back([&]() {
            for (unsigned int i; (i = next++) < n;)
                body(i);
        });
    for (std::thread& t : pool)
        t.join();
}

TIFFStream::TIFFStream(const std::string& path, unsigned int samplesPerPixel, unsigned int bitsPerSample)
    : m_fp(NULL), m_ok(true), m_finished(false), m_spp(samplesPerPixel), m_bits(bitsPerSample), m_position(0),
      m_path(path) {
    if ((m_spp != 1 && m_spp != 3) || (m_bits != 8 && m_bits != 16 && m_bits != 32)) {
        m_ok = false;
        return;
    }

    m_fp = fopen(path.c_str(), "wb");
    if (!m_fp) {
        m_ok = false;
        return;
    }

    // BigTIFF header: little endian, version 43, 8-byte offsets, then the
    // first directory's offset, filled in by finish().
    const unsigned char header[16] = { 'I', 'I', 43, 0, 8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
    writeBytes(header, sizeof(header));
}

TIFFStream::~TIFFStream() {
    if (!m_finished)
        finish();
}

void TIFFStream::fail() {
    m_ok = false;
}

bool TIFFStream::writeBytes(const void* data, size_t length) {
    if (!m_ok)
        return false;
    if (length && fwrite(data, 1, length, m_fp) != length) {
        fail();
        return false;
    }
    m_position += length;
    return true;
}

bool TIFFStream::writeLevel(unsigned int width, unsigned int height, const Fill& fill) {
    if (!m_ok || width == 0 || height == 0)
        return false;

    const size_t bytes = m_bits / 8;
    const size_t pixelBytes = bytes * m_spp;
    const unsigned int tilesAcross = (width + TILE - 1) / TILE;
    const unsigned int tilesDown = (height + TILE - 1) / TILE;

    Level level;
    level.width = width;
    level.height = height;

    std::vector<unsigned char> band((size_t)TILE * width * pixelBytes);
    std::vector<std::vector<unsigned char>> packed(tilesAcross);

    for (unsigned int ty = 0; ty < tilesDown && m_ok; ++ty) {
        const unsigned int y0 = ty * TILE;
        const unsigned int rows = std::min(TILE, height - y0);
        fill(y0, rows, band.data());

        parallelFor(tilesAcross, [&](unsigned int tx) {
            // Edge tiles are padded with zeros out to the full tile size,
            // which TIFF requires and readers crop away.
            std::vector<unsigned char> tile((size_t)TILE * TILE * pixelBytes, 0);
            const unsigned int x0 = tx * TILE;
            const unsigned int cols = std::min(TILE, width - x0);

            for (unsigned int r = 0; r < rows; ++r) {
                unsigned char* dst = &tile[(size_t)r * TILE * pixelBytes];
                memcpy(dst, &band[((size_t)r * width + x0) * pixelBytes], (size_t)cols * pixelBytes);
                if (m_bits == 8)
                    predict((uint8_t*)dst, TILE, m_spp);
                else if (m_bits == 16)
                    predict((uint16_t*)dst, TILE, m_spp);
                else
                    predict((uint32_t*)dst, TILE, m_spp);
            }

            uLongf length = compressBound((uLong)tile.size());
            packed[tx].resize(length);
            if (compress2(packed[tx].data(), &length, tile.data(), (uLong)tile.size(), 6) != Z_OK)
                length = 0;
            packed[tx].resize(length);
        });

        for (unsigned int tx = 0; tx < tilesAcross; ++tx) {
            if (packed[tx].empty()) {
                fail();
                break;
            }
            level.offsets.push_back(m_position);
            level.counts.push_back(packed[tx].size());
            writeBytes(packed[tx].data(), packed[tx].size());
        }
    }

    m_levels.push_back(level);
    return m_ok;
}

uint64_t TIFFStream::writeDirectory(const Level& level, bool reduced, uint64_t next) {
    // Out-of-line arrays go first, then the directory that points at them.
    const uint64_t offsetsAt = m_position;
    writeBytes(level.offsets.data(), level.offsets.size() * 8);
    const uint64_t countsAt = m_position;
    writeBytes(level.counts.data(), level.counts.size() * 8);

    struct Entry { uint16_t tag, type; uint64_t count; unsigned char value[8]; };
    std::vector<Entry> entries;

    auto add = [&](uint16_t tag, uint16_t type, uint64_t count, const void* value, size_t size) {
        Entry e = { tag, type, count, { 0 } };
        memcpy(e.value, value, size);
        entries.push_back(e);
    };
    auto shorts = [&](uint16_t tag, uint16_t v, unsigned int n) {
        uint16_t vs[4] = { v, v, v, v };
        add(tag, SHORT, n, vs, 2 * n);
    };
    auto longValue = [&](uint16_t tag, uint32_t v) { add(tag, LONG, 1, &v, 4); };
    auto pointer = [&](uint16_t tag, uint64_t count, uint64_t at) {
        // A single tile's offset or length fits in the entry itself.
        if (count == 1) {
            const uint64_t v = (tag == 324 ? level.offsets[0] : level.counts[0]);
            add(tag, LONG8, 1, &v, 8);
        } else {
            add(tag, LONG8, count, &at, 8);
        }
    };

    longValue(254, reduced ? 1 : 0);                   // NewSubfileType
    longValue(256, level.width);                       // ImageWidth
    longValue(257, level.height);                      // ImageLength
    shorts(258, (uint16_t)m_bits, m_spp);              // BitsPerSample
    shorts(259, 8, 1);                                 // Compression: Deflate
    shorts(262, m_spp == 3 ? 2 : 1, 1);                // Photometric: RGB or BlackIsZero
    shorts(277, (uint16_t)m_spp, 1);                   // SamplesPerPixel
    shorts(284, 1, 1);                                 // PlanarConfiguration: chunky
    shorts(317, 2, 1);                                 // Predictor: horizontal
    longValue(322, TILE);                              // TileWidth
    longValue(323, TILE);                              // TileLength
    pointer(324, level.offsets.size(), offsetsAt);     // TileOffsets
    pointer(325, level.counts.size(), countsAt);       // TileByteCounts
    shorts(339, 1, m_spp);                             // SampleFormat: unsigned

    // Directories start on a word boundary.
    const unsigned char zeros[8] = { 0 };
    writeBytes(zeros, (8 - m_position % 8) % 8);

    const uint64_t at = m_position;
    const uint64_t n = entries.size();
    writeBytes(&n, 8);
    for (const Entry& e : entries) {
        writeBytes(&e.tag, 2);
        writeBytes(&e.type, 2);
        writeBytes(&e.count, 8);
        writeBytes(e.value, 8);
    }
    writeBytes(&next, 8);
    return at;
}

bool TIFFStream::finish() {
    if (m_finished)
        return m_ok;
    m_finished = true;

    if (m_fp) {
        if (m_ok && m_levels.empty())
            fail();

        // Written last to first so each knows the offset of the one after
        // it; the full image's directory, written last, is the first one.
        uint64_t next = 0;
        for (size_t i = m_levels.size(); i-- > 0 && m_ok;)
            next = writeDirectory(m_levels[i], i > 0, next);

        if (m_ok && (seekTo(m_fp, 8) != 0 || fwrite(&next, 8, 1, m_fp) != 1))
            fail();
        if (fclose(m_fp) != 0)
            fail();
        m_fp = NULL;
    }

    if (!m_ok)
        remove(m_path.c_str());
    return m_ok;
}

// ---------------------------------------------------------------------------
// Reading counts back
// ---------------------------------------------------------------------------

namespace {

struct TagValues { uint16_t type = 0; std::vector<uint64_t> values; };

bool readAt(FILE* fp, uint64_t pos, void* out, size_t length) {
    return seekTo(fp, pos) == 0 && fread(out, 1, length, fp) == length;
}

} // namespace

bool readCountsTiff(const std::string& path, unsigned int& width, std::vector<unsigned int*>& channels,
                    std::string& error) {
    channels.clear();
    FILE* fp = fopen(path.c_str(), "rb");
    if (!fp) {
        error = "cannot open " + path;
        return false;
    }
    struct Closer { FILE* f; ~Closer() { fclose(f); } } closer = { fp };

    unsigned char header[16];
    if (!readAt(fp, 0, header, 16) || header[0] != 'I' || header[1] != 'I') {
        error = "not a little-endian tiff";
        return false;
    }
    const bool big = header[2] == 43;
    if (!big && header[2] != 42) {
        error = "not a tiff";
        return false;
    }

    uint64_t ifd = 0;
    if (big)
        memcpy(&ifd, header + 8, 8);
    else {
        uint32_t v;
        memcpy(&v, header + 4, 4);
        ifd = v;
    }

    // The first directory's entries, every value widened to 64 bits.
    uint64_t entries = 0;
    if (big) {
        if (!readAt(fp, ifd, &entries, 8)) { error = "truncated directory"; return false; }
    } else {
        uint16_t n;
        if (!readAt(fp, ifd, &n, 2)) { error = "truncated directory"; return false; }
        entries = n;
    }

    const size_t entrySize = big ? 20 : 12, inlineSize = big ? 8 : 4;
    std::vector<unsigned char> raw((size_t)entries * entrySize);
    if (!readAt(fp, ifd + (big ? 8 : 2), raw.data(), raw.size())) {
        error = "truncated directory";
        return false;
    }

    std::vector<std::pair<uint16_t, TagValues>> tags;
    for (uint64_t e = 0; e < entries; ++e) {
        const unsigned char* p = &raw[(size_t)e * entrySize];
        uint16_t tag, type;
        uint64_t count = 0;
        memcpy(&tag, p, 2);
        memcpy(&type, p + 2, 2);
        if (big)
            memcpy(&count, p + 4, 8);
        else {
            uint32_t c;
            memcpy(&c, p + 4, 4);
            count = c;
        }
        const size_t size = type == SHORT ? 2 : type == LONG ? 4 : type == LONG8 ? 8 : 0;
        if (size == 0)
            continue; // ascii, rationals and the like: nothing needed here

        std::vector<unsigned char> data((size_t)(count * size));
        const unsigned char* value = p + (big ? 12 : 8);
        if (data.size() <= inlineSize)
            memcpy(data.data(), value, data.size());
        else {
            uint64_t at = 0;
            memcpy(&at, value, inlineSize);
            if (!readAt(fp, at, data.data(), data.size())) {
                error = "truncated tag data";
                return false;
            }
        }

        TagValues t;
        t.type = type;
        for (uint64_t i = 0; i < count; ++i) {
            uint64_t v = 0;
            memcpy(&v, &data[(size_t)(i * size)], size);
            t.values.push_back(v);
        }
        tags.push_back(std::make_pair(tag, t));
    }

    auto get = [&](uint16_t tag, uint64_t fallback) -> uint64_t {
        for (const auto& t : tags)
            if (t.first == tag && !t.second.values.empty())
                return t.second.values[0];
        return fallback;
    };
    auto all = [&](uint16_t tag) -> const std::vector<uint64_t>* {
        for (const auto& t : tags)
            if (t.first == tag)
                return &t.second.values;
        return NULL;
    };

    const uint64_t w = get(256, 0), h = get(257, 0), spp = get(277, 1), bits = get(258, 0);
    const uint64_t compression = get(259, 1), predictor = get(317, 1), format = get(339, 1);
    const uint64_t tw = get(322, 0), th = get(323, 0), planar = get(284, 1);
    const std::vector<uint64_t>* offsets = all(324);
    const std::vector<uint64_t>* counts = all(325);

    if (w == 0 || w != h) { error = "not a square image"; return false; }
    if (bits != 32 || format != 1 || (spp != 1 && spp != 3) || planar != 1) {
        error = "not 32-bit unsigned counts (one or three channels): is this a _counts.tif?";
        return false;
    }
    if (tw == 0 || th == 0 || !offsets || !counts) { error = "not a tiled tiff"; return false; }
    if (compression != 1 && compression != 8 && compression != 32946) { error = "unsupported compression"; return false; }
    if (predictor != 1 && predictor != 2) { error = "unsupported predictor"; return false; }

    const uint64_t across = (w + tw - 1) / tw, down = (h + th - 1) / th;
    if (offsets->size() != across * down || counts->size() != offsets->size()) {
        error = "tile table does not match the image size";
        return false;
    }

    width = (unsigned int)w;
    for (uint64_t c = 0; c < spp; ++c)
        channels.push_back(new unsigned int[(size_t)(w * w)]);

    const size_t tileBytes = (size_t)(tw * th * spp * 4);
    std::vector<std::vector<unsigned char>> packed((size_t)across);
    std::atomic<bool> bad(false);

    for (uint64_t ty = 0; ty < down && !bad; ++ty) {
        // Reads in file order, then unpacks the row of tiles on all cores.
        for (uint64_t tx = 0; tx < across; ++tx) {
            const size_t k = (size_t)(ty * across + tx);
            packed[(size_t)tx].resize((size_t)(*counts)[k]);
            if (!readAt(fp, (*offsets)[k], packed[(size_t)tx].data(), packed[(size_t)tx].size())) {
                error = "truncated tile data";
                bad = true;
                break;
            }
        }
        if (bad)
            break;

        parallelFor((unsigned int)across, [&](unsigned int tx) {
            std::vector<unsigned char> tile(tileBytes, 0);
            if (compression == 1) {
                if (packed[tx].size() < tileBytes) { bad = true; return; }
                memcpy(tile.data(), packed[tx].data(), tileBytes);
            } else {
                uLongf length = (uLongf)tileBytes;
                if (uncompress(tile.data(), &length, packed[tx].data(), (uLong)packed[tx].size()) != Z_OK) {
                    bad = true;
                    return;
                }
            }

            uint32_t* t = (uint32_t*)tile.data();
            const uint64_t x0 = tx * tw, y0 = ty * th;
            for (uint64_t r = 0; r < th && y0 + r < h; ++r) {
                uint32_t* row = t + (size_t)(r * tw * spp);
                if (predictor == 2)
                    for (size_t i = (size_t)spp; i < (size_t)(tw * spp); ++i)
                        row[i] += row[i - spp];
                for (uint64_t x = 0; x < tw && x0 + x < w; ++x)
                    for (uint64_t c = 0; c < spp; ++c)
                        channels[(size_t)c][(size_t)((y0 + r) * w + x0 + x)] = row[(size_t)(x * spp + c)];
            }
        });
        if (bad && error.empty())
            error = "corrupt tile data";
    }

    if (bad) {
        for (unsigned int* c : channels)
            delete[] c;
        channels.clear();
        return false;
    }
    return true;
}
