/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#pragma once

#include "plugins/plugins_types.h"

#include <QtCore/QString>

namespace Window {
class SessionController;
} // namespace Window

namespace Plugins {

[[nodiscard]] bool IsPluginFilename(const QString &filename);

void OpenPluginFileDialog(not_null<Window::SessionController*> controller);
void OpenPluginsFolder();
void ShowInstallPluginBox(
	not_null<Window::SessionController*> controller,
	const QString &filePath);
void ShowPluginInfoBox(
	not_null<Window::SessionController*> controller,
	const PluginInfo &info);
void ShowPluginSettingsBox(
	not_null<Window::SessionController*> controller,
	const QString &pluginId,
	const QString &pluginName);
void ShowPluginLogsBox(
	not_null<Window::SessionController*> controller,
	const QString &pluginId,
	const QString &pluginName);

} // namespace Plugins
