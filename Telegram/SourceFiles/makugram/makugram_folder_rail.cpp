/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#include "makugram/makugram_folder_rail.h"

#include "ayu/ayu_settings.h"
#include "ayu/ui/settings/settings_main.h"
#include "base/event_filter.h"
#include "boxes/connection_box.h"
#include "boxes/contacts_box.h"
#include "calls/calls_box_controller.h"
#include "config.h"
#include "core/application.h"
#include "core/click_handler_types.h"
#include "core/core_settings.h"
#include "core/shortcuts.h"
#include "core/version.h"
#include "data/data_folder.h"
#include "data/data_peer.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "dialogs/dialogs_indexed_list.h"
#include "dialogs/dialogs_main_list.h"
#include "dialogs/dialogs_row.h"
#include "history/history.h"
#include "lang/lang_keys.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "mainwindow.h"
#include "makugram/makugram_icon_pack.h"
#include "makugram/makugram_lang.h"
#include "makugram/makugram_settings.h"
#include "plugins/plugins_manager.h"
#include "plugins/settings_plugins.h"
#include "rpl/event_stream.h"
#include "settings/settings_common.h"
#include "storage/localstorage.h"
#include "storage/storage_domain.h"
#include "ui/boxes/confirm_box.h"
#include "ui/boxes/single_choice_box.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/fields/password_input.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "window/themes/window_theme.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"
#include "window/window_session_controller_link_info.h"

#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QtCore/QCryptographicHash>
#include <QtCore/QDateTime>
#include <QtCore/QDir>
#include <QtCore/QDirIterator>
#include <QtCore/QFile>
#include <QtCore/QFileInfo>
#include <QtCore/QHash>
#include <QtCore/QJsonArray>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPointer>
#include <QtCore/QProcess>
#include <QtCore/QRandomGenerator>
#include <QtCore/QSaveFile>
#include <QtCore/QSettings>
#include <QtCore/QSet>
#include <QtCore/QTimer>
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtGui/QKeyEvent>
#include <QtGui/QKeySequence>
#include <QtWidgets/QApplication>

namespace MakuGram::FolderRail {
namespace {

bool gLoaded = false;
std::vector<RailItem> gItems;
rpl::event_stream<> gChanges;

bool gExtraLoaded = false;
bool gCompactPeerLists = true;
rpl::event_stream<bool> gCompactPeerListsChanges;
QHash<QString, int> gSidebarSpans;
rpl::event_stream<> gSidebarLayoutChanges;
int gDownloadSpeedBoost = 1;
bool gUseCustomApi = false;
int gCustomApiId = 0;
QString gCustomApiHash;
rpl::event_stream<> gApiChanges;

void EnsureExtraLoaded() {
	if (gExtraLoaded) {
		return;
	}
	gExtraLoaded = true;
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	gCompactPeerLists = s.value(u"compactPeerLists"_q, true).toBool();
	gDownloadSpeedBoost = std::clamp(s.value(u"downloadSpeedBoost"_q, 1).toInt(), 0, 2);
	gUseCustomApi = s.value(u"useCustomApi"_q, false).toBool();
	gCustomApiId = s.value(u"customApiId"_q, 0).toInt();
	gCustomApiHash = s.value(u"customApiHash"_q, QString()).toString().trimmed();
	for (const auto &id : s.value(u"sidebarHalfIds"_q).toStringList()) {
		if (!id.isEmpty()) gSidebarSpans.insert(id, 1);
	}
	for (const auto &entry : s.value(u"sidebarItemSpans"_q).toStringList()) {
		const auto sep = entry.lastIndexOf(':');
		if (sep <= 0) continue;
		const auto id = entry.left(sep);
		const auto span = std::clamp(entry.mid(sep + 1).toInt(), 0, 2);
		if (span > 0) gSidebarSpans.insert(id, span);
		else gSidebarSpans.remove(id);
	}
}

void SaveSidebarSpans() {
	QStringList out;
	out.reserve(gSidebarSpans.size());
	for (auto it = gSidebarSpans.constBegin(); it != gSidebarSpans.constEnd(); ++it) {
		if (it.value() > 0) {
			out.push_back(it.key() + ':' + QString::number(it.value()));
		}
	}
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	s.setValue(u"sidebarItemSpans"_q, out);
	// Keep legacy key cleared once migrated.
	s.remove(u"sidebarHalfIds"_q);
}

void EnsureLoaded() {
	if (gLoaded) {
		return;
	}
	gLoaded = true;
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	const auto raw = s.value(u"folderRailItemsJson"_q).toByteArray();
	if (raw.isEmpty()) {
		return;
	}
	const auto doc = QJsonDocument::fromJson(raw);
	if (!doc.isArray()) {
		return;
	}
	for (const auto &val : doc.array()) {
		const auto o = val.toObject();
		RailItem item;
		item.id = o.value(u"id"_q).toString();
		item.type = o.value(u"type"_q).toString();
		item.label = o.value(u"label"_q).toString();
		item.icon = o.value(u"icon"_q).toString();
		item.target = o.value(u"target"_q).toString();
		item.enabled = o.value(u"enabled"_q).toBool(true);
		if (!item.id.isEmpty() && !item.type.isEmpty()) {
			gItems.push_back(std::move(item));
		}
	}
}

void Save() {
	QJsonArray arr;
	for (const auto &it : gItems) {
		QJsonObject o;
		o.insert(u"id"_q, it.id);
		o.insert(u"type"_q, it.type);
		o.insert(u"label"_q, it.label);
		o.insert(u"icon"_q, it.icon);
		o.insert(u"target"_q, it.target);
		o.insert(u"enabled"_q, it.enabled);
		arr.push_back(o);
	}
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	s.setValue(u"folderRailItemsJson"_q, QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

void UpsertItem(const RailItem &item) {
	auto list = Items();
	bool found = false;
	for (auto &x : list) {
		if (x.id == item.id) {
			x = item;
			found = true;
			break;
		}
	}
	if (!found) {
		list.push_back(item);
	}
	SetItems(list);
}

void ShowShortcutEditorBox(
		not_null<Window::SessionController*> controller,
		const RailItem &initial,
		bool isNew) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(Tr::Value(
			isNew ? QString::fromUtf8("Настройка ярлыка") : QString::fromUtf8("Изменить ярлык"),
			isNew ? u"Shortcut details"_q : u"Edit shortcut"_q));
		const auto container = box->verticalLayout();
		const auto labelField = container->add(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				Tr::Value(QString::fromUtf8("Название"), u"Label"_q),
				initial.label),
			st::boxRowPadding);
		const auto iconField = container->add(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				Tr::Value(QString::fromUtf8("Значок (выберите ниже, эмодзи или путь)"), u"Icon (pick below, emoji or path)"_q),
				initial.icon),
			st::boxRowPadding);

		const auto grid = container->add(object_ptr<Ui::RpWidget>(container), st::boxRowPadding);
		const auto keys = IconPack::FolderIconKeys();
		constexpr auto kCols = 8;
		const auto cell = 34;
		const auto rows = (int(keys.size()) + kCols - 1) / kCols;
		grid->resize(kCols * cell, rows * cell);
		const auto btns = std::make_shared<std::vector<Ui::RippleButton*>>();
		for (int i = 0; i < int(keys.size()); ++i) {
			const auto fullKey = u"filter:"_q + keys[i];
			auto *b = Ui::CreateChild<Ui::RippleButton>(grid, st::defaultRippleAnimation);
			b->resize(cell - 4, cell - 4);
			b->move((i % kCols) * cell + 2, (i / kCols) * cell + 2);
			b->setCursor(style::cur_pointer);
			b->paintRequest() | rpl::on_next([=] {
				auto p = QPainter(b);
				auto hq = PainterHighQualityEnabler(p);
				const auto sel = (iconField->getLastText().trimmed().compare(fullKey, Qt::CaseInsensitive) == 0);
				if (sel || b->isOver()) {
					p.setPen(Qt::NoPen);
					auto bg = sel ? st::activeButtonBg->c : st::windowBgOver->c;
					if (sel) bg.setAlphaF(0.22);
					p.setBrush(bg);
					p.drawRoundedRect(b->rect(), 8, 8);
				}
				IconPack::PaintIcon(p, b->rect().adjusted(6, 6, -6, -6), u"custom"_q, fullKey, st::windowSubTextFg->c, st::windowActiveTextFg->c, sel);
			}, b->lifetime());
			b->setClickedCallback([=] {
				iconField->setText(fullKey);
				for (auto *o : *btns) o->update();
			});
			btns->push_back(b);
		}

