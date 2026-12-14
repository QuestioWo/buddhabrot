//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#ifndef SRC_IO_PNGSTREAM_HPP_
#define SRC_IO_PNGSTREAM_HPP_

#include <cstdio>
#include <string>
#include <vector>

#include <zlib.h>

// A row at a time png writer.
//
// stb_image_write, which this replaces, does its size arithmetic in int: it
// allocates (x*n+1)*y bytes for the filtered image and hands that length to
// its deflate implementation as an int. Both overflow once width*height*4
// reaches 2^31, which caps a square rgba image at 23170 x 23170 and so made
// the largest renders this program can compute impossible to save. The only
// symptom was a null return and "failed to save fractal to ...".
//
// Nothing here holds the image: each scanline is filtered and deflated as it
// arrives and the compressed bytes are flushed to disc as IDAT chunks, so the
// memory cost is a few row buffers whatever the dimensions, and the remaining
// limit is png's own, 2^31-1 per side.
class PNGStream {
public:
    PNGStream(const std::string& path, unsigned long width, unsigned long height);
    ~PNGStream();

    PNGStream(const PNGStream&) = delete;
    PNGStream& operator=(const PNGStream&) = delete;

    // True until something has gone wrong; once false it stays false and every
    // further call is a no-op, so callers may check once at the end.
    bool ok() const { return m_ok; }

    // One row of width * 4 rgba bytes. Must be called height times.
    bool writeRow(const unsigned char* rgba);

    // Flushes the deflate stream, writes IEND and closes the file. Called by
    // the destructor if it has not been called already. Fails if fewer than
    // height rows were written.
    bool finish();

private:
    void writeChunk(const char* type, const unsigned char* data, size_t length);
    void fail();

    FILE* m_fp;
    z_stream m_zs;
    bool m_ok;
    bool m_zsInitialised;
    bool m_finished;

    unsigned long m_width;
    unsigned long m_height;
    unsigned long m_rowsWritten;
    size_t m_rowBytes;

    std::vector<unsigned char> m_previous; // previous row, unfiltered
    std::vector<unsigned char> m_filtered; // filter byte followed by the row
    std::vector<unsigned char> m_candidate; // trial filtering of the same row
    std::vector<unsigned char> m_pending;  // deflate output awaiting an IDAT
};

#endif // SRC_IO_PNGSTREAM_HPP_
