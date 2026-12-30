/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#include "makugram/makugram_drawer_grid.h"

#include "api/api_news_feed.h"
#include "ayu/ayu_settings.h"
#include "ayu/ui/settings/settings_main.h"
#include "ayu/utils/telegram_helpers.h"
#include "boxes/connection_box.h"
#include "boxes/contacts_box.h"
#include "calls/calls_box_controller.h"
#include "core/application.h"
#include "core/click_handler_types.h"
#include "core/version.h"
#include "data/data_session.h"
#include "data/data_user.h"
#include "info/info_memento.h"
#include "info/stories/info_stories_widget.h"
#include "lang/lang_keys.h"
#include "main/main_domain.h"
#include "main/main_session.h"
#include "makugram/makugram_chat_grid.h"
#include "makugram/makugram_folder_rail.h"
#include "makugram/makugram_icon_pack.h"
#include "makugram/makugram_lang.h"
#include "makugram/makugram_recent_posts.h"
#include "makugram/makugram_settings.h"
#include "menu/menu_mark_as_read.h"
#include "plugins/plugins_manager.h"
#include "plugins/plugins_ui.h"
#include "plugins/settings_plugins.h"
#include "ui/boxes/confirm_box.h"
#include "ui/boxes/single_choice_box.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "wallet/wallet_panel.h"
#include "window/themes/window_theme.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"
#include "window/window_session_controller_link_info.h"

#include "styles/style_ayu_icons.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "styles/style_wallet.h"
#include "styles/style_window.h"
#include "styles/style_window_main_menu.h"