		const auto needTarget = (initial.type == u"custom"_q || initial.type == u"open_chat"_q);
		Ui::InputField *targetField = nullptr;
		if (needTarget) {
			targetField = container->add(
				object_ptr<Ui::InputField>(
					container,
					st::defaultInputField,
					Tr::Value(QString::fromUtf8("Куда ведёт (@username, peer:ID, URL, tg://, путь)"), u"Target (@username, peer:ID, URL, tg://, path)"_q),
					initial.target),
				st::boxRowPadding);
		}

		if (!isNew) {
			box->addLeftButton(Tr::Value(QString::fromUtf8("Удалить"), u"Delete"_q), [=] {
				auto list = Items();
				std::erase_if(list, [&](const RailItem &x) { return x.id == initial.id; });
				SetItems(list);
				box->closeBox();
			});
		}

		box->addButton(tr::lng_settings_save(), [=] {
			RailItem updated = initial;
			updated.label = labelField->getLastText().trimmed();
			updated.icon = iconField->getLastText().trimmed();
			if (targetField) {
				updated.target = targetField->getLastText().trimmed();
			}
			if (updated.label.isEmpty()) {
				updated.label = updated.target.isEmpty() ? QString::fromUtf8("Ярлык") : updated.target;
			}
			if (updated.icon.isEmpty()) {
				updated.icon = u"filter:favorite"_q;
			}
			updated.enabled = true;
			UpsertItem(updated);
			Ui::Toast::Show(QString::fromUtf8("Ярлык сохранён"));
			box->closeBox();
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void ShowPeerPickerForShortcut(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(Tr::Value(QString::fromUtf8("Выберите чат"), u"Choose a chat"_q));
		const auto container = box->verticalLayout();
		const auto searchField = container->add(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				Tr::Value(QString::fromUtf8("Поиск человека, группы или канала..."), u"Search peer..."_q)),
			st::boxRowPadding);
		const auto listWrap = container->add(object_ptr<Ui::VerticalLayout>(container));

		const auto rebuild = [=](const QString &qRaw) {
			listWrap->clear();
			const auto q = qRaw.trimmed().toLower();
			const auto &all = controller->session().data().chatsList()->indexed()->all();
			int added = 0;
			for (const auto &row : all) {
				const auto h = row->history();
				if (!h || !h->peer) continue;
				const auto peer = h->peer;
				const auto name = peer->name();
				const auto uname = peer->username();
				if (!q.isEmpty()
					&& !name.toLower().contains(q)
					&& !uname.toLower().contains(q)) {
					continue;
				}
				const auto subtitle = uname.isEmpty() ? name : (name + u" (@"_q + uname + u")"_q);
				const auto *icon = peer->isUser()
					? &st::menuIconProfile
					: (peer->isChannel() ? &st::menuIconChannel : &st::menuIconGroups);
				const auto btn = listWrap->add(object_ptr<Ui::SettingsButton>(
					listWrap,
					rpl::single(subtitle),
					st::settingsButtonLightNoIcon));
				btn->setClickedCallback([=] {
					RailItem item;
					item.id = u"rail_peer_%1_%2"_q
						.arg(peer->id.value)
						.arg(QDateTime::currentMSecsSinceEpoch());
					item.type = u"open_chat"_q;
					item.label = name.left(14);
					item.target = uname.isEmpty()
						? u"peer:%1"_q.arg(peer->id.value)
						: (u"@"_q + uname);
					item.icon = peer->isUser()
						? u"filter:private"_q
						: (peer->isChannel() ? u"filter:channels"_q : u"filter:groups"_q);
					item.enabled = true;
					box->closeBox();
					ShowShortcutEditorBox(controller, item, true);
				});
				(void)icon;
				if (++added >= 60) break;
			}
			if (added == 0) {
				listWrap->add(
					object_ptr<Ui::FlatLabel>(
						listWrap,
						Tr::Value(QString::fromUtf8("Ничего не найдено"), u"Nothing found"_q),
						st::boxDividerLabel),
					st::boxRowPadding);
			}
			listWrap->resizeToWidth(box->width() > 0 ? box->width() : st::boxWidth);
		};
		rebuild(QString());
		searchField->changes() | rpl::on_next([=] {
			rebuild(searchField->getLastText());
		}, searchField->lifetime());
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void ShowSystemPresetPicker(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(Tr::Value(QString::fromUtf8("Системное меню"), u"System menu"_q));
		const auto container = box->verticalLayout();
		for (const auto &preset : SystemPresets()) {
			const auto copy = preset;
			const auto btn = container->add(object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(copy.label),
				st::settingsButtonNoIcon));
			btn->setClickedCallback([=] {
				auto item = copy;
				item.id = u"rail_%1_%2"_q.arg(copy.type).arg(QDateTime::currentMSecsSinceEpoch());
				item.enabled = true;
				box->closeBox();
				ShowShortcutEditorBox(controller, item, true);
			});
		}
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

} // namespace

std::vector<RailItem> Items() {
	EnsureLoaded();
	return gItems;
}

void SetItems(const std::vector<RailItem> &items) {
	EnsureLoaded();
	if (gItems != items) {
		gItems = items;
		Save();
		gChanges.fire({});
	}
}

rpl::producer<> Changes() {
	return gChanges.events();
}

std::vector<RailItem> SystemPresets() {
	return {
		{ u"sys_news"_q, u"news"_q, QString::fromUtf8("Лента"), u"filter:channels"_q, {}, true },
		{ u"sys_contacts"_q, u"contacts"_q, QString::fromUtf8("Контакты"), u"filter:private"_q, {}, true },
		{ u"sys_calls"_q, u"calls"_q, QString::fromUtf8("Звонки"), u"filter:groups"_q, {}, true },
		{ u"sys_saved"_q, u"saved"_q, QString::fromUtf8("Избранное"), u"filter:favorite"_q, {}, true },
		{ u"sys_archive"_q, u"archive"_q, QString::fromUtf8("Архив"), u"filter:note"_q, {}, true },
		{ u"sys_proxy"_q, u"proxy"_q, QString::fromUtf8("Прокси"), u"filter:trade"_q, {}, true },
		{ u"sys_summary"_q, u"system_summary"_q, QString::fromUtf8("Сводка"), u"filter:book"_q, {}, true },
		{ u"sys_settings"_q, u"settings"_q, QString::fromUtf8("Настр."), u"filter:work"_q, {}, true },
		{ u"sys_tigram"_q, u"tigram_settings"_q, u"TiGram"_q, u"filter:crown"_q, {}, true },
		{ u"sys_plugins"_q, u"plugins"_q, QString::fromUtf8("Плагины"), u"filter:bots"_q, {}, true },
		{ u"sys_ghost"_q, u"ghost"_q, QString::fromUtf8("Призрак"), u"filter:mask"_q, {}, true },
		{ u"sys_theme"_q, u"night_mode"_q, QString::fromUtf8("Тема"), u"filter:light"_q, {}, true },
	};
}

void ExecuteItem(
		not_null<Window::SessionController*> controller,
		const RailItem &item) {
	const auto &t = item.type;
	if (t == u"news"_q) {
		controller->window().hideSettingsAndLayer();
		controller->openNews();
	} else if (t == u"contacts"_q) {
		controller->show(PrepareContactsBox(controller));
	} else if (t == u"calls"_q) {
		::Calls::ShowCallsBox(controller);
	} else if (t == u"saved"_q) {
		controller->showPeerHistory(controller->session().user());
	} else if (t == u"archive"_q) {
		if (const auto folder = controller->session().data().folder(Data::Folder::kId)) {
			controller->openFolder(folder);
		}
	} else if (t == u"proxy"_q) {
		controller->show(ProxiesBoxController::CreateOwningBox(&controller->session().account()));
	} else if (t == u"system_summary"_q) {
		const auto plugins = Plugins::Manager::instance().plugins();
		int enabledPlugins = 0;
		for (const auto &p : plugins) {
			if (p.enabled) ++enabledPlugins;
		}
		const auto text = QString::fromUtf8("TiGram Desktop v%1\n• Аккаунтов: %2\n• Плагинов: %3 / %4 активно")
			.arg(QString::fromLatin1(AppVersionStr))
			.arg(int(Core::App().domain().accounts().size()))
			.arg(enabledPlugins)
			.arg(int(plugins.size()));
		controller->show(Ui::MakeInformBox(text));
	} else if (t == u"settings"_q) {
		controller->showSettings();
	} else if (t == u"tigram_settings"_q) {
		controller->showSettings(::Settings::AyuMain::Id());
	} else if (t == u"plugins"_q) {
		controller->showSettings(::Settings::PluginsId());
	} else if (t == u"ghost"_q) {
		auto &g = AyuSettings::ghost(&controller->session());
		g.setGhostModeEnabled(!g.isGhostModeActive());
	} else if (t == u"night_mode"_q) {
		Window::Theme::ToggleNightMode();
	} else if (t == u"open_chat"_q) {
		auto clean = item.target.trimmed();
		if (clean.startsWith(u"peer:"_q, Qt::CaseInsensitive)) {
			bool ok = false;
			const auto rawId = clean.mid(5).toULongLong(&ok);
			if (ok) {
				if (const auto peer = controller->session().data().peerLoaded(PeerId(rawId))) {
					controller->window().hideSettingsAndLayer();
					controller->showPeerHistory(peer);
					return;
				}
			}
		}
		if (clean.startsWith('@')) clean.remove(0, 1);
		if (!clean.isEmpty()) {
			controller->showPeerByLink(Window::PeerByLinkInfo{ .usernameOrId = clean });
		}
	} else if (t == u"custom"_q) {
		const auto target = item.target.trimmed();
		if (target.isEmpty()) return;
		if (target.startsWith(u"peer:"_q, Qt::CaseInsensitive)) {
			bool ok = false;
			const auto rawId = target.mid(5).toULongLong(&ok);
			if (ok) {
				if (const auto peer = controller->session().data().peerLoaded(PeerId(rawId))) {
					controller->window().hideSettingsAndLayer();
					controller->showPeerHistory(peer);
					return;
				}
			}
		}
		if (target.startsWith(u"tg://"_q, Qt::CaseInsensitive)) {
			UrlClickHandler::Open(target);
		} else if (target.startsWith(u"http://"_q, Qt::CaseInsensitive)
			|| target.startsWith(u"https://"_q, Qt::CaseInsensitive)) {
			QDesktopServices::openUrl(QUrl(target));
		} else if (target.startsWith('@')) {
			controller->showPeerByLink(Window::PeerByLinkInfo{ .usernameOrId = target.mid(1) });
		} else if (target.endsWith(u".exe"_q, Qt::CaseInsensitive)
			|| target.endsWith(u".bat"_q, Qt::CaseInsensitive)) {
			QProcess::startDetached(target, {});
		} else {
			QDesktopServices::openUrl(QUrl::fromLocalFile(target));
		}
	}
}

void ShowAddShortcutBox(
		not_null<Window::SessionController*> controller,
		const QString &editId) {
	if (!editId.isEmpty()) {
		for (const auto &it : Items()) {
			if (it.id == editId) {
				ShowShortcutEditorBox(controller, it, false);
				return;
			}
		}
	}
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(Tr::Value(QString::fromUtf8("Создать ярлык"), u"Create shortcut"_q));
		const auto c = box->verticalLayout();

		const auto addOption = [&](const QString &title, const style::icon *icon, Fn<void()> action) {
			const auto btn = ::Settings::AddButtonWithIcon(
				c,
				rpl::single(title),
				st::settingsButton,
				{ icon });
			btn->setClickedCallback([=] {
				box->closeBox();
				action();
			});
		};

		addOption(QString::fromUtf8("Лента (Новости)"), &st::menuIconNews, [=] {
			RailItem item;
			item.id = u"rail_news_%1"_q.arg(QDateTime::currentMSecsSinceEpoch());
			item.type = u"news"_q;
			item.label = QString::fromUtf8("Лента");
			item.icon = u"filter:channels"_q;
			item.enabled = true;
			UpsertItem(item);
			Ui::Toast::Show(QString::fromUtf8("Ярлык «Лента» добавлен"));
		});
		addOption(QString::fromUtf8("Выбрать человека / группу / канал"), &st::menuIconProfile, [=] {
			ShowPeerPickerForShortcut(controller);
		});
		addOption(QString::fromUtf8("Системное меню"), &st::menuIconSettings, [=] {
			ShowSystemPresetPicker(controller);
		});
		addOption(QString::fromUtf8("Свой ярлык (вписать вручную)"), &st::menuIconLink, [=] {
			RailItem item;
			item.id = u"rail_custom_%1"_q.arg(QDateTime::currentMSecsSinceEpoch());
			item.type = u"custom"_q;
			item.icon = u"filter:favorite"_q;
			item.enabled = true;
			ShowShortcutEditorBox(controller, item, true);
		});

		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

bool CompactPeerLists() {
	EnsureExtraLoaded();
	return gCompactPeerLists;
}

void SetCompactPeerLists(bool enabled) {
	EnsureExtraLoaded();
	if (gCompactPeerLists != enabled) {
		gCompactPeerLists = enabled;
		QSettings s(u"MakuGram"_q, u"MakuGram"_q);
		s.setValue(u"compactPeerLists"_q, enabled);
		gCompactPeerListsChanges.fire_copy(enabled);
	}
}

rpl::producer<bool> CompactPeerListsChanges() {
	return gCompactPeerListsChanges.events();
}

int SidebarItemSpan(const QString &id) {
	EnsureExtraLoaded();
	return gSidebarSpans.value(id, 0);
}

void SetSidebarItemSpan(const QString &id, int span) {
	EnsureExtraLoaded();
	const auto clamped = std::clamp(span, 0, 2);
	if (gSidebarSpans.value(id, 0) == clamped) {
		return;
	}
	if (clamped > 0) gSidebarSpans.insert(id, clamped);
	else gSidebarSpans.remove(id);
	SaveSidebarSpans();
	gSidebarLayoutChanges.fire({});
}

bool IsSidebarItemHalf(const QString &id) {
	return SidebarItemSpan(id) == 1;
}

void SetSidebarItemHalf(const QString &id, bool half) {
	SetSidebarItemSpan(id, half ? 1 : 0);
}

rpl::producer<> SidebarLayoutChanges() {
	return gSidebarLayoutChanges.events();
}

int DownloadSpeedBoost() {
	EnsureExtraLoaded();
	return gDownloadSpeedBoost;
}

void SetDownloadSpeedBoost(int mode) {
	EnsureExtraLoaded();
	const auto clamped = std::clamp(mode, 0, 2);
	if (gDownloadSpeedBoost != clamped) {
		gDownloadSpeedBoost = clamped;
		QSettings s(u"MakuGram"_q, u"MakuGram"_q);
		s.setValue(u"downloadSpeedBoost"_q, clamped);
	}
}

quint16 FolderLocalFlags(quint64 accountId, int filterId) {
	if (!accountId || !filterId) return 0;
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	return quint16(s.value(u"folderLocalFlags_%1_%2"_q.arg(accountId).arg(filterId), 0).toUInt());
}

void SetFolderLocalFlags(quint64 accountId, int filterId, quint16 mask) {
	if (!accountId || !filterId) return;
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	const auto key = u"folderLocalFlags_%1_%2"_q.arg(accountId).arg(filterId);
	if (mask == 0) s.remove(key);
	else s.setValue(key, uint(mask));
}

bool UseCustomApiCredentials() {
	EnsureExtraLoaded();
	return gUseCustomApi && gCustomApiId > 0 && !gCustomApiHash.isEmpty();
}

int EffectiveApiId() {
	return UseCustomApiCredentials() ? gCustomApiId : ApiId;
}

QString EffectiveApiHash() {
	return UseCustomApiCredentials() ? gCustomApiHash : QString::fromLatin1(ApiHash);
}

int CustomApiId() {
	EnsureExtraLoaded();
	return gCustomApiId;
}

QString CustomApiHash() {
	EnsureExtraLoaded();
	return gCustomApiHash;
}

void SetCustomApiCredentials(bool enabled, int apiId, const QString &apiHash) {
	EnsureExtraLoaded();
	const auto cleanHash = apiHash.trimmed();
	gUseCustomApi = enabled && apiId > 0 && !cleanHash.isEmpty();
	gCustomApiId = apiId;
	gCustomApiHash = cleanHash;
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	s.setValue(u"useCustomApi"_q, gUseCustomApi);
	s.setValue(u"customApiId"_q, gCustomApiId);
	s.setValue(u"customApiHash"_q, gCustomApiHash);
	gApiChanges.fire({});
}

rpl::producer<> ApiCredentialsChanges() {
	return gApiChanges.events();
}

void ShowApiCredentialsBox(not_null<Window::Controller*> window) {
	window->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(Tr::Value(
			QString::fromUtf8("API ID и API Hash (Для опытных)"),
			u"API ID & API Hash (Advanced)"_q));
		const auto container = box->verticalLayout();
		const auto useCustom = std::make_shared<bool>(UseCustomApiCredentials());
		const auto toggleBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				Tr::Value(
					QString::fromUtf8("Использовать свои api_id и api_hash"),
					u"Use custom api_id and api_hash"_q),
				st::settingsButtonNoIcon));
		toggleBtn->toggleOn(rpl::single(*useCustom));

		const auto fieldsWrap = container->add(
			object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
				container,
				object_ptr<Ui::VerticalLayout>(container)))->setDuration(0);
		const auto fields = fieldsWrap->entity();
		const auto idField = fields->add(
			object_ptr<Ui::InputField>(
				fields,
				st::defaultInputField,
				Tr::Value(QString::fromUtf8("API ID (число)"), u"API ID (number)"_q),
				CustomApiId() > 0 ? QString::number(CustomApiId()) : QString()),
			st::boxRowPadding);
		Ui::AddSkip(fields, st::defaultVerticalListSkip);
		const auto hashField = fields->add(
			object_ptr<Ui::InputField>(
				fields,
				st::defaultInputField,
				Tr::Value(QString::fromUtf8("API Hash (hex-строка)"), u"API Hash (hex string)"_q),
				CustomApiHash()),
			st::boxRowPadding);
		fieldsWrap->toggle(*useCustom, anim::type::instant);

