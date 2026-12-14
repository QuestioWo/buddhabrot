//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#include "PNGStream.hpp"

#include <cstdlib>
#include <cstring>
#include <iostream>

namespace {

const unsigned char PNG_SIGNATURE[8] = {137, 80, 78, 71, 13, 10, 26, 10};

// Deflate output is gathered here and emitted as an IDAT once it passes this,
// so a large image is split over many chunks rather than one enormous one.
const size_t IDAT_FLUSH_AT = 8u << 20;

const size_t DEFLATE_CHUNK = 256u << 10;

void put32(unsigned char* out, unsigned long value) {
    out[0] = (unsigned char)((value >> 24) & 0xff);
    out[1] = (unsigned char)((value >> 16) & 0xff);
    out[2] = (unsigned char)((value >> 8) & 0xff);
    out[3] = (unsigned char)(value & 0xff);
}

int paeth(int a, int b, int c) {
    const int p = a + b - c;
    const int pa = std::abs(p - a);
    const int pb = std::abs(p - b);
    const int pc = std::abs(p - c);

    if (pa <= pb && pa <= pc)
        return a;
    if (pb <= pc)
        return b;
    return c;
}

// libpng's heuristic: the filtered row whose bytes, read as signed, have the
// smallest total magnitude is the one deflate is likeliest to shrink.
unsigned long long filterScore(const unsigned char* row, size_t length) {
    unsigned long long score = 0;

    for (size_t i = 0; i < length; ++i) {
        const int v = (int)(signed char)row[i];
        score += (unsigned long long)(v < 0 ? -v : v);
    }

    return score;
}

} // namespace

PNGStream::PNGStream(const std::string& path, unsigned long width, unsigned long height)
    : m_fp(NULL), m_ok(true), m_zsInitialised(false), m_finished(false),
      m_width(width), m_height(height), m_rowsWritten(0), m_rowBytes((size_t)width * 4) {
    std::memset(&m_zs, 0, sizeof(m_zs));

    if (width == 0 || height == 0 || width > 0x7fffffffUL || height > 0x7fffffffUL) {
        std::cout << "Error: " << width << "x" << height << " is outside png's limits" << std::endl;
        m_ok = false;
        return;
    }

    m_fp = std::fopen(path.c_str(), "wb");
    if (m_fp == NULL) {
        std::cout << "Error: could not open " << path << " for writing" << std::endl;
        m_ok = false;
        return;
    }

    if (deflateInit(&m_zs, Z_DEFAULT_COMPRESSION) != Z_OK) {
        std::cout << "Error: could not start compression for " << path << std::endl;
        fail();
        return;
    }
    m_zsInitialised = true;

    m_previous.assign(m_rowBytes, 0);
    m_filtered.resize(m_rowBytes + 1);
    m_candidate.resize(m_rowBytes);
    m_pending.reserve(IDAT_FLUSH_AT + DEFLATE_CHUNK);

    if (std::fwrite(PNG_SIGNATURE, 1, sizeof(PNG_SIGNATURE), m_fp) != sizeof(PNG_SIGNATURE)) {
        fail();
        return;
    }

    unsigned char ihdr[13];
    put32(ihdr, width);
    put32(ihdr + 4, height);
    ihdr[8] = 8;  // bit depth
    ihdr[9] = 6;  // colour type: truecolour with alpha
    ihdr[10] = 0; // deflate
    ihdr[11] = 0; // adaptive filtering
    ihdr[12] = 0; // no interlace
    writeChunk("IHDR", ihdr, sizeof(ihdr));
}

PNGStream::~PNGStream() {
    if (!m_finished)
        finish();

    if (m_zsInitialised)
        deflateEnd(&m_zs);

    if (m_fp != NULL)
        std::fclose(m_fp);
}

void PNGStream::fail() {
    m_ok = false;

    if (m_fp != NULL) {
        std::fclose(m_fp);
        m_fp = NULL;
    }
}

void PNGStream::writeChunk(const char* type, const unsigned char* data, size_t length) {
    if (!m_ok)
        return;

    unsigned char header[8];
    put32(header, (unsigned long)length);
    std::memcpy(header + 4, type, 4);

    unsigned long crc = crc32(0UL, (const Bytef*)type, 4);
    if (length > 0)
        crc = crc32(crc, (const Bytef*)data, (uInt)length);

    unsigned char trailer[4];
    put32(trailer, crc);

    if (std::fwrite(header, 1, sizeof(header), m_fp) != sizeof(header) ||
        (length > 0 && std::fwrite(data, 1, length, m_fp) != length) ||
        std::fwrite(trailer, 1, sizeof(trailer), m_fp) != sizeof(trailer)) {
        std::cout << "Error: write failed while saving png" << std::endl;
        fail();
    }
}

