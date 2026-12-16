//===========================================================================//
///
/// Copyright Jim Carty © 2020
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#include "../Real.hpp"

#include <utility>

#include <string>
#include <vector>

#ifndef CSVReader_hpp
#define CSVReader_hpp

class CSVReader {
private:
    std::string fname;
    unsigned int cellsPerRow;
    
public:
    CSVReader(std::string fname, unsigned int cellsPerRow) : fname(fname), cellsPerRow(cellsPerRow) {};

    // Returns NULL, having reported the reason, if the file cannot be opened
    // or does not hold a square number of parsable cells. On success the grid
    // width that was actually found is available from getCellsPerRow(): the
    // caller has to adopt it, because it is derived from the file and need not
    // match the -w the caller asked for.
    unsigned int *read();

    unsigned int getCellsPerRow() const { return cellsPerRow; };

    // min and cellRealWidth are needed because a cell's coordinates are no
    // longer stored beside its count; they are derived when writing.
    int write(const unsigned int *fileData, const std::pair<long double, long double> *min, long double cellRealWidth);
};

#endif // CSVReader_hpp