		toggleBtn->toggledChanges() | rpl::on_next([=](bool v) {
			*useCustom = v;
			fieldsWrap->toggle(v, anim::type::normal);
		}, toggleBtn->lifetime());

		Ui::AddSkip(container, st::defaultVerticalListSkip);
		container->add(
			object_ptr<Ui::FlatLabel>(
				container,
				Tr::Value(
					QString::fromUtf8("Выключено — используются api_id и api_hash по умолчанию. Изменения применятся при следующем входе или перезапуске приложения."),
					u"When off, default api_id and api_hash are used. Changes apply on next login or restart."_q),
				st::boxDividerLabel),
			st::boxRowPadding);

		box->addButton(tr::lng_settings_save(), [=] {
			if (*useCustom) {
				bool ok = false;
				const auto id = idField->getLastText().trimmed().toInt(&ok);
				const auto hash = hashField->getLastText().trimmed();
				if (!ok || id <= 0 || hash.isEmpty()) {
					Ui::Toast::Show(Tr::Get(
						QString::fromUtf8("Укажите корректные API ID и API Hash"),
						u"Enter valid API ID and API Hash"_q));
					return;
				}
				SetCustomApiCredentials(true, id, hash);
			} else {
				SetCustomApiCredentials(false, CustomApiId(), CustomApiHash());
			}
			Ui::Toast::Show(Tr::Get(
				QString::fromUtf8("Сохранено. Применится при следующем входе / перезапуске."),
				u"Saved. Applies on next login or restart."_q));
			box->closeBox();
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void BindAccountApiCredentialsIfUnset(quint64 accountId) {
	if (!accountId) {
		return;
	}
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	const auto idKey = u"accountApiId_%1"_q.arg(accountId);
	const auto hashKey = u"accountApiHash_%1"_q.arg(accountId);
	if (!s.contains(idKey) || s.value(idKey).toInt() <= 0) {
		s.setValue(idKey, EffectiveApiId());
		s.setValue(hashKey, EffectiveApiHash());
	}
}

int AccountApiId(quint64 accountId) {
	if (!accountId) {
		return EffectiveApiId();
	}
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	const auto id = s.value(u"accountApiId_%1"_q.arg(accountId), 0).toInt();
	return (id > 0) ? id : EffectiveApiId();
}

QString AccountApiHash(quint64 accountId) {
	if (!accountId) {
		return EffectiveApiHash();
	}
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	const auto h = s.value(u"accountApiHash_%1"_q.arg(accountId), QString()).toString().trimmed();
	return !h.isEmpty() ? h : EffectiveApiHash();
}

// ============================================================================
// Custom User Keyboard Shortcuts
// ============================================================================
namespace {

bool gShortcutsLoaded = false;
std::vector<CustomShortcut> gCustomShortcuts;
rpl::event_stream<> gCustomShortcutsChanges;
bool gShortcutFilterInstalled = false;
bool gRecordingShortcut = false;

void EnsureShortcutsLoaded() {
	if (gShortcutsLoaded) {
		return;
	}
	gShortcutsLoaded = true;
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	const auto raw = s.value(u"customShortcutsJson"_q).toByteArray();
	if (raw.isEmpty()) {
		return;
	}
	const auto doc = QJsonDocument::fromJson(raw);
	if (!doc.isArray()) {
		return;
	}
	for (const auto &v : doc.array()) {
		const auto o = v.toObject();
		CustomShortcut sc;
		sc.id = o.value(u"id"_q).toString();
		sc.label = o.value(u"label"_q).toString();
		sc.sequence = o.value(u"sequence"_q).toString();
		sc.action = o.value(u"action"_q).toString();
		sc.target = o.value(u"target"_q).toString();
		if (!sc.id.isEmpty() && !sc.action.isEmpty()) {
			gCustomShortcuts.push_back(std::move(sc));
		}
	}
}

void SaveCustomShortcuts() {
	QJsonArray arr;
	for (const auto &sc : gCustomShortcuts) {
		QJsonObject o;
		o.insert(u"id"_q, sc.id);
		o.insert(u"label"_q, sc.label);
		o.insert(u"sequence"_q, sc.sequence);
		o.insert(u"action"_q, sc.action);
		o.insert(u"target"_q, sc.target);
		arr.push_back(o);
	}
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	s.setValue(u"customShortcutsJson"_q, QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

struct ShortcutActionInfo {
	const char *id;
	const char *labelRu;
	bool needsTarget;
};

constexpr ShortcutActionInfo kShortcutActions[] = {
	{ "toggle_ghost", "Вкл/выкл режим призрака", false },
	{ "toggle_theme", "Переключить тему (день/ночь)", false },
	{ "open_settings", "Открыть настройки TiGram", false },
	{ "open_plugins", "Открыть плагины", false },
	{ "open_archive", "Открыть архив", false },
	{ "open_chat", "Открыть чат / @username", true },
	{ "lock_app", "Заблокировать приложение", false },
	{ "custom_path", "Открыть ссылку / файл / программу", true },
};

void ExecuteCustomShortcut(const CustomShortcut &sc) {
	const auto window = Core::App().activePrimaryWindow();
	if (!window) {
		return;
	}
	const auto controller = window->sessionController();
	const auto act = sc.action;
	if (act == u"toggle_ghost"_q && controller) {
		auto &g = AyuSettings::ghost(&controller->session());
		g.setGhostModeEnabled(!g.isGhostModeActive());
	} else if (act == u"toggle_theme"_q) {
		Window::Theme::ToggleNightMode();
	} else if (act == u"open_settings"_q && controller) {
		controller->showSettings(::Settings::AyuMain::Id());
	} else if (act == u"open_plugins"_q && controller) {
		controller->showSettings(::Settings::PluginsId());
	} else if (act == u"open_archive"_q && controller) {
		if (const auto folder = controller->session().data().folder(Data::Folder::kId)) {
			controller->openFolder(folder);
		}
	} else if (act == u"open_chat"_q && controller) {
		auto clean = sc.target.trimmed();
		if (clean.startsWith('@')) {
			clean.remove(0, 1);
		}
		if (!clean.isEmpty()) {
			controller->showPeerByLink(Window::PeerByLinkInfo{
				.usernameOrId = clean,
			});
		}
	} else if (act == u"lock_app"_q) {
		if (Core::App().domain().local().hasLocalPasscode()) {
			Core::App().maybeLockByPasscode();
		} else if (StartupPasswordEnabled()) {
			InstallStartupLockOverlay(window);
		}
	} else if (act == u"custom_path"_q) {
		const auto t = sc.target.trimmed();
		if (t.isEmpty()) return;
		if (t.startsWith(u"tg://"_q, Qt::CaseInsensitive)) {
			UrlClickHandler::Open(t);
		} else if (t.startsWith(u"http://"_q, Qt::CaseInsensitive)
			|| t.startsWith(u"https://"_q, Qt::CaseInsensitive)) {
			QDesktopServices::openUrl(QUrl(t));
		} else if (t.endsWith(u".exe"_q, Qt::CaseInsensitive)
			|| t.endsWith(u".bat"_q, Qt::CaseInsensitive)) {
			QProcess::startDetached(t, {});
		} else {
			QDesktopServices::openUrl(QUrl::fromLocalFile(t));
		}
	}
}

QKeySequence SequenceFromKeyEvent(QKeyEvent *ke) {
	const auto key = ke->key();
	if (key == Qt::Key_unknown
		|| key == Qt::Key_Control
		|| key == Qt::Key_Shift
		|| key == Qt::Key_Alt
		|| key == Qt::Key_Meta) {
		return QKeySequence();
	}
	const auto mods = ke->modifiers()
		& (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier);
	return QKeySequence(QKeyCombination(mods, Qt::Key(key)));
}

} // namespace

std::vector<CustomShortcut> CustomShortcuts() {
	EnsureShortcutsLoaded();
	return gCustomShortcuts;
}

void SetCustomShortcuts(const std::vector<CustomShortcut> &items) {
	EnsureShortcutsLoaded();
	gCustomShortcuts = items;
	SaveCustomShortcuts();
	gCustomShortcutsChanges.fire({});
}

rpl::producer<> CustomShortcutsChanges() {
	return gCustomShortcutsChanges.events();
}

void InstallCustomShortcutsFilter() {
	if (gShortcutFilterInstalled || !qApp) {
		return;
	}
	gShortcutFilterInstalled = true;
	base::install_event_filter(qApp, [](not_null<QEvent*> e) {
		if (gRecordingShortcut || e->type() != QEvent::KeyPress) {
			return base::EventFilterResult::Continue;
		}
		auto *ke = static_cast<QKeyEvent*>(e.get());
		const auto pressed = SequenceFromKeyEvent(ke);
		if (pressed.isEmpty()) {
			return base::EventFilterResult::Continue;
		}
		const auto hasMod = bool(ke->modifiers() & (Qt::ControlModifier | Qt::AltModifier));
		if (!hasMod) {
			if (const auto fw = QApplication::focusWidget()) {
				const auto cn = fw->metaObject()->className();
				if (strstr(cn, "Edit") || strstr(cn, "Input") || strstr(cn, "Text")) {
					return base::EventFilterResult::Continue;
				}
			}
		}
		EnsureShortcutsLoaded();
		for (const auto &sc : gCustomShortcuts) {
			if (sc.sequence.isEmpty()) {
				continue;
			}
			const auto seq = QKeySequence(sc.sequence, QKeySequence::PortableText);
			if (seq == pressed) {
				crl::on_main([sc] {
					ExecuteCustomShortcut(sc);
				});
				return base::EventFilterResult::Cancel;
			}
		}
		return base::EventFilterResult::Continue;
	});
}

void ShowCustomShortcutEditorBox(
		not_null<Window::SessionController*> controller,
		int editIndex) {
	EnsureShortcutsLoaded();
	const auto isNew = (editIndex < 0 || editIndex >= int(gCustomShortcuts.size()));
	const auto initial = isNew
		? CustomShortcut{
			.id = u"sc_%1"_q.arg(QDateTime::currentMSecsSinceEpoch()),
			.action = u"toggle_ghost"_q,
		}
		: gCustomShortcuts[editIndex];

	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(isNew
			? QString::fromUtf8("Новая комбинация клавиш")
			: QString::fromUtf8("Изменить комбинацию")));
		const auto container = box->verticalLayout();

		const auto state = std::make_shared<CustomShortcut>(initial);
		const auto labelField = container->add(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				rpl::single(QString::fromUtf8("Название")),
				initial.label),
			st::boxRowPadding);
		Ui::AddSkip(container, st::defaultVerticalListSkip);

		const auto actionStream = std::make_shared<rpl::event_stream<QString>>();
		const auto actionLabelFor = [](const QString &actId) {
			for (const auto &a : kShortcutActions) {
				if (actId == QLatin1String(a.id)) {
					return QString::fromUtf8(a.labelRu);
				}
			}
			return QString::fromUtf8(kShortcutActions[0].labelRu);
		};
		const auto actionNeedsTarget = [](const QString &actId) {
			for (const auto &a : kShortcutActions) {
				if (actId == QLatin1String(a.id)) {
					return a.needsTarget;
				}
			}
			return false;
		};
		const auto actionBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(QString::fromUtf8("Действие: ") + actionLabelFor(state->action))
					| rpl::then(actionStream->events()),
				st::settingsButtonNoIcon));

		const auto targetWrap = container->add(
			object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
				container,
				object_ptr<Ui::VerticalLayout>(container)))->setDuration(0);
		const auto targetField = targetWrap->entity()->add(
			object_ptr<Ui::InputField>(
				targetWrap->entity(),
				st::defaultInputField,
				rpl::single(QString::fromUtf8("@username, https://... или путь к файлу")),
				initial.target),
			st::boxRowPadding);
		targetWrap->toggle(actionNeedsTarget(state->action), anim::type::instant);

