// SPDX-License-Identifier: GPL-3.0-or-later
//
// What the automatic teletext pages say about an analogue transmission.
#pragma once

#include "../teletext/AutomaticPages.h"
#include "ModulatorConfig.h"

namespace sdr4atv {

TeletextInfo analogTeletextInfo(const AnalogConfig& cfg, const std::string& version);

} // namespace sdr4atv
