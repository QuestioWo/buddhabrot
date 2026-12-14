//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#ifndef CELLS_PER_ROW
    #define CELLS_PER_ROW 0lu
#endif

// The precision is dictated by the host through -D USE_DOUBLE, and must not
// be inferred from the device's own extensions.
//
// This used to key off cl_khr_fp64 / cl_amd_fp64 being present, while the host
// picked its matching Real from the OPENCL_DOUBLE_PRECISION cmake option. On
// any fp64 capable GPU built with the default OPENCL_DOUBLE_PRECISION=OFF the
// two disagreed -- the kernel took a double where the host passed four bytes
// of float -- and every clSetKernelArg of a scalar failed with
// CL_INVALID_ARG_SIZE (-51), so -o could not run at all.
#ifndef USE_DOUBLE
    #define USE_DOUBLE 0
#endif

#if USE_DOUBLE
    #if defined(cl_khr_fp64)
        #pragma OPENCL EXTENSION cl_khr_fp64 : enable
    #elif defined(cl_amd_fp64)
        #pragma OPENCL EXTENSION cl_amd_fp64 : enable
    #else
        #error "OPENCL_DOUBLE_PRECISION=ON but this device exposes neither cl_khr_fp64 nor cl_amd_fp64"
    #endif

    // double
    typedef double Real;
#else
    // float
    typedef float Real;
#endif

// --- Formulas -------------------------------------------------------------
//
// The host may prepend a FORMULA: an expression in the complex z and c giving
// the next z. Complex numbers are two-vectors, (re, im), so + and - and
// componentwise functions such as fabs already do the right thing; the rest
// of complex arithmetic is below. Without a FORMULA the classic z^2 + c is
// used, written out in scalars exactly as it always was, so the default
// render is bit for bit unchanged.
//
// JULIA, when set, fixes c at (JULIA_R, JULIA_I) and starts z at the sample
// point instead: the host seeds z, and the kernel ignores the sample as c.
#if USE_DOUBLE
    typedef double2 Complex;
#else
    typedef float2 Complex;
#endif

#ifndef JULIA
    #define JULIA 0
#endif

// The main cardioid and period two bulb shortcut is a property of z^2 + c
// over c, so the host only turns it on for the plain mandelbrot.
#ifndef CARDIOID
    #define CARDIOID 1
#endif

// Squared escape radius. An orbit is followed until it passes this, and only
// then is it known to escape; the view box decides nothing but which visits
// are recorded.
#ifndef BAILOUT2
    #define BAILOUT2 4.0
#endif

#define CPLX(re, im) ((Complex)((Real)(re), (Real)(im)))
#define I            CPLX(0, 1)

inline Complex cmul(Complex a, Complex b) { return (Complex)(a.x * b.x - a.y * b.y, a.x * b.y + a.y * b.x); }
inline Complex csqr(Complex a)            { return (Complex)(a.x * a.x - a.y * a.y, 2 * a.x * a.y); }
inline Complex conj(Complex a)            { return (Complex)(a.x, -a.y); }
inline Real    cabs2(Complex a)           { return a.x * a.x + a.y * a.y; }
inline Real    cmod(Complex a)            { return sqrt(cabs2(a)); }
inline Real    carg(Complex a)            { return atan2(a.y, a.x); }
inline Complex cdiv(Complex a, Complex b) { Real d = cabs2(b); return (Complex)((a.x * b.x + a.y * b.y) / d, (a.y * b.x - a.x * b.y) / d); }
inline Complex crecip(Complex a)          { return cdiv(CPLX(1, 0), a); }
inline Complex cexp(Complex a)            { Real e = exp(a.x); return (Complex)(e * cos(a.y), e * sin(a.y)); }
inline Complex clog(Complex a)            { return (Complex)(log(cmod(a)), carg(a)); }
inline Complex csin(Complex a)            { return (Complex)(sin(a.x) * cosh(a.y), cos(a.x) * sinh(a.y)); }
inline Complex ccos(Complex a)            { return (Complex)(cos(a.x) * cosh(a.y), -sin(a.x) * sinh(a.y)); }
inline Complex csinh(Complex a)           { return (Complex)(sinh(a.x) * cos(a.y), cosh(a.x) * sin(a.y)); }
inline Complex ccosh(Complex a)           { return (Complex)(cosh(a.x) * cos(a.y), sinh(a.x) * sin(a.y)); }
inline Complex cscale(Complex a, Real k)  { return a * k; }

// Integer powers by repeated squaring, so cpow(z, 3) is exact arithmetic
// rather than a trip through exp and log.
inline Complex cpow(Complex a, int n) {
    Complex r = CPLX(1, 0);
    if (n < 0) { a = crecip(a); n = -n; }
    while (n) { if (n & 1) r = cmul(r, a); a = csqr(a); n >>= 1; }
    return r;
}

