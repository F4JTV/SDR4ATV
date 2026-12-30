/*
 * Minimal GNU Radio compatibility layer for SDR4ATV.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef SDR4ATV_GR_COMPAT_ATTRIBUTES_H
#define SDR4ATV_GR_COMPAT_ATTRIBUTES_H
#define __GR_ATTR_EXPORT
#define __GR_ATTR_IMPORT
#define __GR_ATTR_ALIGNED(x) alignas(x)
#endif
