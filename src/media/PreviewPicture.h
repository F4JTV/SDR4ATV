// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QImage>

namespace sdr4atv {

// Small picture for the preview, with its place in the programme.
struct PreviewPicture {
    QImage image;
    double time = 0.0; // seconds
};

} // namespace sdr4atv