#include <QtCore/QDateTime>
#include <QtCore/QHash>
#include <QtCore/QProcess>
#include <QtCore/QSet>
#include <QtCore/QSettings>
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include <QtGui/QMouseEvent>
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace MakuGram::DrawerGrid {
namespace {

class DrawerGridWidget;
std::vector<QPointer<DrawerGridWidget>> gLiveDrawerGrids;
int gTileFontSizeCache = 0;

[[nodiscard]] int ReadTileFontSize(bool refresh = false) {
	if (refresh || gTileFontSizeCache <= 0) {
		QSettings s(u"MakuGram"_q, u"MakuGram"_q);
		gTileFontSizeCache = std::clamp(
			s.value(u"sidebarTileFontSize"_q, 12).toInt(),
			9,
			18);
	}
	return gTileFontSizeCache;
}

const style::icon *DefaultIconForType(const QString &type) {
	if (type == u"my_profile"_q) return &st::menuIconProfile;
	if (type == u"proxy"_q) return &st::menuIconNetwork;
	if (type == u"new_group"_q) return &st::menuIconGroups;
	if (type == u"new_channel"_q) return &st::menuIconChannel;
	if (type == u"contacts"_q) return &st::menuIconUserShow;
	if (type == u"calls"_q) return &st::menuIconPhone;
	if (type == u"saved_messages"_q) return &st::menuIconSavedMessages;
	if (type == u"lread"_q) return &st::ayuLReadMenuIcon;
	if (type == u"sread"_q) return &st::ayuSReadMenuIcon;
	if (type == u"wallet"_q) return &st::walletMenuIcon;
	if (type == u"news"_q) return &st::menuIconNews;
	if (type == u"recent_posts"_q) return &st::menuIconArticle;
	if (type == u"settings"_q) return &st::menuIconSettings;
	if (type == u"tigram_settings"_q) return &st::menuIconPermissions;
	if (type == u"plugins"_q) return &st::menuIconManage;
	if (type == u"night_mode"_q) return &st::menuIconNightMode;
	if (type == u"ghost_mode"_q) return &st::ayuGhostIcon;
	if (type == u"streamer_mode"_q) return &st::ayuStreamerModeMenuIcon;
	if (type == u"system_summary"_q) return &st::menuIconStats;
	if (type == u"plugin_menu"_q) return &st::menuIconManage;
	return &st::menuIconLink;
}

struct ActionEntry {
	QString type;
	QString target;
	QString label;
};

[[nodiscard]] std::vector<ActionEntry> ActionChoicesWithPlugins() {
	std::vector<ActionEntry> out = {
		{ u"my_profile"_q, {}, QString::fromUtf8("Мой профиль") },
		{ u"proxy"_q, {}, QString::fromUtf8("Прокси") },
		{ u"new_group"_q, {}, QString::fromUtf8("Создать группу") },
		{ u"new_channel"_q, {}, QString::fromUtf8("Создать канал") },
		{ u"contacts"_q, {}, QString::fromUtf8("Контакты") },
		{ u"calls"_q, {}, QString::fromUtf8("Звонки") },
		{ u"saved_messages"_q, {}, QString::fromUtf8("Избранное") },
		{ u"lread"_q, {}, QString::fromUtf8("Прочитать локально") },
		{ u"sread"_q, {}, QString::fromUtf8("Прочитать всё на сервере") },
		{ u"wallet"_q, {}, QString::fromUtf8("Кошелёк") },
		{ u"news"_q, {}, QString::fromUtf8("Лента новостей") },
		{ u"recent_posts"_q, {}, QString::fromUtf8("Недавние посты") },
		{ u"settings"_q, {}, QString::fromUtf8("Настройки") },
		{ u"tigram_settings"_q, {}, QString::fromUtf8("Настройки TiGram") },
		{ u"plugins"_q, {}, QString::fromUtf8("Плагины") },
		{ u"night_mode"_q, {}, QString::fromUtf8("Переключатель: Ночной режим") },
		{ u"ghost_mode"_q, {}, QString::fromUtf8("Переключатель: Режим призрака") },
		{ u"streamer_mode"_q, {}, QString::fromUtf8("Переключатель: Режим стримера") },
		{ u"system_summary"_q, {}, QString::fromUtf8("Системная сводка") },
	};
	for (const auto &pm : Plugins::Manager::instance().menuItems(u"drawer_menu"_q)) {
		out.push_back({
			u"plugin_menu"_q,
			pm.pluginId + u":"_q + pm.itemId,
			QString::fromUtf8("Плагин: ") + pm.text,
		});
	}
	out.push_back({ u"custom"_q, {}, QString::fromUtf8("Свой путь / чат / ссылка") });
	return out;
}

QString ActionLabelFor(const QString &type, const QString &target) {
	for (const auto &entry : ActionChoicesWithPlugins()) {
		if (entry.type == type && (type != u"plugin_menu"_q || entry.target == target)) {
			return entry.label;
		}
	}
	if (type == u"plugin_menu"_q) {
		return QString::fromUtf8("Плагин: ") + target;
	}
	return QString::fromUtf8("Свой путь / чат / ссылка");
}

void SyncPluginDrawerItems() {
	const auto pluginItems = Plugins::Manager::instance().menuItems(u"drawer_menu"_q);
	if (pluginItems.empty()) {
		return;
	}
	auto list = MakuGram::Settings::instance().sidebarItems();
	bool changed = false;
	for (const auto &pm : pluginItems) {
		const auto id = u"plugin_%1_%2"_q.arg(pm.pluginId, pm.itemId);
		const auto target = pm.pluginId + u":"_q + pm.itemId;
		const auto exists = std::any_of(list.begin(), list.end(), [&](const BarItemConfig &it) {
			return it.id == id || (it.type == u"plugin_menu"_q && it.target == target);
		});
		if (!exists) {
			list.push_back({
				.id = id,
				.type = u"plugin_menu"_q,
				.label = pm.text,
				.icon = QString(),
				.target = target,
				.enabled = true,
			});
			changed = true;
		}
	}
	if (changed) {
		MakuGram::Settings::instance().setSidebarItems(list);
	}
}

[[nodiscard]] bool IsPluginItemCurrentlyActive(const QString &target) {
	const auto sep = target.indexOf(':');
	if (sep <= 0) return false;
	const auto pluginId = target.left(sep);
	const auto itemId = target.mid(sep + 1);
	for (const auto &pm : Plugins::Manager::instance().menuItems(u"drawer_menu"_q)) {
		if (pm.pluginId == pluginId && pm.itemId == itemId) {
			return true;
		}
	}
	return false;
}

class IconGridWidget final : public Ui::RpWidget {
public:
	IconGridWidget(QWidget *parent, not_null<Ui::InputField*> iconField)
	: Ui::RpWidget(parent)
	, _iconField(iconField)
	, _keys(IconPack::FolderIconKeys()) {
		_btns.reserve(_keys.size());
		for (size_t i = 0; i < _keys.size(); ++i) {
			const auto fullKey = u"filter:"_q + _keys[i];
			auto *b = Ui::CreateChild<Ui::RippleButton>(this, st::defaultRippleAnimation);
			b->setCursor(style::cur_pointer);
			b->paintRequest() | rpl::on_next([=] {
				auto p = QPainter(b);
				auto hq = PainterHighQualityEnabler(p);
				const auto sel = (_iconField->getLastText().trimmed().compare(fullKey, Qt::CaseInsensitive) == 0);
				if (sel || b->isOver()) {
					p.setPen(Qt::NoPen);
					auto bg = sel ? st::activeButtonBg->c : st::windowBgOver->c;
					if (sel) bg.setAlphaF(0.22);
					p.setBrush(bg);
					p.drawRoundedRect(b->rect(), style::ConvertScale(8), style::ConvertScale(8));
				}
				const auto inset = style::ConvertScale(5);
				IconPack::PaintIcon(p, b->rect().adjusted(inset, inset, -inset, -inset), u"custom"_q, fullKey, st::windowSubTextFg->c, st::windowActiveTextFg->c, sel);
			}, b->lifetime());
			b->setClickedCallback([=] {
				_iconField->setText(fullKey);
				for (auto *o : _btns) o->update();
			});
			_btns.push_back(b);
		}
	}

	int resizeGetHeight(int newWidth) override {
		constexpr auto kCols = 8;
		const auto availW = std::max(style::ConvertScale(200), newWidth);
		const auto cell = std::clamp(availW / kCols, style::ConvertScale(32), style::ConvertScale(40));
		const auto startX = std::max(0, (availW - kCols * cell) / 2);
		const auto rows = (int(_btns.size()) + kCols - 1) / kCols;
		for (int i = 0; i < int(_btns.size()); ++i) {
			_btns[i]->resize(cell - 4, cell - 4);
			_btns[i]->move(startX + (i % kCols) * cell + 2, (i / kCols) * cell + 2);
		}
		return rows * cell + style::ConvertScale(6);
	}

	void refresh() {
		for (auto *o : _btns) o->update();
	}

private:
	not_null<Ui::InputField*> _iconField;
	std::vector<QString> _keys;
	std::vector<Ui::RippleButton*> _btns;
};

bool IsToggleType(const QString &type) {
	return (type == u"night_mode"_q || type == u"ghost_mode"_q || type == u"streamer_mode"_q);
}

bool ToggleStateFor(not_null<Window::SessionController*> controller, const QString &type) {
	if (type == u"night_mode"_q) return Window::Theme::IsNightMode();
	if (type == u"ghost_mode"_q) return AyuSettings::ghost(&controller->session()).isGhostModeActive();
	if (type == u"streamer_mode"_q) return AyuSettings::getInstance().streamerMode();
	return false;
}

void ShowSystemSummaryBox(not_null<Window::SessionController*> controller) {
	const auto plugins = Plugins::Manager::instance().plugins();
	int enabledPlugins = 0;
	for (const auto &p : plugins) {
		if (p.enabled) ++enabledPlugins;
	}
	const auto accounts = int(Core::App().domain().accounts().size());
	const auto &s = MakuGram::Settings::instance();
	const auto chatsMode = ChatGrid::IsEnabled()
		? QString::fromUtf8("Умные плитки")
		: (s.compactChatList() ? QString::fromUtf8("Компактный (%1 px)").arg(s.compactChatListHeight()) : QString::fromUtf8("Стандартный"));
	const auto text = QString::fromUtf8(
		"TiGram Desktop v%1\n"
		"• Аккаунтов: %2\n"
		"• Плагинов: %3 / %4 активно\n"
		"• Режим списка чатов: %5\n"
		"• Ночной режим: %6\n"
		"• Режим призрака: %7\n"
		"• Режим стримера: %8\n"
		"• Снег: %9\n"
		"• Авто-новости без Premium: %10")
		.arg(QString::fromLatin1(AppVersionStr))
		.arg(accounts)
		.arg(enabledPlugins)
		.arg(int(plugins.size()))
		.arg(chatsMode)
		.arg(Window::Theme::IsNightMode() ? QString::fromUtf8("Вкл") : QString::fromUtf8("Выкл"))
		.arg(AyuSettings::ghost(&controller->session()).isGhostModeActive() ? QString::fromUtf8("Вкл") : QString::fromUtf8("Выкл"))
		.arg(AyuSettings::getInstance().streamerMode() ? QString::fromUtf8("Вкл") : QString::fromUtf8("Выкл"))
		.arg(s.snowEnabled() ? QString::fromUtf8("Вкл") : QString::fromUtf8("Выкл"))
		.arg(s.autoNewsWithoutPremium() ? QString::fromUtf8("Вкл") : QString::fromUtf8("Выкл"));
	controller->show(Ui::MakeInformBox(text));
}

void ExecuteDrawerItem(
		not_null<Window::SessionController*> controller,
		const BarItemConfig &it) {
	const auto &type = it.type;
	if (type == u"my_profile"_q) {
		controller->window().hideSettingsAndLayer();
		controller->showSection(
			Info::Stories::MakeMyProfile(controller->session().user()));
	} else if (type == u"proxy"_q) {
		controller->show(ProxiesBoxController::CreateOwningBox(&controller->session().account()));
	} else if (type == u"new_group"_q) {
		controller->showNewGroup();
	} else if (type == u"new_channel"_q) {
		controller->showNewChannel();
	} else if (type == u"contacts"_q) {
		controller->show(PrepareContactsBox(controller));
	} else if (type == u"calls"_q) {
		::Calls::ShowCallsBox(controller);
	} else if (type == u"saved_messages"_q) {
		controller->window().hideSettingsAndLayer();
		controller->showPeerHistory(controller->session().user());
	} else if (type == u"lread"_q) {
		auto &ghost = AyuSettings::ghost(&controller->session());
		const auto prev = ghost.sendReadMessages();
		ghost.setSendReadMessages(false);
		MarkAsReadChatList(controller->session().data().chatsList());
		ghost.setSendReadMessages(prev);
		Ui::Toast::Show(QString::fromUtf8("Прочитано локально"));
	} else if (type == u"sread"_q) {
		controller->show(Ui::MakeConfirmBox({
			.text = tr::ayu_ReadConfirmationBoxQuestion(),
			.confirmed = [=](Fn<void()> &&close) {
				auto &ghost = AyuSettings::ghost(&controller->session());
				const auto prev = ghost.sendReadMessages();
				ghost.setSendReadMessages(true);
				MarkAsReadChatList(controller->session().data().chatsList());
				ghost.setSendReadMessages(prev);
				close();
			},
			.confirmText = tr::ayu_ReadConfirmationBoxActionText(),
		}));
	} else if (type == u"wallet"_q) {
		controller->window().hideSettingsAndLayer();
		Wallet::ShowWallet(&controller->session());
	} else if (type == u"news"_q) {
		controller->window().hideSettingsAndLayer();
		controller->openNews();
	} else if (type == u"recent_posts"_q) {
		controller->window().hideSettingsAndLayer();
		MakuGram::RecentPosts::OpenRecentReadPostsSection(controller);
	} else if (type == u"settings"_q) {
		controller->showSettings();
	} else if (type == u"tigram_settings"_q) {
		controller->showSettings(::Settings::AyuMain::Id());
	} else if (type == u"plugins"_q) {
		controller->showSettings(::Settings::PluginsId());
	} else if (type == u"night_mode"_q) {
		Window::Theme::ToggleNightMode();
		Window::Theme::KeepApplied();
	} else if (type == u"ghost_mode"_q) {
		auto &g = AyuSettings::ghost(&controller->session());
		g.setGhostModeEnabled(!g.isGhostModeActive());
	} else if (type == u"streamer_mode"_q) {
		auto &ayu = AyuSettings::getInstance();
		ayu.setStreamerMode(!ayu.streamerMode());
	} else if (type == u"system_summary"_q) {
		ShowSystemSummaryBox(controller);
	} else if (type == u"plugin_menu"_q) {
		const auto sep = it.target.indexOf(':');
		if (sep <= 0) return;
		const auto pluginId = it.target.left(sep);
		const auto itemId = it.target.mid(sep + 1);
		if (pluginId == u"clawd_pet"_q && itemId == u"clawd_toggle"_q) {
			bool shown = true;
			for (const auto &s : Plugins::Manager::instance().pluginSettings(u"clawd_pet"_q)) {
				if (s.key == u"show"_q) {
					shown = s.boolValue;
					break;
				}
			}
			const auto next = !shown;
			Plugins::Manager::instance().setPluginSetting(u"clawd_pet"_q, u"show"_q, next);
			Ui::Toast::Show(MakuGram::Tr::Get(
				next ? QString::fromUtf8("Clawd показан") : QString::fromUtf8("Clawd скрыт"),
				next ? u"Clawd shown"_q : u"Clawd hidden"_q));
			controller->window().hideSettingsAndLayer();
			return;
		}
		Plugins::Manager::instance().triggerMenuItem(pluginId, itemId);
	} else {
		const auto target = it.target.trimmed();
		if (target.isEmpty()) return;
		if (target.startsWith(u"tg://"_q, Qt::CaseInsensitive)) {
			UrlClickHandler::Open(target);
		} else if (target.startsWith(u"http://"_q, Qt::CaseInsensitive)
			|| target.startsWith(u"https://"_q, Qt::CaseInsensitive)) {
			QDesktopServices::openUrl(QUrl(target));
		} else if (target.startsWith('@')) {
			controller->window().hideSettingsAndLayer();
			controller->showPeerByLink(Window::PeerByLinkInfo{ .usernameOrId = target.mid(1) });
		} else if (target.endsWith(u".exe"_q, Qt::CaseInsensitive)
			|| target.endsWith(u".bat"_q, Qt::CaseInsensitive)) {
			QProcess::startDetached(target, {});
		} else {
			QDesktopServices::openUrl(QUrl::fromLocalFile(target));
		}
	}
}

void ShowItemEditDialog(
		not_null<Window::SessionController*> controller,
		int editIndex) {
	auto allItems = MakuGram::Settings::instance().sidebarItems();
	const auto isNew = (editIndex < 0 || editIndex >= int(allItems.size()));
	BarItemConfig current;
	if (!isNew) {
		current = allItems[editIndex];
	} else {
		current.id = u"custom_%1"_q.arg(QDateTime::currentMSecsSinceEpoch());
		current.type = u"custom"_q;
		current.enabled = true;
	}
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setWidth(st::boxWidth);
		box->setTitle(Tr::Value(
			isNew ? QString::fromUtf8("Новый пункт меню") : QString::fromUtf8("Изменить пункт"),
			isNew ? u"New menu item"_q : u"Edit item"_q));
		const auto container = box->verticalLayout();
		const auto labelField = container->add(
			object_ptr<Ui::InputField>(container, st::defaultInputField, Tr::Value(QString::fromUtf8("Название"), u"Label"_q), current.label),
			st::boxRowPadding);

		Ui::AddSkip(container, st::defaultVerticalListSkip);
		const auto typeState = std::make_shared<QString>(current.type);
		const auto targetState = std::make_shared<QString>(current.target);
		const auto actionLabel = std::make_shared<rpl::event_stream<QString>>();
		const auto actionBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(QString::fromUtf8("Действие: ") + ActionLabelFor(*typeState, *targetState))
					| rpl::then(actionLabel->events()),
				st::settingsButtonNoIcon));

		const auto targetWrap = container->add(
			object_ptr<Ui::SlideWrap<Ui::InputField>>(
				container,
				object_ptr<Ui::InputField>(container, st::defaultInputField, Tr::Value(QString::fromUtf8("Куда ведёт (@username, URL, tg://, путь)"), u"Target (@username, URL, tg://, path)"_q), current.target),
				st::boxRowPadding))->setDuration(0);
		targetWrap->toggle(*typeState == u"custom"_q, anim::type::instant);
		const auto targetField = targetWrap->entity();

		actionBtn->setClickedCallback([=] {
			const auto choices = ActionChoicesWithPlugins();
			std::vector<QString> labels;
			labels.reserve(choices.size());
			int currentIdx = int(choices.size()) - 1;
			for (int i = 0; i < int(choices.size()); ++i) {
				labels.push_back(choices[i].label);
				if (choices[i].type == *typeState
					&& (*typeState != u"plugin_menu"_q || choices[i].target == *targetState)) {
					currentIdx = i;
				}
			}
			controller->show(Box([=](not_null<Ui::GenericBox*> sbox) {
				sbox->setTitle(Tr::Value(QString::fromUtf8("Что делает пункт"), u"Item action"_q));
				SingleChoiceBox(sbox, {
					.title = Tr::Value(QString::fromUtf8("Что делает пункт"), u"Item action"_q),
					.options = labels,
					.initialSelection = currentIdx,
					.callback = [=](int selected) {
						if (selected < 0 || selected >= int(choices.size())) return;
						*typeState = choices[selected].type;
						*targetState = choices[selected].target;
						actionLabel->fire_copy(QString::fromUtf8("Действие: ") + choices[selected].label);
						targetWrap->toggle(*typeState == u"custom"_q, anim::type::instant);
						if (labelField->getLastText().trimmed().isEmpty() && *typeState != u"custom"_q) {
							labelField->setText(choices[selected].label);
						}
					},
				});
			}));
		});

		Ui::AddSkip(container, st::defaultVerticalListSkip);
		const auto iconField = container->add(
			object_ptr<Ui::InputField>(container, st::defaultInputField, Tr::Value(QString::fromUtf8("Значок (выберите ниже, эмодзи или путь)"), u"Icon (pick below, emoji or path)"_q), current.icon),
			st::boxRowPadding);

		Ui::AddSkip(container, st::defaultVerticalListSkip);
		const auto iconGrid = container->add(
			object_ptr<IconGridWidget>(container, iconField),
			st::boxRowPadding);
		iconField->changes() | rpl::on_next([=] {
			iconGrid->refresh();
		}, iconGrid->lifetime());

		Ui::AddSkip(container, st::defaultVerticalListSkip);
		const auto spanName = [](int sp) {
			if (sp == 2) return QString::fromUtf8("На треть (3 в ряд)");
			if (sp == 1) return QString::fromUtf8("На половину (2 в ряд)");
			return QString::fromUtf8("Обычный (полная ширина)");
		};
		const auto spanState = std::make_shared<int>(FolderRail::SidebarItemSpan(current.id));
		const auto spanLabel = std::make_shared<rpl::event_stream<QString>>();
		const auto spanBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(QString::fromUtf8("Размер: ") + spanName(*spanState))
					| rpl::then(spanLabel->events()),
				st::settingsButtonNoIcon));
		spanBtn->setClickedCallback([=] {
			controller->show(Box([=](not_null<Ui::GenericBox*> sbox) {
				SingleChoiceBox(sbox, {
					.title = Tr::Value(QString::fromUtf8("Размер пункта"), u"Item size"_q),
					.options = std::vector<QString>{
						spanName(0),
						spanName(1),
						spanName(2),
					},
					.initialSelection = *spanState,
					.callback = [=](int selected) {
						*spanState = std::clamp(selected, 0, 2);
						spanLabel->fire_copy(QString::fromUtf8("Размер: ") + spanName(*spanState));
					},
				});
			}));
		});

		box->addButton(tr::lng_settings_save(), [=] {
			auto list = MakuGram::Settings::instance().sidebarItems();
			auto updated = current;
			updated.type = *typeState;
			updated.label = labelField->getLastText().trimmed();
			updated.icon = iconField->getLastText().trimmed();
			updated.target = (*typeState == u"custom"_q)
				? targetField->getLastText().trimmed()
				: ((*typeState == u"plugin_menu"_q) ? *targetState : QString());
			if (updated.label.isEmpty()) {
				updated.label = (*typeState == u"custom"_q && !updated.target.isEmpty())
					? updated.target
					: ActionLabelFor(*typeState, updated.target);
			}
			if (isNew) {
				list.push_back(updated);
			} else if (editIndex < int(list.size())) {
				list[editIndex] = updated;
			}
			FolderRail::SetSidebarItemSpan(updated.id, *spanState);
			MakuGram::Settings::instance().setSidebarItems(list);
			box->closeBox();
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

class DrawerGridWidget final : public Ui::RpWidget {
public:
	DrawerGridWidget(
		QWidget *parent,
		not_null<Window::SessionController*> controller)
	: Ui::RpWidget(parent)
	, _controller(controller) {
		setMouseTracking(true);
		gLiveDrawerGrids.push_back(QPointer<DrawerGridWidget>(this));

		SyncPluginDrawerItems();
		rpl::merge(
			MakuGram::Settings::instance().sidebarConfigChanges(),
			MakuGram::Settings::instance().sidebarCompactChanges() | rpl::to_empty,
			FolderRail::SidebarLayoutChanges(),
			Window::Theme::IsNightModeValue() | rpl::to_empty,
			AyuSettings::getInstance().streamerModeValue() | rpl::to_empty
		) | rpl::on_next([=] {
			ReadTileFontSize(true);
			relayout();
			update();
		}, lifetime());
		Plugins::Manager::instance().changes() | rpl::on_next([=] {
			SyncPluginDrawerItems();
			relayout();
			update();
		}, lifetime());

		widthValue() | rpl::on_next([=](int) {
			relayout();
		}, lifetime());
		relayout();
	}

	void refreshFontSize() {
		relayout();
		update();
	}

	void beginEdit() {
		if (_editing) return;
		_snapshotItems = MakuGram::Settings::instance().sidebarItems();
		_snapshotSpans.clear();
		for (const auto &it : _snapshotItems) {
			const auto sp = FolderRail::SidebarItemSpan(it.id);
			if (sp > 0) {
				_snapshotSpans.insert(it.id, sp);
			}
		}
		_editing = true;
		_dragging = false;
		_resizing = false;
		_pressed = -1;
		_dragIndex = -1;
		_dropIndex = -1;
		_resizeIndex = -1;
		relayout();
		update();
	}

	void commitEdit() {
		if (!_editing) return;
		_editing = false;
		_dragging = false;
		_resizing = false;
		_pressed = -1;
		_dragIndex = -1;
		_dropIndex = -1;
		_resizeIndex = -1;
		_snapshotItems.clear();
		_snapshotSpans.clear();
		relayout();
		update();
	}

	void cancelEdit() {
		if (!_editing) return;
		const auto current = MakuGram::Settings::instance().sidebarItems();
		for (const auto &it : current) {
			FolderRail::SetSidebarItemSpan(it.id, _snapshotSpans.value(it.id, 0));
		}
		for (const auto &it : _snapshotItems) {
			FolderRail::SetSidebarItemSpan(it.id, _snapshotSpans.value(it.id, 0));
		}
		MakuGram::Settings::instance().setSidebarItems(_snapshotItems);
		_editing = false;
		_dragging = false;
		_resizing = false;
		_pressed = -1;
		_dragIndex = -1;
		_dropIndex = -1;
		_resizeIndex = -1;
		_snapshotItems.clear();
		_snapshotSpans.clear();
		relayout();
		update();
	}

	void setEditMode(bool editing) {
		if (editing) {
			beginEdit();
		} else {
			commitEdit();
		}
	}

	[[nodiscard]] bool isEditMode() const {
		return _editing;
	}

protected:
	void paintEvent(QPaintEvent *) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto items = visibleItems();
		const auto w = std::max(120, width() > 0 ? width() : st::mainMenuWidth);

		for (int i = 0; i < int(items.size()); ++i) {
			const auto &it = items[i];
			const auto r = _rects[i];
			const auto span = FolderRail::SidebarItemSpan(it.id);
			const auto compactTile = (span > 0);
			const auto isThird = (span == 2);
			const auto hovered = (i == _hovered) && !_dragging && !_resizing;
			const auto isDragSrc = _dragging && (i == _dragIndex);
			const auto padX = style::ConvertScale(8);
			const auto cardRect = compactTile
				? r.adjusted(1, style::ConvertScale(2), -1, -style::ConvertScale(2))
				: r.adjusted(padX, style::ConvertScale(2), -padX, -style::ConvertScale(2));

			p.save();
			if (isDragSrc) {
				p.setPen(QPen(st::windowBgActive->c, 2.0, Qt::DashLine));
				p.setBrush(Qt::NoBrush);
				p.drawRoundedRect(cardRect, style::ConvertScale(10), style::ConvertScale(10));
				p.restore();
				continue;
			}

			// Background: clean & flat in normal mode (no permanent card highlight on compact tiles!).
			if (_editing) {
				const auto active = (i == _dropIndex && _dragging) || hovered;
				auto fill = active ? st::windowActiveTextFg->c : QColor(0, 0, 0, 0);
				if (active) fill.setAlpha(24);
				auto border = active ? st::windowActiveTextFg->c : st::windowSubTextFg->c;
				if (!active) border.setAlpha(55);
				p.setPen(QPen(border, active ? 1.5 : 1.0));
				p.setBrush(fill);
				p.drawRoundedRect(cardRect, style::ConvertScale(10), style::ConvertScale(10));
			} else if (hovered) {
				p.setPen(Qt::NoPen);
				p.setBrush(st::mainMenuButton.textBgOver);
				p.drawRoundedRect(cardRect, style::ConvertScale(10), style::ConvertScale(10));
			}

			// Icon & Label
			const auto *fi = IconPack::LookupFolderIconByName(it.icon);
			const auto *fallbackIcon = DefaultIconForType(it.type);
			const auto iconColor = st::menuIconFg->c;
			if (compactTile) {
				const auto iconSz = style::ConvertScale(isThird ? 20 : 22);
				auto f = st::normalFont->f;
				f.setPixelSize(style::ConvertScale(ReadTileFontSize()));
				p.setFont(f);
				const auto fm = QFontMetrics(f);
				const auto maxTextW = std::max(16, cardRect.width() - style::ConvertScale(6));
				const auto textBound = fm.boundingRect(
					QRect(0, 0, maxTextW, fm.lineSpacing() * 2 + 2),
					Qt::AlignHCenter | Qt::TextWordWrap,
					it.label);
				const auto gapY = style::ConvertScale(3);
				const auto textH = std::min(textBound.height(), fm.lineSpacing() * 2 + 2);
				const auto totalH = iconSz + gapY + textH;
				const auto startY = cardRect.y() + std::max(style::ConvertScale(4), (cardRect.height() - totalH) / 2);

				const auto ir = QRect(cardRect.x() + (cardRect.width() - iconSz) / 2, startY, iconSz, iconSz);
				if (fi) fi->paintInCenter(p, ir, iconColor);
				else if (!it.icon.isEmpty() && it.icon.size() <= 4) {
					p.setPen(st::mainMenuButton.textFg);
					p.drawText(ir, Qt::AlignCenter, it.icon);
				} else fallbackIcon->paintInCenter(p, ir, iconColor);

				const auto trRect = QRect(cardRect.x() + style::ConvertScale(3), startY + iconSz + gapY, maxTextW, textH + 2);
				p.setPen(st::mainMenuButton.textFg);
				p.drawText(trRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, it.label);
			} else {
				const auto iconLeft = st::mainMenuButton.iconLeft;
				const auto textLeft = st::mainMenuButton.padding.left();
				const auto iconSz = style::ConvertScale(24);
				const auto ir = QRect(r.x() + iconLeft, r.y() + (r.height() - iconSz) / 2, iconSz, iconSz);
				if (fi) fi->paintInCenter(p, ir, iconColor);
				else if (!it.icon.isEmpty() && it.icon.size() <= 4) {
					p.setPen(st::mainMenuButton.textFg);
					p.drawText(ir, Qt::AlignCenter, it.icon);
				} else fallbackIcon->paintInCenter(p, ir, iconColor);

				const auto rightReserve = (_editing && hovered)
					? style::ConvertScale(72)
					: (IsToggleType(it.type) && !_editing ? style::ConvertScale(54) : style::ConvertScale(16));
				const auto trRect = QRect(r.x() + textLeft, r.y(), std::max(20, r.width() - textLeft - rightReserve), r.height());
				p.setPen(st::mainMenuButton.textFg);
				p.setFont(st::mainMenuButton.style.font);
				p.drawText(trRect, Qt::AlignVCenter | Qt::AlignLeft, st::mainMenuButton.style.font->elided(it.label, trRect.width()));

				if (!_editing && IsToggleType(it.type)) {
					const auto on = ToggleStateFor(_controller, it.type);
					const auto swW = style::ConvertScale(34);
					const auto swH = style::ConvertScale(20);
					const auto knobSz = style::ConvertScale(14);
					const auto knobPad = style::ConvertScale(3);
					const auto sw = QRectF(r.right() - swW - style::ConvertScale(14), r.y() + (r.height() - swH) / 2.0, swW, swH);
					p.setPen(Qt::NoPen);
					p.setBrush(on ? st::windowBgActive : st::windowBgRipple);
					p.drawRoundedRect(sw, swH / 2.0, swH / 2.0);
					const auto knobX = on ? (sw.right() - knobSz - knobPad) : (sw.left() + knobPad);
					p.setBrush(QColor(255, 255, 255));
					p.drawEllipse(QRectF(knobX, sw.top() + knobPad, knobSz, knobSz));
				}
			}

			// Hover-only 2 action icons in edit mode: clean transparent icons (tint only on direct hover)
			if (_editing && hovered) {
				const auto [editR, delR] = editDeleteRects(r, span);
				if (_hoverEditBtn) {
					p.setPen(Qt::NoPen);
					auto bgE = st::windowActiveTextFg->c;
					bgE.setAlpha(40);
					p.setBrush(bgE);
					p.drawEllipse(editR);
				}
				st::menuIconEdit.paintInCenter(p, editR, st::windowActiveTextFg->c);

				if (_hoverDelBtn) {
					p.setPen(Qt::NoPen);
					auto bgD = st::attentionButtonFg->c;
					bgD.setAlpha(40);
					p.setBrush(bgD);
					p.drawEllipse(delR);
				}
				st::menuIconDelete.paintInCenter(p, delR, st::attentionButtonFg->c);

				// Subtle corner resize grip in edit mode
				p.setPen(QPen(st::windowActiveTextFg->c, 1.8, Qt::SolidLine, Qt::RoundCap));
				const auto gx = cardRect.right() - style::ConvertScale(4);
				const auto gy = cardRect.bottom() - style::ConvertScale(4);
				p.drawLine(gx - 6, gy, gx, gy - 6);
				p.drawLine(gx - 2, gy, gx, gy - 2);
			}
			p.restore();
		}

		// Live resize preview in edit mode (supports 1/1, 1/2, 1/3)
		if (_resizing && _resizeIndex >= 0 && _resizeIndex < int(items.size())) {
			const auto r = _rects[_resizeIndex];
			const auto pad = style::ConvertScale(8);
			const auto gap = style::ConvertScale(6);
			const auto halfW = (w - pad * 2 - gap) / 2;
			const auto thirdW = (w - pad * 2 - gap * 2) / 3;
			const auto previewW = (_resizePreviewSpan == 2)
				? thirdW
				: (_resizePreviewSpan == 1 ? halfW : (w - pad * 2));
			const auto previewH = (_resizePreviewSpan > 0) ? compactHalfHeight() : nativeRowHeight();
			const auto px = (_resizePreviewSpan > 0)
				? std::clamp(r.x(), pad, w - pad - previewW)
				: pad;
			const auto pr = QRect(px, r.y() + 2, previewW, previewH - 4);
			auto c = st::windowBgActive->c;
			c.setAlpha(55);
			p.setBrush(c);
			p.setPen(QPen(st::windowBgActive->c, 2.0));
			p.drawRoundedRect(pr, style::ConvertScale(10), style::ConvertScale(10));
		}

		// Clean "+ Добавить пункт" button at the very bottom (ONLY in edit mode)
		if (_editing && !_addRect.isEmpty()) {
			auto fill = _hoverAdd ? st::windowBgActive->c : st::windowBgOver->c;
			if (_hoverAdd) fill.setAlphaF(0.18);
			p.setPen(QPen(_hoverAdd ? st::windowActiveTextFg->c : st::windowBgRipple->c, 1.0));
			p.setBrush(fill);
			p.drawRoundedRect(_addRect, 10, 10);

			const auto label = QString::fromUtf8("Добавить пункт");
			p.setFont(st::mainMenuButton.style.font);
			const auto tw = st::mainMenuButton.style.font->width(label);
			const auto iconSz = 22;
			const auto totalW = iconSz + 8 + tw;
			const auto sx = _addRect.x() + (_addRect.width() - totalW) / 2;
			const auto ir = QRect(sx, _addRect.y() + (_addRect.height() - iconSz) / 2, iconSz, iconSz);
			st::menuIconAddToFolder.paintInCenter(p, ir, st::windowActiveTextFg->c);
			p.setPen(st::windowActiveTextFg);
			p.drawText(QRect(ir.right() + 8, _addRect.y(), tw + 4, _addRect.height()), Qt::AlignVCenter | Qt::AlignLeft, label);
		}

		// Shape-matched drag ghost
		if (_dragging && _dragIndex >= 0 && _dragIndex < int(items.size())) {
			const auto &it = items[_dragIndex];
			const auto dragSpan = FolderRail::SidebarItemSpan(it.id);
			const auto half = (dragSpan > 0);
			const auto base = _rects[_dragIndex];
			const auto padX = style::ConvertScale(8);
			const auto cardBase = half
				? base.adjusted(1, style::ConvertScale(2), -1, -style::ConvertScale(2))
				: base.adjusted(padX, style::ConvertScale(2), -padX, -style::ConvertScale(2));
			const auto ghost = cardBase.translated(_dragPos - _pressPos);
			p.save();
			p.setOpacity(0.95);
			p.setPen(QPen(st::windowBgActive->c, 2.0));
			p.setBrush(st::dialogsBgOver);
			p.drawRoundedRect(ghost, half ? 12 : 8, half ? 12 : 8);
			const auto *fi = IconPack::LookupFolderIconByName(it.icon);
			const auto *fallbackIcon = DefaultIconForType(it.type);
			const auto iconColor = st::menuIconFg->c;
			if (half) {
				const auto ir = QRect(ghost.x() + (ghost.width() - 24) / 2, ghost.y() + 8, 24, 24);
				if (fi) fi->paintInCenter(p, ir, iconColor);
				else if (!it.icon.isEmpty() && it.icon.size() <= 4) {
					p.setPen(st::mainMenuButton.textFg);
					p.drawText(ir, Qt::AlignCenter, it.icon);
				} else fallbackIcon->paintInCenter(p, ir, iconColor);
				const auto trRect = QRect(ghost.x() + 6, ghost.y() + 34, ghost.width() - 12, ghost.height() - 36);
				p.setPen(st::mainMenuButton.textFg);
				auto f = st::normalFont->f;
				f.setPixelSize(style::ConvertScale(ReadTileFontSize()));
				p.setFont(f);
				p.drawText(trRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, it.label);
			} else {
				const auto ir = QRect(ghost.x() + 18, ghost.y() + (ghost.height() - 24) / 2, 24, 24);
				if (fi) fi->paintInCenter(p, ir, iconColor);
				else if (!it.icon.isEmpty() && it.icon.size() <= 4) {
					p.setPen(st::mainMenuButton.textFg);
					p.drawText(ir, Qt::AlignCenter, it.icon);
				} else fallbackIcon->paintInCenter(p, ir, iconColor);
				p.setPen(st::mainMenuButton.textFg);
				p.setFont(st::mainMenuButton.style.font);
				const auto trRect = QRect(ghost.x() + 54, ghost.y(), std::max(20, ghost.width() - 66), ghost.height());
				p.drawText(trRect, Qt::AlignVCenter | Qt::AlignLeft, st::mainMenuButton.style.font->elided(it.label, trRect.width()));
			}
			p.restore();
		}
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		const auto pos = e->pos();
		_hoverAdd = _editing && _addRect.contains(pos);
		const auto w = std::max(120, width() > 0 ? width() : st::mainMenuWidth);

		if (_editing && _resizing && _resizeIndex >= 0 && _resizeIndex < int(_rects.size())) {
			const auto r = _rects[_resizeIndex];
			const auto relX = pos.x() - r.x();
			_resizePreviewSpan = (relX < w * 0.42) ? 2 : ((relX < w * 0.72) ? 1 : 0);
			setCursor(Qt::SizeHorCursor);
			update();
			return;
		}
		if (_editing && _pressed >= 0 && (e->buttons() & Qt::LeftButton)) {
			if ((pos - _pressPos).manhattanLength() > 5) {
				_dragging = true;
				_dragIndex = _pressed;
				_dragPos = pos;
				_dropIndex = hitTest(pos);
				setCursor(style::cur_sizeall);
				update();
				return;
			}
		}
		const auto idx = hitTest(pos);
		bool overResize = false;
		_hoverEditBtn = false;
		_hoverDelBtn = false;
		if (_editing && idx >= 0) {
			const auto vis = visibleItems();
			if (idx < int(vis.size())) {
				const auto span = FolderRail::SidebarItemSpan(vis[idx].id);
				const auto [editR, delR] = editDeleteRects(_rects[idx], span);
				_hoverEditBtn = editR.contains(pos);
				_hoverDelBtn = delR.contains(pos);
				overResize = hitResizeHandle(_rects[idx], span, pos);
			}
		}
		_hovered = idx;
		setCursor(overResize
			? Qt::SizeHorCursor
			: ((idx >= 0 || _hoverAdd) ? style::cur_pointer : style::cur_default));
		update();
	}

	void mousePressEvent(QMouseEvent *e) override {
		if (e->button() == Qt::RightButton && !_editing) {
			const auto idx = hitTest(e->pos());
			if (idx >= 0) {
				const auto vis = visibleItems();
				if (idx < int(vis.size()) && vis[idx].type == u"plugin_menu"_q) {
					const auto sep = vis[idx].target.indexOf(':');
					const auto pluginId = (sep > 0) ? vis[idx].target.left(sep) : QString();
					if (!pluginId.isEmpty() && !Plugins::Manager::instance().pluginSettings(pluginId).empty()) {
						const auto menu = Ui::CreateChild<Ui::PopupMenu>(this, st::popupMenuWithIcons);
						const auto label = vis[idx].label;
						menu->addAction(
							MakuGram::Tr::Get(QString::fromUtf8("Настройки плагина"), u"Plugin settings"_q),
							[=] { Plugins::ShowPluginSettingsBox(_controller, pluginId, label); },
							&st::menuIconSettings);
						menu->setDestroyedCallback([=] { menu->deleteLater(); });
						menu->popup(e->globalPosition().toPoint());
						return;
					}
				}
			}
			return;
		}
		if (e->button() != Qt::LeftButton) return;
		const auto pos = e->pos();
		if (_editing && _addRect.contains(pos)) {
			openAddMenu(e->globalPosition().toPoint());
			return;
		}
		const auto idx = hitTest(pos);
		if (idx < 0) return;
		if (_editing) {
			const auto vis = visibleItems();
			const auto span = FolderRail::SidebarItemSpan(vis[idx].id);
			const auto r = _rects[idx];
			const auto [editR, delR] = editDeleteRects(r, span);
			const auto allIdx = findAllIndex(vis[idx].id);
			if (delR.contains(pos) && allIdx >= 0) {
				auto list = MakuGram::Settings::instance().sidebarItems();
				list[allIdx].enabled = false;
				MakuGram::Settings::instance().setSidebarItems(list);
				return;
			}
			if (editR.contains(pos) && allIdx >= 0) {
				ShowItemEditDialog(_controller, allIdx);
				return;
			}
			if (hitResizeHandle(r, span, pos)) {
				_resizing = true;
				_resizeIndex = idx;
				_resizePreviewSpan = span;
				_pressPos = pos;
				update();
				return;
			}
			_pressed = idx;
			_pressPos = pos;
			_dragPos = pos;
			return;
		}
		_pressed = idx;
		_pressPos = pos;
	}

	void mouseReleaseEvent(QMouseEvent *e) override {
		if (e->button() != Qt::LeftButton) return;
		if (_resizing) {
			const auto vis = visibleItems();
			if (_resizeIndex >= 0 && _resizeIndex < int(vis.size())) {
				const auto id = vis[_resizeIndex].id;
				const auto curSpan = FolderRail::SidebarItemSpan(id);
				const auto nextSpan = ((e->pos() - _pressPos).manhattanLength() <= 5)
					? ((curSpan + 1) % 3)
					: _resizePreviewSpan;
				FolderRail::SetSidebarItemSpan(id, nextSpan);
			}
			_resizing = false;
			_resizeIndex = -1;
			setCursor(style::cur_pointer);
			update();
			return;
		}
		if (_dragging && _dragIndex >= 0 && _dropIndex >= 0 && _dragIndex != _dropIndex) {
			const auto vis = visibleItems();
			if (_dragIndex < int(vis.size()) && _dropIndex < int(vis.size())) {
				const auto srcId = vis[_dragIndex].id;
				const auto dstId = vis[_dropIndex].id;
				auto list = MakuGram::Settings::instance().sidebarItems();
				const auto srcAll = findAllIndex(srcId);
				const auto dstAll = findAllIndex(dstId);
				if (srcAll >= 0 && dstAll >= 0) {
					const auto moved = list[srcAll];
					list.erase(list.begin() + srcAll);
					list.insert(list.begin() + dstAll, moved);
					MakuGram::Settings::instance().setSidebarItems(list);
				}
			}
		} else if (!_editing && _pressed >= 0) {
			const auto vis = visibleItems();
			if (_pressed < int(vis.size()) && _rects[_pressed].contains(e->pos())) {
				ExecuteDrawerItem(_controller, vis[_pressed]);
			}
		}
		_dragging = false;
		_pressed = -1;
		_dragIndex = -1;
		_dropIndex = -1;
		setCursor(style::cur_pointer);
		update();
	}

	int resizeGetHeight(int newWidth) override {
		return computeLayout(std::max(style::ConvertScale(120), newWidth));
	}

	void leaveEventHook(QEvent *) override {
		_hovered = -1;
		_hoverAdd = false;
		_hoverEditBtn = false;
		_hoverDelBtn = false;
		update();
	}

private:
	[[nodiscard]] int nativeRowHeight() const {
		return std::max(
			style::ConvertScale(44),
			st::mainMenuButton.padding.top()
				+ st::mainMenuButton.style.font->height
				+ st::mainMenuButton.padding.bottom());
	}

	[[nodiscard]] int compactHalfHeight() const {
		return std::max(style::ConvertScale(54), int(std::round(nativeRowHeight() * 1.28)));
	}
	[[nodiscard]] std::pair<QRect, QRect> editDeleteRects(const QRect &r, int span) const {
		const auto compactTile = (span > 0);
		const auto isThird = (span == 2);
		const auto padX = style::ConvertScale(8);
		const auto cardRect = compactTile
			? r.adjusted(1, style::ConvertScale(2), -1, -style::ConvertScale(2))
			: r.adjusted(padX, style::ConvertScale(2), -padX, -style::ConvertScale(2));
		const auto sz = style::ConvertScale(isThird ? 24 : 28);
		if (isThird) {
			const auto editR = QRect(cardRect.x() + style::ConvertScale(2), cardRect.y() + style::ConvertScale(2), sz, sz);
			const auto delR = QRect(cardRect.right() - sz - style::ConvertScale(2), cardRect.y() + style::ConvertScale(2), sz, sz);
			return { editR, delR };
		}
		const auto by = compactTile
			? (cardRect.y() + style::ConvertScale(3))
			: (cardRect.y() + (cardRect.height() - sz) / 2);
		const auto delR = QRect(cardRect.right() - sz - style::ConvertScale(5), by, sz, sz);
		const auto editR = QRect(delR.left() - sz - style::ConvertScale(4), by, sz, sz);
		return { editR, delR };
	}

	[[nodiscard]] bool hitResizeHandle(const QRect &r, int span, const QPoint &pos) const {
		const auto [editR, delR] = editDeleteRects(r, span);
		if (editR.contains(pos) || delR.contains(pos)) {
			return false;
		}
		const auto padX = style::ConvertScale(8);
		const auto cardRect = (span > 0)
			? r.adjusted(1, style::ConvertScale(2), -1, -style::ConvertScale(2))
			: r.adjusted(padX, style::ConvertScale(2), -padX, -style::ConvertScale(2));
		const auto corner = QRect(cardRect.right() - 18, cardRect.bottom() - 18, 20, 20);
		return corner.contains(pos);
	}

	[[nodiscard]] std::vector<BarItemConfig> visibleItems() const {
		std::vector<BarItemConfig> out;
		for (const auto &it : MakuGram::Settings::instance().sidebarItems()) {
			if (!it.enabled) continue;
			if (it.type == u"plugin_menu"_q && !IsPluginItemCurrentlyActive(it.target)) {
				continue;
			}
			out.push_back(it);
		}
		return out;
	}

	[[nodiscard]] int findAllIndex(const QString &id) const {
		const auto list = MakuGram::Settings::instance().sidebarItems();
		for (int i = 0; i < int(list.size()); ++i) {
			if (list[i].id == id) return i;
		}
		return -1;
	}

	[[nodiscard]] int hitTest(const QPoint &pos) const {
		for (int i = 0; i < int(_rects.size()); ++i) {
			if (_rects[i].contains(pos)) return i;
		}
		return -1;
	}

	void openAddMenu(const QPoint &globalPos) {
		const auto menu = Ui::CreateChild<Ui::PopupMenu>(this, st::popupMenuWithIcons);
		menu->addAction(
			QString::fromUtf8("Создать свой пункт..."),
			[=] { ShowItemEditDialog(_controller, -1); },
			&st::menuIconAddToFolder);
		const auto all = MakuGram::Settings::instance().sidebarItems();
		bool anyHidden = false;
		for (int i = 0; i < int(all.size()); ++i) {
			if (!all[i].enabled) {
				if (!anyHidden) {
					menu->addSeparator();
					anyHidden = true;
				}
				const auto id = all[i].id;
				menu->addAction(
					all[i].label,
					[=] {
						auto list = MakuGram::Settings::instance().sidebarItems();
						for (auto &x : list) {
							if (x.id == id) { x.enabled = true; break; }
						}
						MakuGram::Settings::instance().setSidebarItems(list);
					},
					DefaultIconForType(all[i].type));
			}
		}
		menu->setDestroyedCallback([=] { menu->deleteLater(); });
		menu->popup(globalPos);
	}

	int computeLayout(int w) {
		const auto pad = style::ConvertScale(8);
		const auto gap = style::ConvertScale(6);
		const auto normalH = nativeRowHeight();
		const auto compactH = compactHalfHeight();
		const auto halfW = (w - pad * 2 - gap) / 2;
		const auto thirdW = (w - pad * 2 - gap * 2) / 3;

		const auto items = visibleItems();
		_rects.clear();
		_rects.reserve(items.size());

		int y = 0;
		int usedUnits = 0;
		int rowX = pad;
		for (const auto &it : items) {
			const auto span = FolderRail::SidebarItemSpan(it.id);
			if (span == 0) {
				if (usedUnits > 0) {
					usedUnits = 0;
					rowX = pad;
					y += compactH + gap;
				}
				_rects.push_back(QRect(0, y, w, normalH));
				y += normalH;
			} else {
				const auto units = (span == 2) ? 2 : 3;
				const auto itemW = (span == 2) ? thirdW : halfW;
				if (usedUnits + units > 6) {
					usedUnits = 0;
					rowX = pad;
					y += compactH + gap;
				}
				if (usedUnits == 0 && y > 0) {
					y += style::ConvertScale(4);
				}
				_rects.push_back(QRect(rowX, y, itemW, compactH));
				rowX += itemW + gap;
				usedUnits += units;
				if (usedUnits >= 6) {
					usedUnits = 0;
					rowX = pad;
					y += compactH + gap;
				}
			}
		}
		if (usedUnits > 0) {
			y += compactH + gap;
		}
		if (_editing) {
			_addRect = QRect(pad, y + style::ConvertScale(8), w - pad * 2, style::ConvertScale(42));
			return _addRect.bottom() + style::ConvertScale(10);
		} else {
			_addRect = QRect();
			return y + style::ConvertScale(4);
		}
	}

	void relayout() {
		const auto w = std::max(style::ConvertScale(120), width() > 0 ? width() : st::mainMenuWidth);
		const auto h = computeLayout(w);
		resize(w, h);
	}

	not_null<Window::SessionController*> _controller;
	std::vector<QRect> _rects;
	QRect _addRect;
	std::vector<BarItemConfig> _snapshotItems;
	QHash<QString, int> _snapshotSpans;
	bool _editing = false;
	bool _dragging = false;
	bool _resizing = false;
	bool _hoverAdd = false;
	bool _hoverEditBtn = false;
	bool _hoverDelBtn = false;
	int _resizePreviewSpan = 0;
	int _hovered = -1;
	int _pressed = -1;
	int _dragIndex = -1;
	int _dropIndex = -1;
	int _resizeIndex = -1;
	QPoint _pressPos;
	QPoint _dragPos;
};

} // namespace

