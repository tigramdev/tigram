/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#pragma once

#include <QtCore/QString>
#include <QtCore/QStringList>
#include <vector>

namespace Plugins {

struct PluginInfo {
	QString id;
	QString name;
	QString description;
	QString author;
	QString version;
	QString minVersion;
	QString icon;
	QString filePath;
	QStringList requirements;
	bool enabled = false;
	bool loaded = false;
	QString error;
};

struct SettingItem {
	int index = 0;
	QString type; // header, divider, switch, input, edit_text, selector, text
	QString key;
	QString text;
	QString subtext;
	QString hint;
	bool accent = false;
	bool red = false;
	bool multiline = false;
	int maxLength = 256;
	QStringList items;
	bool boolValue = false;
	int intValue = 0;
	QString stringValue;
};

struct MenuItem {
	QString pluginId;
	QString itemId;
	QString menuType; // drawer_menu, message_context_menu, etc.
	QString text;
	QString subtext;
	QString icon;
	int priority = 0;
};

struct SendHookResult {
	enum class Strategy {
		Default,
		Cancel,
		Modify,
		ModifyFinal,
	};
	Strategy strategy = Strategy::Default;
	QString text;
};

} // namespace Plugins
