//===========================================================================//
///
/// Copyright Jim Carty © 2020
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#ifdef __APPLE__
    #define GL_SILENCE_DEPRECATION
    #define GLUT_SILENCE_DEPRECATION

    #include <OpenCL/opencl.h>
#else
    #include <CL/opencl.h>
#endif

#include "Real.hpp"

#include <string>
#include <utility>

#ifndef KernelHelper_hpp
#define KernelHelper_hpp

int loadTextFromFile(const char *filename, char **fileString, size_t *stringLength);

// Locates EscapeKernel.cl. Checked in order: $BUDDHABROT_KERNEL, the working
// directory, and then the directory the executable itself lives in, so that
// the program no longer has to be launched from the root of the repository.
// Returns an empty string if the kernel cannot be found anywhere.
std::string findKernelFile();

// What to iterate: formula is an OpenCL expression in z and c (empty for the
// built in z^2 + c); julia fixes c and starts z at the sample instead; the
// bailout is the escape radius. See Formulas.hpp.
void setFractal(const std::string& formula, bool julia, double juliaReal, double juliaImag, double bailout);

// -g: pick the OpenCL device by its index in listDevices(), or -1, the
// default, for the best ranked one -- a discrete GPU, an integrated one, then
// a CPU device.
void setDeviceIndex(int index);
int listDevices();

// -k: count an orbit only if it took at least k iterations to escape, which
// removes the wash of quickly escaping orbits and leaves the structure that
// slow ones trace. 0 counts every escaping orbit.
void setMinEscapeIterations(unsigned int k);

// Stratified sub-cell sampling: each cell is sampled side * side times, all
// binned into the same counts. 1, the default, is one point per cell.
void setSamplesPerCellSide(unsigned int side);

void calculateCells(unsigned int **g_cellsGPU, unsigned int *g_maxCount, unsigned int *iterations, unsigned int *cellsPerRow, const std::pair<long double, long double> *min, long double *cellRealWidth, bool *anti, unsigned int *iterationsMax);


#endif // KernelHelper_hpp
