#ifndef MIBTUBE_MATH_H
#define MIBTUBE_MATH_H
#define NAN __builtin_nanf("")
#define INFINITY __builtin_inff()
#define HUGE_VAL __builtin_huge_val()
#define isnan(x) __builtin_isnan(x)
#define isinf(x) __builtin_isinf(x)
#define isfinite(x) __builtin_isfinite(x)
#define signbit(x) __builtin_signbit(x)
#define M_PI 3.14159265358979323846
#define M_SQRT2 1.41421356237309504880
#define M_SQRT1_2 0.70710678118654752440
#define M_LN2 0.69314718055994530942
#define M_LN10 2.30258509299404568402
#define M_LOG2_10 3.32192809488736234787
#define M_PHI 1.61803398874989484820
#define M_PI_2 1.57079632679489661923
#define M_E 2.7182818284590452354
double floor(double), ceil(double), sqrt(double), pow(double, double), fmod(double, double), cos(double), acos(double), fabs(double);
double sin(double), tan(double), asin(double), atan(double), atan2(double, double), exp(double), exp2(double), log(double);
double log2(double), log10(double), ldexp(double, int), frexp(double, int *), hypot(double, double), cbrt(double), copysign(double, double);
double rint(double), round(double), trunc(double), sinh(double), cosh(double), tanh(double), erf(double), modf(double, double *);
float sinf(float), cosf(float), tanf(float), atanf(float), atan2f(float, float), sqrtf(float), powf(float, float), expf(float);
float exp2f(float), logf(float), log2f(float), log10f(float), floorf(float), ceilf(float), fabsf(float), cbrtf(float);
float ldexpf(float, int), roundf(float), truncf(float), rintf(float), fmodf(float, float), copysignf(float, float);
long lrint(double), lrintf(float), lround(double), lroundf(float);
long long llrint(double), llrintf(float), llround(double);
double fmin(double, double), fmax(double, double);
double scalbn(double, int), j1(double);
#define FP_NAN 0
#define FP_INFINITE 1
#define FP_ZERO 2
#define FP_SUBNORMAL 3
#define FP_NORMAL 4
#define fpclassify(x) __builtin_fpclassify(FP_NAN, FP_INFINITE, FP_NORMAL, FP_SUBNORMAL, FP_ZERO, x)
float fminf(float, float), fmaxf(float, float), hypotf(float, float);
#endif
