//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#ifndef SRC_REAL_HPP_
#define SRC_REAL_HPP_

// Single definition of the floating point type used for the GPU side of the
// program. This typedef used to be duplicated in OpenCLKernelHelper.hpp,
// io/PNGWriter.hpp and io/CSVReader.hpp, which meant that a translation unit
// compiled with a different DOUBLE_SUPPORT_AVAILABLE would silently disagree
// with the others about the size of Real.

#if DOUBLE_SUPPORT_AVAILABLE
    // double
    typedef double Real;
    #define PRECISION (64)
#else
    // float
    typedef float Real;
    #define PRECISION (32)
#endif

#endif // SRC_REAL_HPP_
