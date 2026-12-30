/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#pragma once

#include "rpl/producer.h"

#include <QtCore/QString>
#include <vector>

namespace Window {
class Controller;
class SessionController;
} // namespace Window

namespace MakuGram::FolderRail {

struct RailItem {
	QString id;
	QString type;   // news, contacts, calls, saved, archive, settings, tigram_settings, plugins, ghost, night_mode, open_chat, custom
	QString label;
	QString icon;   // filter:<name> or emoji or path
	QString target; // @username / id / URL / path
	bool enabled = true;

	bool operator==(const RailItem &other) const = default;
};

[[nodiscard]] std::vector<RailItem> Items();
void SetItems(const std::vector<RailItem> &items);
[[nodiscard]] rpl::producer<> Changes();
[[nodiscard]] std::vector<RailItem> SystemPresets();
void ExecuteItem(
	not_null<Window::SessionController*> controller,
	const RailItem &item);
void ShowAddShortcutBox(
	not_null<Window::SessionController*> controller,
	const QString &editId = QString());

// Compact peer lists (Hidden Chats, Contacts, Pickers)
[[nodiscard]] bool CompactPeerLists();
void SetCompactPeerLists(bool enabled);
[[nodiscard]] rpl::producer<bool> CompactPeerListsChanges();

// Left sidebar item sizing: 0 = full (1/1), 1 = half (1/2), 2 = third (1/3)
[[nodiscard]] int SidebarItemSpan(const QString &id);
void SetSidebarItemSpan(const QString &id, int span);
[[nodiscard]] bool IsSidebarItemHalf(const QString &id);
void SetSidebarItemHalf(const QString &id, bool half);
[[nodiscard]] rpl::producer<> SidebarLayoutChanges();

// exteraGram-style download speed boost: 0 = Standard, 1 = Fast, 2 = Extreme
[[nodiscard]] int DownloadSpeedBoost();
void SetDownloadSpeedBoost(int mode);

// Local chat filter flags: Bit 0 = OwnedByMe, Bit 1 = AdminByMe, Bit 2 = SyntheticGroupsInTL
[[nodiscard]] quint16 FolderLocalFlags(quint64 accountId, int filterId);
void SetFolderLocalFlags(quint64 accountId, int filterId, quint16 mask);

// Custom API ID / Hash ("Для опытных")
[[nodiscard]] bool UseCustomApiCredentials();
[[nodiscard]] int EffectiveApiId();
[[nodiscard]] QString EffectiveApiHash();
[[nodiscard]] int CustomApiId();
[[nodiscard]] QString CustomApiHash();
void SetCustomApiCredentials(bool enabled, int apiId, const QString &apiHash);
void BindAccountApiCredentialsIfUnset(quint64 accountId);
[[nodiscard]] int AccountApiId(quint64 accountId);
[[nodiscard]] QString AccountApiHash(quint64 accountId);
[[nodiscard]] rpl::producer<> ApiCredentialsChanges();
void ShowApiCredentialsBox(not_null<Window::Controller*> window);

// Custom user keyboard shortcuts
struct CustomShortcut {
	QString id;
	QString label;
	QString sequence; // QKeySequence::PortableText
	QString action;   // open_chat, toggle_ghost, toggle_theme, open_settings, open_plugins, open_news, open_archive, toggle_unread, lock_app, custom_path
	QString target;

	bool operator==(const CustomShortcut &other) const = default;
};
[[nodiscard]] std::vector<CustomShortcut> CustomShortcuts();
void SetCustomShortcuts(const std::vector<CustomShortcut> &items);
[[nodiscard]] rpl::producer<> CustomShortcutsChanges();
void InstallCustomShortcutsFilter();
void ShowCustomShortcutEditorBox(
	not_null<Window::SessionController*> controller,
	int editIndex = -1);

// Startup password lock ("Требовать пароль при запуске")
[[nodiscard]] bool StartupPasswordEnabled();
[[nodiscard]] bool HasStartupPassword();
void SetStartupPassword(const QString &plainPassword);
void SetStartupPasswordEnabled(bool enabled);
[[nodiscard]] bool VerifyStartupPassword(const QString &plainPassword);
void MarkInternalScaleRestart();
[[nodiscard]] bool ConsumeInternalScaleRestart();
void ShowStartupPasswordSetupBox(
	not_null<Window::SessionController*> controller,
	Fn<void(bool)> onDone = nullptr);
void InstallStartupLockOverlay(not_null<Window::Controller*> window);

// Persistent Ghost Mode local-read tracking
[[nodiscard]] qint64 GhostLocalReadTill(quint64 accountId, quint64 peerId);
void SetGhostLocalReadTill(quint64 accountId, quint64 peerId, qint64 msgId);
void ClearGhostLocalRead(quint64 accountId, quint64 peerId);
void FlushGhostLocalReadNow();

// Full .tigram settings backup & restore
[[nodiscard]] bool ExportAllTiGramSettings(
	const QString &filePath,
	QString *outError = nullptr);
[[nodiscard]] bool ImportAllTiGramSettings(
	const QString &filePath,
	QString *outError = nullptr);

} // namespace MakuGram::FolderRail
