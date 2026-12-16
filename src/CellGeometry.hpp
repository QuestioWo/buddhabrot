//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#ifndef SRC_CELLGEOMETRY_HPP_
#define SRC_CELLGEOMETRY_HPP_

#include "Real.hpp"

// A cell's position in the complex plane follows from its index, so it is
// worked out where it is needed rather than stored.
//
// The GPU path used to keep realx and realy beside every count, three values
// per cell, which made the host side cost 24 bytes a cell at double precision
// for two numbers that are a multiplication apart from the index. Deriving
// them is what lets the resolution run past what memory could otherwise hold.
//
// The x axis is walked backwards so that the buddhabrot renders "sitting
// down", which is the more picturesque orientation.
// Templated on the arithmetic type because the two callers want different
// ones: the GPU path must derive in Real so that the values handed to the
// kernel are bit for bit what it used to be given, while the csv writer uses
// long double so that its coordinate columns match the ones the cpu path
// writes. Those two disagreed in the last printed digit before this.
template <typename T>
inline T cellRealPart(unsigned int i, unsigned int cellsPerRow, T minReal, T cellWidth) {
    return minReal + cellWidth * (T)(cellsPerRow - 1 - i);
}

template <typename T>
inline T cellImagPart(unsigned int j, T minImag, T cellWidth) {
    return minImag + cellWidth * (T)j;
}

// Sub-cell sampling (-S) and the cell centre offset are worked out on the
// device, in EscapeKernel.cl's samplePointReal and samplePointImag: the host
// no longer generates sample points at all.

#endif // SRC_CELLGEOMETRY_HPP_
