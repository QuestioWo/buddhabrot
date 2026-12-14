//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#ifndef SRC_COLOURING_HPP_
#define SRC_COLOURING_HPP_

#include <cmath>

// Maps a cell's visit count onto the 0..1 brightness that every renderer
// (OpenGL, png and the GPU display path) uses.
//
// This expression used to be written out separately in four places, each of
// which hit two degenerate cases: log(0) is -inf, and a maxCount of 1 makes
// log(maxCount) zero and so divides by zero.
inline double cellBrightness(double count, double maxCount) {
    if (!(count > 0.0) || !(maxCount > 0.0))
        return 0.0;

    const double percentageOfMax = maxCount > 1.0
        ? std::log(count) / std::log(maxCount)
        : 1.0;

    return percentageOfMax > 0.25 ? percentageOfMax : 0.0;
}

#endif // SRC_COLOURING_HPP_