		actionBtn->setClickedCallback([=] {
			std::vector<QString> opts;
			int currentIdx = 0;
			for (int i = 0; i < int(std::size(kShortcutActions)); ++i) {
				opts.push_back(QString::fromUtf8(kShortcutActions[i].labelRu));
				if (state->action == QLatin1String(kShortcutActions[i].id)) {
					currentIdx = i;
				}
			}
			const auto guardAction = crl::guard(box, [=](int idx) {
				if (idx >= 0 && idx < int(std::size(kShortcutActions))) {
					state->action = QLatin1String(kShortcutActions[idx].id);
					actionStream->fire_copy(QString::fromUtf8("Действие: ") + actionLabelFor(state->action));
					targetWrap->toggle(actionNeedsTarget(state->action), anim::type::normal);
				}
			});
			controller->show(Box([=](not_null<Ui::GenericBox*> pickBox) {
				SingleChoiceBox(pickBox, {
					.title = rpl::single(QString::fromUtf8("Выберите действие")),
					.options = opts,
					.initialSelection = currentIdx,
					.callback = guardAction,
				});
			}), Ui::LayerOption::KeepOther);
		});

		Ui::AddSkip(container, st::defaultVerticalListSkip);
		const auto keyStream = std::make_shared<rpl::event_stream<QString>>();
		const auto keyBtnText = [=](bool recording) {
			if (recording) {
				return QString::fromUtf8("Нажмите любую комбинацию (Esc — отмена)...");
			}
			return QString::fromUtf8("Комбинация: ")
				+ (state->sequence.isEmpty() ? QString::fromUtf8("Не задано") : state->sequence);
		};
		const auto keyBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(keyBtnText(false)) | rpl::then(keyStream->events()),
				st::settingsButtonNoIcon));
		const auto capturing = std::make_shared<bool>(false);
		base::install_event_filter(box, qApp, [=](not_null<QEvent*> e) {
			if (!*capturing || e->type() != QEvent::KeyPress) {
				return base::EventFilterResult::Continue;
			}
			auto *ke = static_cast<QKeyEvent*>(e.get());
			if (ke->key() == Qt::Key_Escape) {
				*capturing = false;
				gRecordingShortcut = false;
				keyStream->fire_copy(keyBtnText(false));
				return base::EventFilterResult::Cancel;
			}
			const auto seq = SequenceFromKeyEvent(ke);
			if (seq.isEmpty()) {
				return base::EventFilterResult::Cancel;
			}
			state->sequence = seq.toString(QKeySequence::PortableText);
			*capturing = false;
			gRecordingShortcut = false;
			keyStream->fire_copy(keyBtnText(false));
			return base::EventFilterResult::Cancel;
		});
		keyBtn->setClickedCallback([=] {
			if (gRecordingShortcut) {
				return;
			}
			*capturing = true;
			gRecordingShortcut = true;
			keyStream->fire_copy(keyBtnText(true));
		});
		box->lifetime().add([=] {
			if (*capturing) {
				*capturing = false;
				gRecordingShortcut = false;
			}
		});

		box->addButton(tr::lng_settings_save(), [=] {
			if (state->sequence.isEmpty()) {
				Ui::Toast::Show(QString::fromUtf8("Задайте комбинацию клавиш"));
				return;
			}
			state->label = labelField->getLastText().trimmed();
			if (state->label.isEmpty()) {
				state->label = actionLabelFor(state->action);
			}
			state->target = targetField->getLastText().trimmed();
			auto list = CustomShortcuts();
			if (isNew) {
				list.push_back(*state);
			} else if (editIndex >= 0 && editIndex < int(list.size())) {
				list[editIndex] = *state;
			}
			const auto weakCtrl = base::make_weak(controller);
			box->closeBox();
			crl::on_main([list = std::move(list), weakCtrl] {
				Q_UNUSED(weakCtrl);
				SetCustomShortcuts(list);
			});
		});
		if (!isNew) {
			box->addLeftButton(rpl::single(QString::fromUtf8("Удалить")), [=] {
				auto list = CustomShortcuts();
				if (editIndex >= 0 && editIndex < int(list.size())) {
					list.erase(list.begin() + editIndex);
				}
				box->closeBox();
				crl::on_main([list = std::move(list)] {
					SetCustomShortcuts(list);
				});
			});
		}
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

