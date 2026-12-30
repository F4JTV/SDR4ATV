// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

#include <string>

namespace sdr4atv {

// The engines (src/core, src/media, src/rx, the radios) do not know Qt's
// translations: they write English. This gives the text in the language of the
// interface, the variable parts included; unknown texts stay as they are.
QString engineText(const std::string& english);
// The same for several short texts separated by commas
QString engineList(const std::string& english);

} // namespace sdr4atv
