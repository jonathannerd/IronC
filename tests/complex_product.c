// Clang can lower complex multiplication to compiler runtime calls even at
// -O0. A static ELF link has no compiler runtime. These test partner functions
// cover the finite operands in atomic_complex.c, with no libm dependencies.
float _Complex __mulsc3(float a, float b, float c, float d) {
    return __builtin_complex(a * c - b * d, a * d + b * c);
}

double _Complex __muldc3(double a, double b, double c, double d) {
    return __builtin_complex(a * c - b * d, a * d + b * c);
}
