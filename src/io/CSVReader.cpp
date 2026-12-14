//===========================================================================//
///
/// Copyright Jim Carty © 2020
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#include "CSVReader.hpp"

#include "../CellGeometry.hpp"

#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

unsigned int *CSVReader::read() {
    std::ifstream file;
    file.open(fname);

    // Previously unchecked: a missing or unreadable file left lineCount at 0,
    // allocated a zero length array and then let the caller read across it.
    if (!file.is_open()) {
        std::cout << "Error: couldn't open " << fname << " for reading" << std::endl;
        return NULL;
    }

    std::string line, tmp;

    std::getline(file, line, '\n'); // remove headings

    unsigned long int lineCount = 0;

    while (std::getline(file, line, '\n')) {
        if (!line.empty())
            ++lineCount;
    }

    // The grid has to be square, so a file that is not a perfect square of
    // cells cannot be interpreted at all.
    const unsigned int width = (unsigned int)std::llround(std::sqrt((double)lineCount));

    if (lineCount == 0 || (unsigned long int)width * width != lineCount) {
        std::cout << "Error: " << fname << " holds " << lineCount
                  << " data rows, which is not a square number of cells" << std::endl;
        return NULL;
    }

    cellsPerRow = width;

    // Only the count is kept. The two coordinate columns are redundant:
    // they follow from the cell index and the fixed view box.
    unsigned int *result = new unsigned int[(size_t)cellsPerRow * cellsPerRow]();

    file.clear();
    file.seekg(0);

    unsigned long int count = 0;

    std::getline(file, line, '\n'); // remove headings

    while (count < (unsigned long int)cellsPerRow * cellsPerRow && std::getline(file, line, '\n')) {
        if (line.empty())
            continue;

        std::stringstream lineStream(line);

        const size_t x = (size_t)(count / cellsPerRow);
        const size_t y = (size_t)(count % cellsPerRow);

        bool parsed = true;

        for (int field = 0; field < 3 && parsed; ++field) {
            if (!std::getline(lineStream, tmp, ',')) {
                parsed = false;
                break;
            }

            try {
                if (field == 2)
                    result[x * cellsPerRow + y] = (unsigned int)std::stold(tmp);
            } catch (const std::exception &) {
                parsed = false;
            }
        }

        if (!parsed) {
            std::cout << "Error: " << fname << " has a malformed row at line "
                      << (count + 2) << ": '" << line << '\'' << std::endl;
            delete[] result;
            return NULL;
        }

        ++count;
    }

    file.close();

    return result;
}

int CSVReader::write(const unsigned int *fileData, const std::pair<long double, long double> *min, long double cellRealWidthPassed) {
    const long double cellWidth = cellRealWidthPassed;
    const long double minReal = min->first;
    const long double minImag = min->second;

    std::ofstream stream;
    
    stream.open(fname);
    
    if (!stream) {
        std::cout << "Error: couldn't open " << fname << " for writing" << std::endl;
        return 1;
    }
    
    std::string resultString = "pixel_real,pixel_imag,counter\n";
    
    for (unsigned int i = 0; i < cellsPerRow; ++i) {
        for (unsigned int j = 0; j < cellsPerRow; ++j)
            resultString.append(
                                std::to_string(cellRealPart(i, cellsPerRow, minReal, cellWidth)) + ',' +
                                std::to_string(cellImagPart(j, minImag, cellWidth)) + ',' +
                                std::to_string(fileData[i * cellsPerRow + j]) + '\n');
        
        if (i == cellsPerRow / 2) {
            // write and reset to make sure memory doesnt get higher than initial memory steal
            stream << resultString;
            
            resultString.clear();
            
            resultString.shrink_to_fit();
        }
    }
    
    stream << resultString;
    
    stream.close();
    
    std::cout << "Saved fractal data to " << fname << std::endl;
    
    return 0;
}
