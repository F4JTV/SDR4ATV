/*
 * Minimal GNU Radio compatibility layer for SDR4ATV.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef SDR4ATV_GR_COMPAT_GR_COMPLEX_H
#define SDR4ATV_GR_COMPAT_GR_COMPLEX_H
#include <complex>
typedef std::complex<float> gr_complex;
typedef std::complex<double> gr_complexd;
#endif
