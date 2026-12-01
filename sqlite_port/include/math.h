#ifndef ZZOS_SQLITE_MATH_H
#define ZZOS_SQLITE_MATH_H
#define isnan(value) __builtin_isnan(value)
#define isinf(value) __builtin_isinf(value)
#define signbit(value) __builtin_signbit(value)
#define HUGE_VAL (__builtin_huge_val())
#define INFINITY (__builtin_inff())
double fabs(double);
#endif