// Real powers, by way of the principal logarithm.
inline Complex cpowr(Complex a, Real p) {
    if (a.x == 0 && a.y == 0) return CPLX(0, 0);
    Real m = pow(cmod(a), p), t = carg(a) * p;
    return (Complex)(m * cos(t), m * sin(t));
}
// --------------------------------------------------------------------------


// The counts buffer spans the whole image -- a trajectory started anywhere may
// visit anywhere -- so unlike everything else here it cannot be divided into
// batches. That makes it the single largest allocation, and OpenCL caps any
// one allocation at CL_DEVICE_MAX_MEM_ALLOC_SIZE, which is commonly a quarter
// of the device's memory rather than all of it. The buffer is therefore split
// across BANKS allocations of whole rows each, which lifts the ceiling from
// that quarter to as much of the device as the rest of the run can spare.
//
// BANKS and ROWS_PER_BANK come from the host, which sizes them from what the
// device actually reports, so nothing here is tied to a particular card. The
// chains below exist because OpenCL C has no variadic parameter lists: the
// host's -D BANKS=n selects one fixed arity out of the MAX_BANKS written out.
#ifndef BANKS
    #define BANKS 1
#endif

#ifndef ROWS_PER_BANK
    #define ROWS_PER_BANK CELLS_PER_ROW
#endif

#define BANK_PARAMS_1   global unsigned int *counts0
#define BANK_PARAMS_2   BANK_PARAMS_1,  global unsigned int *counts1
#define BANK_PARAMS_3   BANK_PARAMS_2,  global unsigned int *counts2
#define BANK_PARAMS_4   BANK_PARAMS_3,  global unsigned int *counts3
#define BANK_PARAMS_5   BANK_PARAMS_4,  global unsigned int *counts4
#define BANK_PARAMS_6   BANK_PARAMS_5,  global unsigned int *counts5
#define BANK_PARAMS_7   BANK_PARAMS_6,  global unsigned int *counts6
#define BANK_PARAMS_8   BANK_PARAMS_7,  global unsigned int *counts7
#define BANK_PARAMS_9   BANK_PARAMS_8,  global unsigned int *counts8
#define BANK_PARAMS_10  BANK_PARAMS_9,  global unsigned int *counts9
#define BANK_PARAMS_11  BANK_PARAMS_10, global unsigned int *counts10
#define BANK_PARAMS_12  BANK_PARAMS_11, global unsigned int *counts11
#define BANK_PARAMS_13  BANK_PARAMS_12, global unsigned int *counts12
#define BANK_PARAMS_14  BANK_PARAMS_13, global unsigned int *counts13
#define BANK_PARAMS_15  BANK_PARAMS_14, global unsigned int *counts14
#define BANK_PARAMS_16  BANK_PARAMS_15, global unsigned int *counts15

#define BANK_LIST_1   counts0
#define BANK_LIST_2   BANK_LIST_1,  counts1
#define BANK_LIST_3   BANK_LIST_2,  counts2
#define BANK_LIST_4   BANK_LIST_3,  counts3
#define BANK_LIST_5   BANK_LIST_4,  counts4
#define BANK_LIST_6   BANK_LIST_5,  counts5
#define BANK_LIST_7   BANK_LIST_6,  counts6
#define BANK_LIST_8   BANK_LIST_7,  counts7
#define BANK_LIST_9   BANK_LIST_8,  counts8
#define BANK_LIST_10  BANK_LIST_9,  counts9
#define BANK_LIST_11  BANK_LIST_10, counts10
#define BANK_LIST_12  BANK_LIST_11, counts11
#define BANK_LIST_13  BANK_LIST_12, counts12
#define BANK_LIST_14  BANK_LIST_13, counts13
#define BANK_LIST_15  BANK_LIST_14, counts14
#define BANK_LIST_16  BANK_LIST_15, counts15

#define BANK_JOIN(a, b) a##b
#define BANK_PICK(a, b) BANK_JOIN(a, b)

#define BANK_PARAMS BANK_PICK(BANK_PARAMS_, BANKS)
#define BANK_LIST   BANK_PICK(BANK_LIST_, BANKS)


// --- Sample points ---------------------------------------------------------
//
// Each work item works out its own starting point from its cell index and
// sample number, rather than having the host generate every point and upload
// it. That was the bottleneck: the host spent most of a render building 53
// million points per batch single threaded and shipping them and the orbits'
// interim state back and forth every launch, and the GPU sat idle between
// bursts.
//
// The arithmetic is the host's, unchanged: a stratified, hash jittered offset
// within the cell, computed in double where the device has it and rounded
// once to Real, so the points are bit for bit what the host used to produce.
// Contraction into fused multiply-adds is switched off for this part alone,
// because the host, compiled as ISO C++, does not contract either.
#ifndef SAMPLES_SIDE
    #define SAMPLES_SIDE 1
