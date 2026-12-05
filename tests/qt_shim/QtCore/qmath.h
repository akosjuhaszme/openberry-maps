#ifndef TEST_QT_SHIM_QMATH_H
#define TEST_QT_SHIM_QMATH_H

#include <cmath>

inline double qSin(double value) { return std::sin(value); }
inline double qCos(double value) { return std::cos(value); }
inline double qAtan2(double y, double x) { return std::atan2(y, x); }
inline double qSqrt(double value) { return std::sqrt(value); }

#endif
