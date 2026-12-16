//===========================================================================//
///
/// Copyright Jim Carty © 2020-2021
///
/// This file is subject to the terms and conditions defined in file
/// 'LICENSE.txt', which is part of this source code package.
///
//===========================================================================//

#ifndef SRC_FORMULAS_HPP_
#define SRC_FORMULAS_HPP_

#include <cstdlib>
#include <string>

// The iteration a render runs, for -f.
//
// A formula is an OpenCL C expression in z and c, both complex, giving the
// next z. Complex values are two-vectors (re, im), so +, - and componentwise
// functions such as fabs already behave; EscapeKernel.cl supplies the rest:
//
//   cmul(a, b)  csqr(a)  cdiv(a, b)  crecip(a)  conj(a)  cpow(a, n)
//   cpowr(a, p) cexp(a)  clog(a)     csin(a)    ccos(a)  csinh(a)  ccosh(a)
//   cscale(a, k)  cabs2(a)  cmod(a)  carg(a)  CPLX(re, im)  I
//
// so the mandelbrot is "csqr(z) + c" and the burning ship
// "csqr(fabs(z)) + c". The expression is compiled into the kernel, so it runs
// at full speed, and a mistake in it is reported with the compiler's log.

struct FormulaPreset {
    const char* name;
    const char* expression;   // empty: the built in z^2 + c, cardioid test on
    const char* description;
};

static const FormulaPreset FORMULA_PRESETS[] = {
    { "mandelbrot",    "",                                                            "z^2 + c, the classic (default)" },
    { "burningship",   "csqr(fabs(z)) + c",                                           "(|re z| + i|im z|)^2 + c" },
    { "tricorn",       "csqr(conj(z)) + c",                                           "conj(z)^2 + c, the mandelbar" },
    { "celtic",        "(Complex)(fabs(z.x * z.x - z.y * z.y), 2 * z.x * z.y) + c",   "|re z^2| + i im z^2 + c" },
    { "perpendicular", "(Complex)(z.x * z.x - z.y * z.y, -2 * fabs(z.x) * z.y) + c",  "the perpendicular mandelbrot" },
    { "heart",         "(Complex)(z.x * z.x - z.y * z.y, 2 * fabs(z.x) * z.y) + c",   "the mandelbrot heart" },
};

// Resolves a -f argument: a preset name, "multibrotN" for z^N + c, or else
// the argument itself taken as an expression. Returns false if a name looked
// like a preset but was malformed.
inline bool resolveFormula(const std::string& arg, std::string& expression, bool& builtin) {
    for (const FormulaPreset& p : FORMULA_PRESETS) {
        if (arg == p.name) {
            expression = p.expression;
            builtin = expression.empty();
            return true;
        }
    }

    if (arg.compare(0, 9, "multibrot") == 0) {
        const std::string power = arg.substr(9);
        char* end = NULL;
        const long n = power.empty() ? 0 : std::strtol(power.c_str(), &end, 10);

        if (power.empty() || *end != '\0' || n < 2 || n > 64)
            return false;

        expression = "cpow(z, " + power + ") + c";
        builtin = false;
        return true;
    }

    expression = arg;
    builtin = false;
    return true;
}

// The presets as usage text, one per line.
inline std::string formulaPresetList() {
    std::string out;

    for (const FormulaPreset& p : FORMULA_PRESETS) {
        std::string name = p.name;
        name.resize(14, ' ');
        out += "\t\t   " + name + p.description + "\n";
    }

    return out;
}

#endif // SRC_FORMULAS_HPP_