// ============================================================================
// Startup Password Lock
// ============================================================================
namespace {

QByteArray HashStartupPassword(const QString &saltHex, const QString &plain) {
	return QCryptographicHash::hash(
		(saltHex + u":"_q + plain).toUtf8(),
		QCryptographicHash::Sha256).toHex();
}

} // namespace

bool HasStartupPassword() {
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	return !s.value(u"startupPasswordHash"_q).toByteArray().isEmpty();
}

bool StartupPasswordEnabled() {
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	return s.value(u"requirePasswordOnStartup"_q, false).toBool()
		&& !s.value(u"startupPasswordHash"_q).toByteArray().isEmpty();
}

void SetStartupPassword(const QString &plainPassword) {
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	if (plainPassword.isEmpty()) {
		s.remove(u"startupPasswordSalt"_q);
		s.remove(u"startupPasswordHash"_q);
		s.setValue(u"requirePasswordOnStartup"_q, false);
		return;
	}
	QByteArray saltBytes(16, 0);
	for (int i = 0; i < 16; ++i) {
		saltBytes[i] = char(QRandomGenerator::global()->bounded(256));
	}
	const auto saltHex = QString::fromLatin1(saltBytes.toHex());
	s.setValue(u"startupPasswordSalt"_q, saltHex);
	s.setValue(u"startupPasswordHash"_q, HashStartupPassword(saltHex, plainPassword));
	s.setValue(u"requirePasswordOnStartup"_q, true);
}