bool PNGStream::writeRow(const unsigned char* rgba) {
    if (!m_ok)
        return false;

    if (m_rowsWritten >= m_height) {
        std::cout << "Error: more rows written than the png declares" << std::endl;
        fail();
        return false;
    }

    // Pick the filter that flattens this row the most. The first row has an
    // all zero previous row, which makes Up and Paeth degenerate to None and
    // Sub respectively, exactly as the format intends.
    const size_t bpp = 4;
    unsigned long long bestScore = 0;
    int bestFilter = 0;

    for (int filter = 0; filter < 5; ++filter) {
        for (size_t i = 0; i < m_rowBytes; ++i) {
            const int raw = rgba[i];
            const int a = i >= bpp ? rgba[i - bpp] : 0;
            const int b = m_previous[i];
            const int c = i >= bpp ? m_previous[i - bpp] : 0;

            int predicted = 0;
            switch (filter) {
                case 0: predicted = 0; break;
                case 1: predicted = a; break;
                case 2: predicted = b; break;
                case 3: predicted = (a + b) / 2; break;
                default: predicted = paeth(a, b, c); break;
            }

            m_candidate[i] = (unsigned char)((raw - predicted) & 0xff);
        }

        const unsigned long long score = filterScore(m_candidate.data(), m_rowBytes);

        if (filter == 0 || score < bestScore) {
            bestScore = score;
            bestFilter = filter;
            m_filtered[0] = (unsigned char)filter;
            std::memcpy(m_filtered.data() + 1, m_candidate.data(), m_rowBytes);
        }
    }
    (void)bestFilter;

    std::memcpy(m_previous.data(), rgba, m_rowBytes);
    ++m_rowsWritten;

    m_zs.next_in = (Bytef*)m_filtered.data();
    m_zs.avail_in = (uInt)m_filtered.size();

    unsigned char buffer[DEFLATE_CHUNK];

    while (m_zs.avail_in > 0) {
        m_zs.next_out = buffer;
        m_zs.avail_out = (uInt)sizeof(buffer);

        if (deflate(&m_zs, Z_NO_FLUSH) != Z_OK) {
            std::cout << "Error: compression failed while saving png" << std::endl;
            fail();
            return false;
        }

        m_pending.insert(m_pending.end(), buffer, buffer + (sizeof(buffer) - m_zs.avail_out));
    }

    if (m_pending.size() >= IDAT_FLUSH_AT) {
        writeChunk("IDAT", m_pending.data(), m_pending.size());
        m_pending.clear();
    }

    return m_ok;
}

bool PNGStream::finish() {
    if (m_finished)
        return m_ok;

    m_finished = true;

    if (!m_ok)
        return false;

    if (m_rowsWritten != m_height) {
        std::cout << "Error: png declares " << m_height << " rows but " << m_rowsWritten
                  << " were written" << std::endl;
        fail();
        return false;
    }

    unsigned char buffer[DEFLATE_CHUNK];
    int status = Z_OK;

    m_zs.next_in = NULL;
    m_zs.avail_in = 0;

    while (status != Z_STREAM_END) {
        m_zs.next_out = buffer;
        m_zs.avail_out = (uInt)sizeof(buffer);

        status = deflate(&m_zs, Z_FINISH);

        if (status != Z_OK && status != Z_STREAM_END && status != Z_BUF_ERROR) {
            std::cout << "Error: compression failed while finishing png" << std::endl;
            fail();
            return false;
        }

        m_pending.insert(m_pending.end(), buffer, buffer + (sizeof(buffer) - m_zs.avail_out));

        if (m_pending.size() >= IDAT_FLUSH_AT) {
            writeChunk("IDAT", m_pending.data(), m_pending.size());
            m_pending.clear();
        }
    }

    if (!m_pending.empty()) {
        writeChunk("IDAT", m_pending.data(), m_pending.size());
        m_pending.clear();
    }

    writeChunk("IEND", NULL, 0);

    if (m_ok && m_fp != NULL) {
        if (std::fflush(m_fp) != 0) {
            std::cout << "Error: could not flush png to disc" << std::endl;
            fail();
            return false;
        }
    }

    return m_ok;
}
