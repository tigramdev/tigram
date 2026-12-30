/*
This file is part of MakuGram,
a custom Telegram Desktop client fork.
*/
#pragma once

#include "base/required.h"
#include "settings/settings_type.h"

namespace Window {
class SessionController;
} // namespace Window

namespace Settings {

[[nodiscard]] Type MakuGramId();

} // namespace Settings

namespace MakuGram::SettingsBoxes {

void ShowSpamFilter(not_null<Window::SessionController*> controller);
void ShowHiddenUsers(not_null<Window::SessionController*> controller);
void ShowFullHiddenUsers(not_null<Window::SessionController*> controller);
void ShowNewbiePeriod(not_null<Window::SessionController*> controller);
void ShowLiveWallpapers(not_null<Window::SessionController*> controller);
void ShowFavoritePeers(not_null<Window::SessionController*> controller);
void ShowContextMenu(not_null<Window::SessionController*> controller);
void ShowRecentReadPosts(not_null<Window::SessionController*> controller);
void ShowUiStyle(not_null<Window::SessionController*> controller);

} // namespace MakuGram::SettingsBoxes
