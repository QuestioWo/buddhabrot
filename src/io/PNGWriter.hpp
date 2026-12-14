//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#include "../Real.hpp"

#include <string>
#include <vector>

#ifndef PNGWriter_hpp
#define PNGWriter_hpp

class PNGWriter {
private:
    std::string fname;

    unsigned int windowWidth,
        cellsPerRow,
        colourR,
        colourG,
        colourB,
        maxCount;

    bool alpha;

public:
    PNGWriter(std::string fname, unsigned int windowWidth, unsigned int cellsPerRow, unsigned int colourR, unsigned int colourG, unsigned int colourB, unsigned int maxCount, bool alpha) : fname(fname), windowWidth(windowWidth), cellsPerRow(cellsPerRow), colourR(colourR), colourG(colourG), colourB(colourB), maxCount(maxCount), alpha(alpha) {};

    int write(const unsigned int* fileData);
};

#endif // PNGWriter_hpp