void SetStartupPasswordEnabled(bool enabled) {
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	s.setValue(u"requirePasswordOnStartup"_q, enabled && HasStartupPassword());
}

bool VerifyStartupPassword(const QString &plainPassword) {
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	const auto saltHex = s.value(u"startupPasswordSalt"_q).toString();
	const auto stored = s.value(u"startupPasswordHash"_q).toByteArray();
	if (stored.isEmpty()) {
		return true;
	}
	return HashStartupPassword(saltHex, plainPassword) == stored;
}

void MarkInternalScaleRestart() {
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	s.setValue(u"internalScaleRestartTs"_q, QDateTime::currentSecsSinceEpoch());
	s.sync();
}

bool ConsumeInternalScaleRestart() {
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	const auto ts = s.value(u"internalScaleRestartTs"_q, 0).toLongLong();
	if (ts <= 0) {
		return false;
	}
	s.remove(u"internalScaleRestartTs"_q);
	s.sync();
	return (QDateTime::currentSecsSinceEpoch() - ts) <= 15;
}

void ShowStartupPasswordSetupBox(
		not_null<Window::SessionController*> controller,
		Fn<void(bool)> onDone) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(HasStartupPassword()
			? QString::fromUtf8("Изменить пароль запуска")
			: QString::fromUtf8("Задать пароль запуска")));
		const auto container = box->verticalLayout();
		const auto makePassField = [&](const QString &placeholder) {
			const auto wrap = container->add(
				object_ptr<Ui::RpWidget>(container),
				st::boxRowPadding);
			const auto field = Ui::CreateChild<Ui::PasswordInput>(
				wrap,
				st::defaultInputField,
				rpl::single(placeholder));
			field->show();
			wrap->resize(wrap->width(), std::max(field->height(), style::ConvertScale(36)));
			wrap->sizeValue() | rpl::on_next([=](QSize sz) {
				field->resizeToWidth(sz.width());
				field->moveToLeft(0, 0, sz.width());
				if (field->height() > 0 && field->height() != wrap->height()) {
					wrap->resize(sz.width(), field->height());
				}
			}, wrap->lifetime());
			return field;
		};
		Ui::PasswordInput *oldField = nullptr;
		if (HasStartupPassword()) {
			oldField = makePassField(QString::fromUtf8("Текущий пароль"));
			Ui::AddSkip(container, st::defaultVerticalListSkip);
		}
		const auto newField = makePassField(QString::fromUtf8("Новый пароль"));
		Ui::AddSkip(container, st::defaultVerticalListSkip);
		const auto confirmField = makePassField(QString::fromUtf8("Повторите пароль"));

		box->addButton(tr::lng_settings_save(), [=] {
			if (oldField && !VerifyStartupPassword(oldField->getLastText())) {
				Ui::Toast::Show(QString::fromUtf8("Неверный текущий пароль"));
				return;
			}
			const auto p1 = newField->getLastText();
			const auto p2 = confirmField->getLastText();
			if (p1.isEmpty()) {
				Ui::Toast::Show(QString::fromUtf8("Пароль не может быть пустым"));
				return;
			}
			if (p1 != p2) {
				Ui::Toast::Show(QString::fromUtf8("Пароли не совпадают"));
				return;
			}
			SetStartupPassword(p1);
			Ui::Toast::Show(QString::fromUtf8("Пароль запуска сохранён"));
			if (onDone) onDone(true);
			box->closeBox();
		});
		if (HasStartupPassword()) {
			box->addLeftButton(rpl::single(QString::fromUtf8("Отключить")), [=] {
				if (oldField && !VerifyStartupPassword(oldField->getLastText())) {
					Ui::Toast::Show(QString::fromUtf8("Введите текущий пароль"));
					return;
				}
				SetStartupPassword(QString());
				Ui::Toast::Show(QString::fromUtf8("Пароль запуска отключён"));
				if (onDone) onDone(false);
				box->closeBox();
			});
		}
		box->addButton(tr::lng_cancel(), [=] {
			if (onDone) onDone(StartupPasswordEnabled());
			box->closeBox();
		});
	}));
}

