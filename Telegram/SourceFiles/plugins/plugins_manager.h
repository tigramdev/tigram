/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#pragma once

#include "plugins/plugins_types.h"
#include "rpl/event_stream.h"
#include "rpl/producer.h"

#include <QtCore/QVariant>
#include <memory>
#include <optional>
#include <utility>

namespace Plugins {

class Manager final {
public:
	static Manager &instance();

	void initialize();
	void shutdown();

	[[nodiscard]] bool isPythonRuntimeAvailable() const;
	[[nodiscard]] QString pluginsDir() const;
	[[nodiscard]] QString sdkDir() const;

	[[nodiscard]] std::vector<PluginInfo> plugins() const;
	[[nodiscard]] PluginInfo parseMetadata(const QString &filePath) const;

	bool installPluginFile(
		const QString &filePath,
		bool enable,
		QString *errorOut = nullptr);
	int installExamplePlugins(QString *errorOut = nullptr);
	bool setPluginEnabled(const QString &pluginId, bool enabled);
	void reloadAll();
	bool deletePlugin(const QString &pluginId);

	[[nodiscard]] bool safeMode() const;
	void setSafeMode(bool enabled);

	[[nodiscard]] std::vector<SettingItem> pluginSettings(
		const QString &pluginId) const;
	bool setPluginSetting(
		const QString &pluginId,
		const QString &key,
		const QVariant &value);
	bool triggerSettingClick(const QString &pluginId, int index);

	[[nodiscard]] QStringList pluginLogs(const QString &pluginId) const;
	void clearPluginLogs(const QString &pluginId);

	[[nodiscard]] std::vector<MenuItem> menuItems(
		const QString &menuType) const;
	bool triggerMenuItem(
		const QString &pluginId,
		const QString &itemId,
		const QString &contextJson = u"{}"_q);

	[[nodiscard]] SendHookResult dispatchSendMessage(
		int account,
		quint64 peerId,
		const QString &text);
	void dispatchMessageDeleted(
		quint64 peerId,
		qint64 msgId,
		const QString &text);
	void dispatchMessageEdited(
		quint64 peerId,
		qint64 msgId,
		const QString &oldText,
		const QString &newText);

	[[nodiscard]] rpl::producer<> changes() const;
	[[nodiscard]] rpl::producer<> starBalanceChanges() const;
	[[nodiscard]] rpl::producer<QString> userSentMessage() const;
	[[nodiscard]] std::optional<std::pair<qint64, qint32>> fakeCreditsBalance(
		bool ton) const;

private:
	Manager();
	~Manager();

	struct Impl;
	std::unique_ptr<Impl> _impl;
	rpl::event_stream<> _changes;
	rpl::event_stream<> _starBalanceChanges;
	rpl::event_stream<QString> _userSentMessage;
};

} // namespace Plugins
