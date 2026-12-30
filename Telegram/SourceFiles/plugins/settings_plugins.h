/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#pragma once

#include "rpl/producer.h"
#include "settings/settings_type.h"

namespace Settings {

[[nodiscard]] Type PluginsId();

// 0 = List, 1 = 2-column Cards
[[nodiscard]] int PluginsViewMode();
void TogglePluginsViewMode();
[[nodiscard]] rpl::producer<int> PluginsViewModeChanges();

} // namespace Settings