void InstallStartupLockOverlay(not_null<Window::Controller*> window) {
	const auto parent = window->widget().get();
	if (!parent) {
		return;
	}
	auto *overlay = Ui::CreateChild<Ui::RpWidget>(parent);
	overlay->setGeometry(parent->rect());
	overlay->setFocusPolicy(Qt::StrongFocus);
	overlay->paintRequest() | rpl::on_next([=](const QRect &) {
		auto p = QPainter(overlay);
		p.fillRect(overlay->rect(), st::windowBg->c);
	}, overlay->lifetime());

	auto *title = Ui::CreateChild<Ui::FlatLabel>(
		overlay,
		rpl::single(QString::fromUtf8("TiGram заблокирован")),
		st::boxTitle);
	auto *input = Ui::CreateChild<Ui::PasswordInput>(
		overlay,
		st::defaultInputField,
		rpl::single(QString::fromUtf8("Введите пароль запуска")));
	auto *errLbl = Ui::CreateChild<Ui::FlatLabel>(
		overlay,
		rpl::single(QString()),
		st::boxDividerLabel);
	auto *unlockBtn = Ui::CreateChild<Ui::RoundButton>(
		overlay,
		rpl::single(QString::fromUtf8("Разблокировать")),
		st::defaultBoxButton);

	const auto relayout = [=] {
		overlay->setGeometry(parent->rect());
		const auto cx = overlay->width() / 2;
		const auto cy = overlay->height() / 2;
		const auto fw = std::clamp(overlay->width() - 60, 180, 280);
		title->move(cx - title->width() / 2, cy - style::ConvertScale(88));
		input->resizeToWidth(fw);
		input->move(cx - input->width() / 2, cy - style::ConvertScale(34));
		errLbl->move(cx - errLbl->width() / 2, input->y() + input->height() + style::ConvertScale(6));
		unlockBtn->setFullWidth(fw);
		unlockBtn->move(cx - unlockBtn->width() / 2, input->y() + input->height() + style::ConvertScale(32));
		overlay->raise();
	};

	const auto tryUnlock = [=] {
		if (VerifyStartupPassword(input->getLastText())) {
			overlay->hide();
			overlay->deleteLater();
		} else {
			errLbl->setText(QString::fromUtf8("Неверный пароль"));
			relayout();
			input->clear();
			input->setFocusFast();
		}
	};

	unlockBtn->setClickedCallback(tryUnlock);
	QObject::connect(input, &Ui::PasswordInput::submitted, input, [=](Qt::KeyboardModifiers) {
		tryUnlock();
	});

	base::install_event_filter(parent, [=](not_null<QEvent*> e) {
		if (e->type() == QEvent::Resize) {
			relayout();
		}
		return base::EventFilterResult::Continue;
	});

	relayout();
	overlay->show();
	overlay->raise();
	crl::on_main(overlay, [=] {
		input->setFocusFast();
	});
}

// ============================================================================
// Persistent Ghost Mode Local-Read Store
// ============================================================================
namespace {

bool gGhostReadLoaded = false;
QHash<QString, qint64> gGhostReadMap;
QTimer *gGhostReadFlushTimer = nullptr;

QString GhostReadKey(quint64 accountId, quint64 peerId) {
	return u"%1:%2"_q.arg(accountId).arg(peerId);
}

void EnsureGhostReadLoaded() {
	if (gGhostReadLoaded) {
		return;
	}
	gGhostReadLoaded = true;
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	const auto raw = s.value(u"ghostLocalReadJson"_q).toByteArray();
	if (raw.isEmpty()) {
		return;
	}
	const auto doc = QJsonDocument::fromJson(raw);
	if (!doc.isObject()) {
		return;
	}
	const auto obj = doc.object();
	for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
		const auto val = qint64(it.value().toDouble(0));
		if (val > 0) {
			gGhostReadMap.insert(it.key(), val);
		}
	}
}

void ScheduleGhostReadFlush() {
	if (!gGhostReadFlushTimer && qApp) {
		gGhostReadFlushTimer = new QTimer(qApp);
		gGhostReadFlushTimer->setSingleShot(true);
		gGhostReadFlushTimer->setTimerType(Qt::CoarseTimer);
		QObject::connect(gGhostReadFlushTimer, &QTimer::timeout, qApp, [] {
			FlushGhostLocalReadNow();
		});
	}
	if (gGhostReadFlushTimer && !gGhostReadFlushTimer->isActive()) {
		gGhostReadFlushTimer->start(400);
	}
}

} // namespace

qint64 GhostLocalReadTill(quint64 accountId, quint64 peerId) {
	if (!accountId || !peerId) {
		return 0;
	}
	EnsureGhostReadLoaded();
	return gGhostReadMap.value(GhostReadKey(accountId, peerId), 0);
}

void SetGhostLocalReadTill(quint64 accountId, quint64 peerId, qint64 msgId) {
	if (!accountId || !peerId || msgId <= 0) {
		return;
	}
	EnsureGhostReadLoaded();
	const auto k = GhostReadKey(accountId, peerId);
	if (gGhostReadMap.value(k, 0) < msgId) {
		gGhostReadMap.insert(k, msgId);
		ScheduleGhostReadFlush();
	}
}

void ClearGhostLocalRead(quint64 accountId, quint64 peerId) {
	if (!accountId || !peerId) {
		return;
	}
	EnsureGhostReadLoaded();
	if (gGhostReadMap.remove(GhostReadKey(accountId, peerId)) > 0) {
		ScheduleGhostReadFlush();
	}
}

void FlushGhostLocalReadNow() {
	if (!gGhostReadLoaded) {
		return;
	}
	QJsonObject obj;
	for (auto it = gGhostReadMap.constBegin(); it != gGhostReadMap.constEnd(); ++it) {
		if (it.value() > 0) {
			obj.insert(it.key(), double(it.value()));
		}
	}
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	s.setValue(u"ghostLocalReadJson"_q, QJsonDocument(obj).toJson(QJsonDocument::Compact));
	s.sync();
}

