//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#include "PNGWriter.hpp"

#include "../Colouring.hpp"
#include "PNGStream.hpp"

#include <cmath>
#include <iostream>
#include <vector>

namespace {

unsigned char toByte(double value) {
    if (!(value > 0.0))
        return 0;
    if (value >= 255.0)
        return 255;
    return (unsigned char)std::lround(value);
}

// Writes straight into RGBA, which is png's own channel order.
//
// The OpenCV version had to build BGRA instead, and the original code built
// RGBA and then called cvtColor(..., COLOR_RGB2BGR), which returns a three
// channel image and so silently discarded alpha before the file was written.
void pixelFor(unsigned char* out, double count, unsigned int maxCount, unsigned int colourR, unsigned int colourG, unsigned int colourB, bool alpha) {
    const double brightness = cellBrightness(count, (double)maxCount);

    if (brightness <= 0.0) {
        out[0] = 0; out[1] = 0; out[2] = 0; out[3] = 255;
        return;
    }

    // rendering using brightness to determine the alpha value but, due to
    // viewing videos, may appear weirdly washed out so for more consistent
    // results, change rgb values and a set alpha by default
    const double scale = alpha ? 1.0 : brightness;

    out[0] = toByte(colourR * scale);
    out[1] = toByte(colourG * scale);
    out[2] = toByte(colourB * scale);
    out[3] = alpha ? toByte(brightness * 255.0) : 255;
}

int report(const std::string& fname, bool ok) {
    if (!ok) {
        std::cout << "Error: failed to save fractal to " << fname << std::endl;
        return 1;
    }

    std::cout << "Saved fractal to " << fname << std::endl;
    return 0;
}

} // namespace

int PNGWriter::write(const unsigned int* fileData) {
    PNGStream png(fname, windowWidth, windowWidth);
    std::vector<unsigned char> row((size_t)windowWidth * 4, 0);

    for (unsigned int i = 0; i < windowWidth && png.ok(); ++i) {
        for (unsigned int j = 0; j < windowWidth; ++j)
            pixelFor(&row[(size_t)j * 4],
                     (double)fileData[(size_t)i * cellsPerRow + (size_t)j],
                     maxCount, colourR, colourG, colourB, alpha);

        png.writeRow(row.data());
    }

    return report(fname, png.finish());
}