#endif

#ifndef SAMPLE_DOUBLE
    #define SAMPLE_DOUBLE USE_DOUBLE
#endif

#if SAMPLE_DOUBLE && !USE_DOUBLE
    #pragma OPENCL EXTENSION cl_khr_fp64 : enable
#endif

#if SAMPLE_DOUBLE
    typedef double SampleReal;
#else
    typedef float SampleReal;
#endif

inline SampleReal sampleJitter(ulong cell, uint sample, uint axis) {
    ulong x = cell * 0x9E3779B97F4A7C15UL
            ^ ((ulong)sample * 0xBF58476D1CE4E5B9UL + (ulong)axis * 0x94D049BB133111EBUL);
    x ^= x >> 30; x *= 0xBF58476D1CE4E5B9UL;
    x ^= x >> 27; x *= 0x94D049BB133111EBUL;
    x ^= x >> 31;
    return (SampleReal)(x >> 11) * (SampleReal)(1.0 / 9007199254740992.0);
}

// Where in its cell a sample sits, as a fraction of a cell from its lower
// corner: the centre for one sample, else one point per stratum.
inline SampleReal sampleOffset(ulong cell, uint sample, uint axis) {
#if SAMPLES_SIDE <= 1
    return (SampleReal)0.5;
#else
    const uint stratum = axis == 0 ? sample % SAMPLES_SIDE : sample / SAMPLES_SIDE;
    return ((SampleReal)stratum + sampleJitter(cell, sample, axis)) / (SampleReal)SAMPLES_SIDE;
#endif
}

// The x axis is walked backwards, so row i holds real part
// min + width * (cells - 1 - i + offset); see CellGeometry.hpp.
inline Real samplePointReal(ulong cell, uint sample) {
    #pragma OPENCL FP_CONTRACT OFF
    const uint row = (uint)(cell / CELLS_PER_ROW);
    return (Real)(VIEW_MIN_RE + VIEW_CELL_W * ((SampleReal)(CELLS_PER_ROW - 1 - row) + sampleOffset(cell, sample, 0)));
}

inline Real samplePointImag(ulong cell, uint sample) {
    #pragma OPENCL FP_CONTRACT OFF
    const uint col = (uint)(cell % CELLS_PER_ROW);
    return (Real)(VIEW_MIN_IM + VIEW_CELL_W * ((SampleReal)col + sampleOffset(cell, sample, 1)));
}
// --------------------------------------------------------------------------