// ============================================================================
// Full .tigram Backup Export / Import
// ============================================================================
bool ExportAllTiGramSettings(const QString &filePath, QString *outError) {
	QJsonObject root;
	root.insert(u"format"_q, u"TiGramBackup"_q);
	root.insert(u"version"_q, 1);
	root.insert(u"exportedAt"_q, QDateTime::currentDateTimeUtc().toString(Qt::ISODate));

	// 1. All QSettings("MakuGram", "MakuGram") keys with type tags.
	QJsonObject qsObj;
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	for (const auto &key : s.allKeys()) {
		const auto v = s.value(key);
		QJsonObject entry;
		switch (v.typeId()) {
		case QMetaType::Bool:
			entry.insert(u"t"_q, u"bool"_q);
			entry.insert(u"v"_q, v.toBool());
			break;
		case QMetaType::Int:
		case QMetaType::UInt:
			entry.insert(u"t"_q, u"int"_q);
			entry.insert(u"v"_q, v.toInt());
			break;
		case QMetaType::LongLong:
		case QMetaType::ULongLong:
			entry.insert(u"t"_q, u"longlong"_q);
			entry.insert(u"v"_q, QString::number(v.toLongLong()));
			break;
		case QMetaType::Double:
			entry.insert(u"t"_q, u"double"_q);
			entry.insert(u"v"_q, v.toDouble());
			break;
		case QMetaType::QStringList: {
			entry.insert(u"t"_q, u"stringlist"_q);
			QJsonArray arr;
			for (const auto &item : v.toStringList()) arr.push_back(item);
			entry.insert(u"v"_q, arr);
			break;
		}
		case QMetaType::QByteArray:
			entry.insert(u"t"_q, u"bytes"_q);
			entry.insert(u"v"_q, QString::fromLatin1(v.toByteArray().toBase64()));
			break;
		default:
			entry.insert(u"t"_q, u"string"_q);
			entry.insert(u"v"_q, v.toString());
			break;
		}
		qsObj.insert(key, entry);
	}
	root.insert(u"qsettings"_q, qsObj);

	// 2. ayu_settings.json
	{
		QFile f(cWorkingDir() + u"tdata/ayu_settings.json"_q);
		if (f.open(QIODevice::ReadOnly)) {
			root.insert(u"ayu_settings"_q, QString::fromUtf8(f.readAll()));
		}
	}

	// 3. shortcuts-custom.json
	{
		QFile f(cWorkingDir() + u"tdata/shortcuts-custom.json"_q);
		if (f.open(QIODevice::ReadOnly)) {
			root.insert(u"shortcuts_custom"_q, QString::fromUtf8(f.readAll()));
		}
	}

	// 4. Plugin config JSON files
	{
		QJsonObject plugCfgs;
		const auto pdir = QDir::cleanPath(cWorkingDir() + u"tdata/plugins"_q);
		if (QDir(pdir).exists()) {
			QDirIterator it(pdir, { u"*.json"_q }, QDir::Files, QDirIterator::Subdirectories);
			while (it.hasNext()) {
				const auto abs = it.next();
				QFile f(abs);
				if (f.open(QIODevice::ReadOnly)) {
					const auto rel = QDir(pdir).relativeFilePath(abs);
					plugCfgs.insert(rel, QString::fromLatin1(f.readAll().toBase64()));
				}
			}
		}
		root.insert(u"plugin_configs"_q, plugCfgs);
	}

	// 5. Core settings
	{
		const auto &cs = Core::App().settings();
		QJsonObject core;
		core.insert(u"scale"_q, cConfigScale());
		core.insert(u"nightMode"_q, Window::Theme::IsNightMode());
		core.insert(u"customFontFamily"_q, cs.customFontFamily());
		core.insert(u"largeEmoji"_q, cs.largeEmoji());
		core.insert(u"soundNotify"_q, cs.soundNotify());
		core.insert(u"desktopNotify"_q, cs.desktopNotify());
		core.insert(u"includeMutedCounter"_q, cs.includeMutedCounter());
		core.insert(u"includeMutedCounterFolders"_q, cs.includeMutedCounterFolders());
		core.insert(u"adaptiveForWide"_q, cs.adaptiveForWide());
		root.insert(u"core_settings"_q, core);
	}

	QSaveFile out(filePath);
	if (!out.open(QIODevice::WriteOnly)) {
		if (outError) *outError = QString::fromUtf8("Не удалось открыть файл для записи");
		return false;
	}
	out.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
	if (!out.commit()) {
		if (outError) *outError = QString::fromUtf8("Ошибка сохранения файла .tigram");
		return false;
	}
	return true;
}

bool ImportAllTiGramSettings(const QString &filePath, QString *outError) {
	QFile in(filePath);
	if (!in.open(QIODevice::ReadOnly)) {
		if (outError) *outError = QString::fromUtf8("Не удалось открыть файл .tigram");
		return false;
	}
	QJsonParseError perr;
	const auto doc = QJsonDocument::fromJson(in.readAll(), &perr);
	if (perr.error != QJsonParseError::NoError || !doc.isObject()) {
		if (outError) *outError = QString::fromUtf8("Повреждённый файл .tigram");
		return false;
	}
	const auto root = doc.object();
	if (root.value(u"format"_q).toString() != u"TiGramBackup"_q) {
		if (outError) *outError = QString::fromUtf8("Неверный формат файла (ожидался TiGramBackup)");
		return false;
	}

	// 1. Restore QSettings
	if (root.contains(u"qsettings"_q)) {
		QSettings s(u"MakuGram"_q, u"MakuGram"_q);
		const auto qsObj = root.value(u"qsettings"_q).toObject();
		for (auto it = qsObj.constBegin(); it != qsObj.constEnd(); ++it) {
			const auto entry = it.value().toObject();
			const auto t = entry.value(u"t"_q).toString();
			if (t == u"bool"_q) s.setValue(it.key(), entry.value(u"v"_q).toBool());
			else if (t == u"int"_q) s.setValue(it.key(), entry.value(u"v"_q).toInt());
			else if (t == u"longlong"_q) s.setValue(it.key(), entry.value(u"v"_q).toString().toLongLong());
			else if (t == u"double"_q) s.setValue(it.key(), entry.value(u"v"_q).toDouble());
			else if (t == u"stringlist"_q) {
				QStringList list;
				for (const auto &el : entry.value(u"v"_q).toArray()) list.push_back(el.toString());
				s.setValue(it.key(), list);
			} else if (t == u"bytes"_q) {
				s.setValue(it.key(), QByteArray::fromBase64(entry.value(u"v"_q).toString().toLatin1()));
			} else {
				s.setValue(it.key(), entry.value(u"v"_q).toString());
			}
		}
		s.sync();
	}

	// 2. ayu_settings.json
	if (root.contains(u"ayu_settings"_q)) {
		const auto path = cWorkingDir() + u"tdata/ayu_settings.json"_q;
		QSaveFile f(path);
		if (f.open(QIODevice::WriteOnly)) {
			f.write(root.value(u"ayu_settings"_q).toString().toUtf8());
			f.commit();
		}
		AyuSettings::load();
	}

	// 3. shortcuts-custom.json
	if (root.contains(u"shortcuts_custom"_q)) {
		const auto path = cWorkingDir() + u"tdata/shortcuts-custom.json"_q;
		QSaveFile f(path);
		if (f.open(QIODevice::WriteOnly)) {
			f.write(root.value(u"shortcuts_custom"_q).toString().toUtf8());
			f.commit();
		}
		Shortcuts::Start();
	}

	// 4. Plugin config JSON files
	if (root.contains(u"plugin_configs"_q)) {
		const auto pdir = QDir::cleanPath(cWorkingDir() + u"tdata/plugins"_q);
		const auto plugCfgs = root.value(u"plugin_configs"_q).toObject();
		for (auto it = plugCfgs.constBegin(); it != plugCfgs.constEnd(); ++it) {
			const auto rel = it.key();
			if (rel.contains(u".."_q)) continue;
			const auto abs = pdir + '/' + rel;
			QDir().mkpath(QFileInfo(abs).absolutePath());
			QSaveFile f(abs);
			if (f.open(QIODevice::WriteOnly)) {
				f.write(QByteArray::fromBase64(it.value().toString().toLatin1()));
				f.commit();
			}
		}
	}

	// 5. Core settings
	if (root.contains(u"core_settings"_q)) {
		const auto core = root.value(u"core_settings"_q).toObject();
		auto &cs = Core::App().settings();
		if (core.contains(u"customFontFamily"_q)) cs.setCustomFontFamily(core.value(u"customFontFamily"_q).toString());
		if (core.contains(u"largeEmoji"_q)) cs.setLargeEmoji(core.value(u"largeEmoji"_q).toBool());
		if (core.contains(u"soundNotify"_q)) cs.setSoundNotify(core.value(u"soundNotify"_q).toBool());
		if (core.contains(u"desktopNotify"_q)) cs.setDesktopNotify(core.value(u"desktopNotify"_q).toBool());
		if (core.contains(u"includeMutedCounter"_q)) cs.setIncludeMutedCounter(core.value(u"includeMutedCounter"_q).toBool());
		if (core.contains(u"includeMutedCounterFolders"_q)) cs.setIncludeMutedCounterFolders(core.value(u"includeMutedCounterFolders"_q).toBool());
		if (core.contains(u"adaptiveForWide"_q)) cs.setAdaptiveForWide(core.value(u"adaptiveForWide"_q).toBool());
		if (core.contains(u"nightMode"_q) && core.value(u"nightMode"_q).toBool() != Window::Theme::IsNightMode()) {
			Window::Theme::ToggleNightMode();
		}
		if (core.contains(u"scale"_q)) {
			cSetConfigScale(core.value(u"scale"_q).toInt(cConfigScale()));
		}
		Local::writeSettings();
	}

	// Reload in-memory caches live.
	gLoaded = false;
	gExtraLoaded = false;
	gShortcutsLoaded = false;
	gGhostReadLoaded = false;
	gItems.clear();
	gSidebarSpans.clear();
	gCustomShortcuts.clear();
	gGhostReadMap.clear();
	MakuGram::Settings::instance().reloadFromDisk();
	gChanges.fire({});
	gSidebarLayoutChanges.fire({});
	gCustomShortcutsChanges.fire({});
	gApiChanges.fire({});
	return true;
}

} // namespace MakuGram::FolderRail