object_ptr<Ui::RpWidget> Create(
		not_null<QWidget*> parent,
		not_null<Window::SessionController*> controller) {
	return object_ptr<DrawerGridWidget>(parent.get(), controller);
}

void BeginEdit(not_null<Ui::RpWidget*> grid) {
	if (auto *w = dynamic_cast<DrawerGridWidget*>(grid.get())) {
		w->beginEdit();
	}
}

void CommitEdit(not_null<Ui::RpWidget*> grid) {
	if (auto *w = dynamic_cast<DrawerGridWidget*>(grid.get())) {
		w->commitEdit();
	}
}

void CancelEdit(not_null<Ui::RpWidget*> grid) {
	if (auto *w = dynamic_cast<DrawerGridWidget*>(grid.get())) {
		w->cancelEdit();
	}
}

void SetEditMode(not_null<Ui::RpWidget*> grid, bool editing) {
	if (auto *w = dynamic_cast<DrawerGridWidget*>(grid.get())) {
		w->setEditMode(editing);
	}
}

bool IsEditMode(not_null<Ui::RpWidget*> grid) {
	if (auto *w = dynamic_cast<DrawerGridWidget*>(grid.get())) {
		return w->isEditMode();
	}
	return false;
}

void ReloadTileFontSize() {
	ReadTileFontSize(true);
	gLiveDrawerGrids.erase(
		std::remove_if(
			gLiveDrawerGrids.begin(),
			gLiveDrawerGrids.end(),
			[](const QPointer<DrawerGridWidget> &p) { return !p; }),
		gLiveDrawerGrids.end());
	for (const auto &p : gLiveDrawerGrids) {
		if (p) {
			p->refreshFontSize();
		}
	}
}

} // namespace MakuGram::DrawerGrid