// One kernel, built twice: with CHECK to find which points escape, without it
// to count the visits of those that do. All state lives on the device between
// launches; the host only ever reads back how many points escaped.
//
//   zState     each orbit's z between launches, two Reals per work item
//   early      check pass: 1 once a point is known to have escaped before -k
//   list       check pass writes, count pass reads: the batch indices of the
//              points to count, packed densely so the counting pass's work
//              items are all busy
//   listCount  how many of those there are
//   firstCell  the batch's first cell; sample is which of SAMPLES_SIDE^2
//   firstGroup the first launch of a pass: start the orbit rather than resume
//   lastGroup  check pass: the orbit is complete, so record whether it escaped
//   markEarly  check pass: this launch ends at -k iterations
kernel void escape(global Real *zState, global uint *early, global uint *list, global uint *listCount,
                   const ulong firstCell, const uint sample, const uint itemsCurrent,
                   const uint iterationsCurrent, const uint firstGroup, const uint lastGroup, const uint markEarly,
                   const Real minx, const Real miny, const Real cellRealWidth, BANK_PARAMS) {

#if BANKS > 1
    // A private array of global pointers is legal OpenCL C 1.2. The host
    // splits the counts into BANKS allocations of ROWS_PER_BANK rows each.
    global unsigned int *banks[BANKS] = { BANK_LIST };
#endif

    private const uint id = get_global_id(0);

    // The global size is rounded up to a whole number of work groups.
    if (id >= itemsCurrent)
        return;

#if CHECK
    private const uint item = id;
#else
    private const uint item = list[id];
#endif

    private const ulong cell = firstCell + item;
    private Real zreal, zimag, creal, cimag;

#if JULIA
    // c is fixed; the sample is where z starts.
    creal = (Real)JULIA_R;
    cimag = (Real)JULIA_I;

    if (firstGroup) {
        zreal = samplePointReal(cell, sample);
        zimag = samplePointImag(cell, sample);
    } else {
        zreal = zState[id * 2 + 0];
        zimag = zState[id * 2 + 1];
    }
#else
    // The sample is c; every orbit starts at 0.
    creal = samplePointReal(cell, sample);
    cimag = samplePointImag(cell, sample);

    if (firstGroup) {
        zreal = 0;
        zimag = 0;
    } else {
        zreal = zState[id * 2 + 0];
        zimag = zState[id * 2 + 1];
    }
#endif

    private Real oneLess = (Real)(CELLS_PER_ROW - 1);

    // Points inside the main cardioid or the period two bulb never escape,
    // which is decidable in closed form, so the check pass skips them. It is
    // a property of z^2 + c over c, so only for the plain mandelbrot.
    private int interior = 0;
#if CHECK && CARDIOID && !JULIA && !defined(FORMULA)
    private Real cqr = creal - (Real)0.25;
    private Real cq = cqr * cqr + cimag * cimag;

    interior = (cq * (cq + cqr) <= (Real)0.25 * cimag * cimag) ||
               ((creal + 1) * (creal + 1) + cimag * cimag <= (Real)0.0625);
#endif

    for (private unsigned int i = 0; i < iterationsCurrent && !interior; ++i) {
        // z == 0 exactly is where a mandelbrot orbit starts: it is advanced but
        // never counted, and reaching it again mid-orbit means the orbit is a
        // cycle through the start, which can never escape. A julia orbit does
        // not start at zero, so for it zero is just a point.
#if JULIA
        private int atStart = 0;
#else
        private int atStart = (zreal == 0 && zimag == 0);
#endif

        // Guards the case where -cl-fast-relaxed-math lets the compiler assume
        // nans cannot occur; the escape test below already catches infinity.
        if (!isfinite(zreal) || !isfinite(zimag))
            break;

        // Escaped: the one test that ends an escaping orbit. The view decides
        // only which visits are recorded -- it used to end the orbit, which
        // misjudged orbits leaving it with |z| still under 2 and cut short any
        // that went out and came back. A z already past the radius when a
        // launch starts is how the previous launch left an escaped orbit, so
        // this also keeps it from being recorded twice.
        if (zreal * zreal + zimag * zimag > (Real)BAILOUT2)
            break;

        if (!atStart) {
#if !CHECK
            // Range checked while still floating point: converting an
            // out-of-range Real to int first is undefined behaviour.
            private Real visitedx = floor((zreal - minx) / cellRealWidth);
            private Real visitedy = floor((zimag - miny) / cellRealWidth);
            private int inView = visitedx >= 0 && visitedx <= oneLess && visitedy >= 0 && visitedy <= oneLess;

            // The first point recorded would be the sample itself -- c for the
            // mandelbrot, whose orbit is 0, c, ...; z0 for a julia set -- and
            // it is skipped, or every escaping sample would light its own cell
            // once and lay a flat wash over the whole set.
#if JULIA
            if (inView && !(firstGroup && i == 0))
#else
            if (inView && !(firstGroup && i == 1))
#endif
            {
                private unsigned int row = (unsigned int)visitedx;
                private unsigned int col = (unsigned int)visitedy;
#if BANKS > 1
                // Banks hold whole rows, so a write never straddles two
                // allocations; both divisions are by -D constants.
                atomic_inc(&banks[row / ROWS_PER_BANK]
                                 [(row % ROWS_PER_BANK) * CELLS_PER_ROW + col]);
#else
                atomic_inc(&counts0[row * CELLS_PER_ROW + col]);
#endif
            }
#endif
        } else if (i != 0) {
            break;
        }

#ifdef FORMULA
        {
            private Complex z = (Complex)(zreal, zimag);
            private const Complex c = (Complex)(creal, cimag);
            z = (FORMULA);
            zreal = z.x;
            zimag = z.y;
        }
#else
        // z = z^2 + c
        private Real oldReal = zreal;
        zreal = zreal * zreal - zimag * zimag;
        zimag = 2 * oldReal * zimag;

        zreal = zreal + creal;
        zimag = zimag + cimag;
#endif
    }

    zState[id * 2 + 0] = zreal;
    zState[id * 2 + 1] = zimag;

#if CHECK
    // Compared squared rather than through hypot(), which is slow and gives
    // nothing here. ANTI counts the points that stay bounded instead.
    private Real abs2 = zreal * zreal + zimag * zimag;
    private int escaped = ANTI ? abs2 <= (Real)BAILOUT2 : abs2 > (Real)BAILOUT2;

    // An escaped z stays escaped, so at the -k boundary "escaped" means
    // "escaped too soon", and the point is out for good.
    if (markEarly && escaped)
        early[id] = 1;

    if (lastGroup && escaped && !early[id]) {
        private const uint slot = atomic_inc(listCount);
        list[slot] = id;
    }
#endif
}
