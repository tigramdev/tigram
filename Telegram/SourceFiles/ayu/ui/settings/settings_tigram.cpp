#include "ayu/ui/settings/settings_tigram.h"

#include "lang_auto.h"
#include "ayu/ayu_settings.h"
#include "ayu/ui/settings/ayu_builder.h"
#include "ayu/ui/settings/settings_main.h"
#include "core/file_utilities.h"
#include "core/version.h"
#include "mainwindow.h"
#include "makugram/makugram_chat_grid.h"
#include "makugram/makugram_folder_rail.h"
#include "makugram/makugram_icon_pack.h"
#include "makugram/makugram_lang.h"
#include "ui/boxes/single_choice_box.h"
#include "makugram/makugram_settings.h"
#include "makugram/settings_makugram.h"
#include "plugins/plugins_ui.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "ui/boxes/confirm_box.h"
#include "ui/layers/generic_box.h"
#include "ui/painter.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/continuous_sliders.h"
#include "ui/widgets/fields/input_field.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "ui/wrap/slide_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/wrap/vertical_layout_reorder.h"
#include "window/window_session_controller.h"

#include "styles/style_ayu_icons.h"
#include "styles/style_boxes.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "styles/style_wallet.h"

#include <QtCore/QDateTime>
#include <QtCore/QSettings>
#include <QtCore/QUrl>
#include <QtGui/QCursor>
#include <QtGui/QDesktopServices>
#include <QtGui/QMouseEvent>

namespace MakuGram::DrawerGrid {
void ReloadTileFontSize();
} // namespace MakuGram::DrawerGrid

namespace Settings {

using namespace Builder;
using namespace AyuBuilder;
namespace Tr = MakuGram::Tr;

namespace {

void AddMakuToggle(
		SectionBuilder &builder,
		const QString &id,
		rpl::producer<QString> title,
		Fn<bool()> getter,
		Fn<void(bool)> setter,
		const style::icon *icon = nullptr) {
	auto args = SectionBuilder::ButtonArgs{
		.id = id,
		.title = std::move(title),
		.st = icon ? &st::settingsButton : &st::settingsButtonNoIcon,
		.toggled = rpl::single(getter()),
	};
	if (icon) {
		args.icon = { icon };
	}
	if (const auto btn = builder.addButton(std::move(args))) {
		btn->toggledValue(
		) | rpl::filter([=](bool v) {
			return v != getter();
		}) | rpl::on_next([=](bool v) {
			setter(v);
		}, btn->lifetime());
	}
}

void ShowBarItemEditBox(
		not_null<Window::SessionController*> controller,
		bool isTopBar,
		int editIndex) {
	const auto isNew = (editIndex < 0);
	auto items = isTopBar
		? MakuGram::Settings::instance().topBarItems()
		: MakuGram::Settings::instance().sidebarItems();
	MakuGram::BarItemConfig current;
	if (!isNew && editIndex < int(items.size())) {
		current = items[editIndex];
	} else {
		current.id = u"custom_%1"_q.arg(QDateTime::currentMSecsSinceEpoch());
		current.type = u"custom"_q;
		current.enabled = true;
	}
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(Tr::Value(
			isNew
				? QString::fromUtf8("Добавить свой пункт")
				: QString::fromUtf8("Настроить пункт"),
			isNew ? u"Add custom item"_q : u"Edit item"_q));
		const auto container = box->verticalLayout();

		const auto labelField = container->add(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				Tr::Value(QString::fromUtf8("Название"), u"Label"_q),
				current.label),
			st::boxRowPadding);
		const auto iconField = container->add(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				Tr::Value(
					QString::fromUtf8("Иконка (выберите ниже, эмодзи или путь к png/ico)"),
					u"Icon (pick below, emoji, or png/ico path)"_q),
				current.icon),
			st::boxRowPadding);

		Ui::AddSkip(container);
		container->add(
			object_ptr<Ui::FlatLabel>(
				container,
				Tr::Value(QString::fromUtf8("Значки папок:"), u"Folder icons:"_q),
				st::boxDividerLabel),
			st::boxRowPadding);
		const auto grid = container->add(
			object_ptr<Ui::RpWidget>(container),
			st::boxRowPadding);
		const auto keys = MakuGram::IconPack::FolderIconKeys();
		constexpr auto kCols = 8;
		const auto cell = 34;
		const auto rows = (int(keys.size()) + kCols - 1) / kCols;
		grid->resize(kCols * cell, rows * cell);
		const auto buttons = std::make_shared<std::vector<Ui::RippleButton*>>();
		for (int idx = 0; idx < int(keys.size()); ++idx) {
			const auto key = keys[idx];
			const auto fullKey = u"filter:"_q + key;
			auto *b = Ui::CreateChild<Ui::RippleButton>(grid, st::defaultRippleAnimation);
			b->resize(cell - 4, cell - 4);
			b->move((idx % kCols) * cell + 2, (idx / kCols) * cell + 2);
			b->setCursor(style::cur_pointer);
			b->setToolTip(key);
			b->paintRequest() | rpl::on_next([=] {
				auto p = QPainter(b);
				auto hq = PainterHighQualityEnabler(p);
				const auto selected = (iconField->getLastText().trimmed().compare(fullKey, Qt::CaseInsensitive) == 0);
				if (selected || b->isOver() || b->isDown()) {
					p.setPen(Qt::NoPen);
					auto bg = selected ? st::activeButtonBg->c : st::windowBgOver->c;
					if (selected) bg.setAlphaF(0.22);
					p.setBrush(bg);
					p.drawRoundedRect(b->rect(), 8, 8);
				}
				b->paintRipple(p, 0, 0);
				MakuGram::IconPack::PaintIcon(
					p,
					b->rect().adjusted(7, 7, -7, -7),
					u"custom"_q,
					fullKey,
					st::windowSubTextFg->c,
					st::windowActiveTextFg->c,
					selected);
			}, b->lifetime());
			b->setClickedCallback([=] {
				iconField->setText(fullKey);
				for (auto *other : *buttons) {
					other->update();
				}
			});
			buttons->push_back(b);
		}
		iconField->changes() | rpl::on_next([=] {
			for (auto *other : *buttons) {
				other->update();
			}
		}, grid->lifetime());
		Ui::AddSkip(container);
		const auto targetField = container->add(
			object_ptr<Ui::InputField>(
				container,
				st::defaultInputField,
				Tr::Value(
					current.type == u"open_chat"_q
						? QString::fromUtf8("@username или ID чата")
						: QString::fromUtf8("Путь, URL, tg:// или @username"),
					current.type == u"open_chat"_q
						? u"@username or chat ID"_q
						: u"Path, URL, tg:// or @username"_q),
				current.target),
			st::boxRowPadding);

		box->addButton(tr::lng_settings_save(), [=] {
			auto list = isTopBar
				? MakuGram::Settings::instance().topBarItems()
				: MakuGram::Settings::instance().sidebarItems();
			MakuGram::BarItemConfig updated = current;
			updated.label = labelField->getLastText().trimmed();
			updated.icon = iconField->getLastText().trimmed();
			updated.target = targetField->getLastText().trimmed();
			if (updated.label.isEmpty()) {
				updated.label = updated.target.isEmpty()
					? QString::fromUtf8("Кнопка")
					: updated.target;
			}
			if (isNew) {
				list.push_back(updated);
			} else if (editIndex < int(list.size())) {
				list[editIndex] = updated;
			}
			if (isTopBar) {
				MakuGram::Settings::instance().setTopBarItems(list);
			} else {
				MakuGram::Settings::instance().setSidebarItems(list);
			}
			box->closeBox();
		});
		if (!isNew && current.type == u"custom"_q) {
			box->addLeftButton(
				Tr::Value(QString::fromUtf8("Удалить"), u"Delete"_q),
				[=] {
					auto list = isTopBar
						? MakuGram::Settings::instance().topBarItems()
						: MakuGram::Settings::instance().sidebarItems();
					if (editIndex >= 0 && editIndex < int(list.size())) {
						list.erase(list.begin() + editIndex);
					}
					if (isTopBar) {
						MakuGram::Settings::instance().setTopBarItems(list);
					} else {
						MakuGram::Settings::instance().setSidebarItems(list);
					}
					box->closeBox();
				});
		}
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void BuildBarEditorList(
		SectionBuilder &builder,
		bool isTopBar) {
	builder.add([=](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto wrap = object_ptr<Ui::VerticalLayout>(ctx.container);
		const auto raw = wrap.data();
		const auto controller = ctx.controller;

		const auto reorder = raw->lifetime().make_state<
			std::unique_ptr<Ui::VerticalLayoutReorder>>();
		const auto skipNextRebuild = std::make_shared<bool>(false);
		const auto rebuild = std::make_shared<Fn<void()>>();
		*rebuild = [=] {
			if (*skipNextRebuild) {
				*skipNextRebuild = false;
				return;
			}
			// Preserve scroll position so toggling/reordering never jumps to top.
			Ui::ScrollArea *scroll = nullptr;
			int savedScroll = 0;
			for (QWidget *p = raw->parentWidget(); p; p = p->parentWidget()) {
				if (auto *sa = dynamic_cast<Ui::ScrollArea*>(p)) {
					scroll = sa;
					savedScroll = sa->scrollTop();
					break;
				}
			}
			if (*reorder) {
				(*reorder)->cancel();
				reorder->reset();
			}
			raw->clear();
			const auto items = isTopBar
				? MakuGram::Settings::instance().topBarItems()
				: MakuGram::Settings::instance().sidebarItems();

			for (int i = 0; i < int(items.size()); ++i) {
				const auto item = items[i];
				auto title = item.label;
				if (!item.icon.isEmpty() && item.icon.size() <= 4) {
					title = item.icon + u"  "_q + title;
				}
				const auto row = raw->add(
					object_ptr<Ui::SettingsButton>(
						raw,
						rpl::single(title),
						st::settingsButton));
				if (const auto *fi = MakuGram::IconPack::LookupFolderIconByName(item.icon)) {
					const auto iconWrap = Ui::CreateChild<Ui::RpWidget>(row);
					iconWrap->setAttribute(Qt::WA_TransparentForMouseEvents, true);
					iconWrap->resize(st::settingsButton.iconLeft + st::menuIconReorder.width(), row->height());
					iconWrap->paintRequest() | rpl::on_next([=] {
						auto p = QPainter(iconWrap);
						fi->paintInCenter(p, QRect(st::settingsButton.iconLeft, 0, 24, iconWrap->height()), st::menuIconFg->c);
					}, iconWrap->lifetime());
				} else {
					const auto iconWrap = Ui::CreateChild<Ui::RpWidget>(row);
					iconWrap->setAttribute(Qt::WA_TransparentForMouseEvents, true);
					iconWrap->resize(st::settingsButton.iconLeft + st::menuIconReorder.width() + 4, row->height());
					iconWrap->paintRequest() | rpl::on_next([=] {
						auto p = QPainter(iconWrap);
						st::menuIconReorder.paintInCenter(
							p,
							QRect(st::settingsButton.iconLeft, 0, st::menuIconReorder.width(), iconWrap->height()));
					}, iconWrap->lifetime());
				}
				row->toggleOn(rpl::single(item.enabled));
				row->toggledValue(
				) | rpl::filter([=](bool v) {
					return v != item.enabled;
				}) | rpl::on_next([=](bool v) {
					auto list = isTopBar
						? MakuGram::Settings::instance().topBarItems()
						: MakuGram::Settings::instance().sidebarItems();
					if (i < int(list.size())) {
						list[i].enabled = v;
						*skipNextRebuild = true;
						if (isTopBar) {
							MakuGram::Settings::instance().setTopBarItems(list);
						} else {
							const auto type = list[i].type;
							auto &ayu = AyuSettings::getInstance();
							if (type == u"my_profile"_q) ayu.setShowMyProfileInDrawer(v);
							else if (type == u"new_group"_q) ayu.setShowNewGroupInDrawer(v);
							else if (type == u"new_channel"_q) ayu.setShowNewChannelInDrawer(v);
							else if (type == u"contacts"_q) ayu.setShowContactsInDrawer(v);
							else if (type == u"calls"_q) ayu.setShowCallsInDrawer(v);
							else if (type == u"saved_messages"_q) ayu.setShowSavedMessagesInDrawer(v);
							else if (type == u"lread"_q) ayu.setShowLReadToggleInDrawer(v);
							else if (type == u"sread"_q) ayu.setShowSReadToggleInDrawer(v);
							else if (type == u"wallet"_q) ayu.setShowMoneyInDrawer(v);
							else if (type == u"news"_q) ayu.setShowNewsInDrawer(v);
							else if (type == u"night_mode"_q) ayu.setShowNightModeToggleInDrawer(v);
							else if (type == u"ghost_mode"_q) ayu.setShowGhostToggleInDrawer(v);
							else if (type == u"streamer_mode"_q) ayu.setShowStreamerToggleInDrawer(v);
							MakuGram::Settings::instance().setSidebarItems(list);
						}
					}
				}, row->lifetime());

				row->setAcceptBoth(true);
				row->addClickHandler([=](Qt::MouseButton btn) {
					if (btn != Qt::RightButton) {
						return;
					}
					const auto menuPtr = raw->lifetime().make_state<base::unique_qptr<Ui::PopupMenu>>();
					*menuPtr = base::make_unique_q<Ui::PopupMenu>(raw, st::popupMenuWithIcons);
					const auto menu = menuPtr->get();
					if (i > 0) {
						menu->addAction(
							Tr::Get(QString::fromUtf8("Выше ↑"), u"Move up ↑"_q),
							[=] {
								crl::on_main(controller, [=] {
									auto list = isTopBar
										? MakuGram::Settings::instance().topBarItems()
										: MakuGram::Settings::instance().sidebarItems();
									if (i > 0 && i < int(list.size())) {
										std::swap(list[i], list[i - 1]);
										if (isTopBar) MakuGram::Settings::instance().setTopBarItems(list);
										else MakuGram::Settings::instance().setSidebarItems(list);
									}
								});
							},
							&st::menuIconPin);
					}
					if (i + 1 < int(items.size())) {
						menu->addAction(
							Tr::Get(QString::fromUtf8("Ниже ↓"), u"Move down ↓"_q),
							[=] {
								crl::on_main(controller, [=] {
									auto list = isTopBar
										? MakuGram::Settings::instance().topBarItems()
										: MakuGram::Settings::instance().sidebarItems();
									if (i + 1 < int(list.size())) {
										std::swap(list[i], list[i + 1]);
										if (isTopBar) MakuGram::Settings::instance().setTopBarItems(list);
										else MakuGram::Settings::instance().setSidebarItems(list);
									}
								});
							},
							&st::menuIconUnpin);
					}
					menu->addAction(
						Tr::Get(QString::fromUtf8("Настроить..."), u"Configure..."_q),
						[=] { ShowBarItemEditBox(controller, isTopBar, i); },
						&st::menuIconEdit);
					menu->popup(QCursor::pos());
				});
			}
			if (items.size() > 1) {
				*reorder = std::make_unique<Ui::VerticalLayoutReorder>(raw);
				(*reorder)->updates(
				) | rpl::on_next([=](Ui::VerticalLayoutReorder::Single data) {
					if (data.state != Ui::VerticalLayoutReorder::State::Cancelled
						&& data.oldPosition != data.newPosition) {
						auto list = isTopBar
							? MakuGram::Settings::instance().topBarItems()
							: MakuGram::Settings::instance().sidebarItems();
						if (data.oldPosition >= 0 && data.oldPosition < int(list.size())
							&& data.newPosition >= 0 && data.newPosition < int(list.size())) {
							const auto moved = list[data.oldPosition];
							list.erase(list.begin() + data.oldPosition);
							list.insert(list.begin() + data.newPosition, moved);
							if (isTopBar) MakuGram::Settings::instance().setTopBarItems(list);
							else MakuGram::Settings::instance().setSidebarItems(list);
						}
					}
				}, raw->lifetime());
				(*reorder)->start();
			}
			Ui::AddSkip(raw);
			if (scroll) {
				const auto topToRestore = savedScroll;
				crl::on_main(raw, [=] {
					scroll->scrollToY(topToRestore);
				});
			}
		};

		(*rebuild)();
		auto changes = isTopBar
			? MakuGram::Settings::instance().topBarConfigChanges()
			: MakuGram::Settings::instance().sidebarConfigChanges();
		std::move(changes) | rpl::on_next([=] {
			(*rebuild)();
			raw->resizeToWidth(raw->width());
		}, raw->lifetime());

		return { .widget = std::move(wrap) };
	});

	builder.addButton({
		.id = isTopBar ? u"tigram/topBarAddCustom"_q : u"tigram/sidebarAddCustom"_q,
		.title = Tr::Value(
			QString::fromUtf8("+ Добавить свой пункт (иконка и путь)"),
			u"+ Add custom item (icon & path)"_q),
		.icon = { &st::menuIconAddToFolder },
		.onClick = [=] {
			ShowBarItemEditBox(builder.controller(), isTopBar, -1);
		},
	});
	builder.addButton({
		.id = isTopBar ? u"tigram/topBarReset"_q : u"tigram/sidebarReset"_q,
		.title = Tr::Value(
			QString::fromUtf8("Сбросить панель по умолчанию"),
			u"Reset bar to defaults"_q),
		.icon = { &st::menuIconRestore },
		.onClick = [=] {
			if (isTopBar) {
				MakuGram::Settings::instance().resetTopBarItems();
			} else {
				MakuGram::Settings::instance().resetSidebarItems();
			}
			Ui::Toast::Show(Tr::Get(
				QString::fromUtf8("Панель сброшена"),
				u"Bar reset to defaults"_q));
		},
	});
}

// 1. Chat list & Smart Tiles
const auto kChatListMeta = BuildHelper({
	.id = TiGramChatList::Id(),
	.parentId = AyuMain::Id(),
	.title = QString::fromUtf8("Список чатов и плитки"),
	.icon = &st::menuIconChatBubble,
}, [](SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Вид списка чатов"), u"Chat list layout"_q));

	auto viewModeText = [] {
		if (MakuGram::ChatGrid::IsEnabled()) {
			return Tr::Get(QString::fromUtf8("Плитки"), u"Tiles"_q);
		}
		if (MakuGram::Settings::instance().compactChatList()) {
			return Tr::Get(QString::fromUtf8("Компактный"), u"Compact"_q);
		}
		return Tr::Get(QString::fromUtf8("Стандартный"), u"Standard"_q);
	};
	auto viewModeIdx = [] {
		if (MakuGram::ChatGrid::IsEnabled()) return 2;
		if (MakuGram::Settings::instance().compactChatList()) return 1;
		return 0;
	};
	auto modeChanged = rpl::merge(
		MakuGram::Settings::instance().compactChatListChanges() | rpl::to_empty,
		MakuGram::ChatGrid::Changes());

	builder.addButton({
		.id = u"tigram/chatViewMode"_q,
		.title = Tr::Value(QString::fromUtf8("Режим отображения"), u"Display mode"_q),
		.icon = { &st::menuIconChatBubble },
		.label = rpl::single(viewModeText()) | rpl::then(
			std::move(modeChanged) | rpl::map([=](rpl::empty_value) { return viewModeText(); })),
		.onClick = [=] {
			const auto controller = builder.controller();
			const std::vector<QString> opts = {
				Tr::Get(QString::fromUtf8("Стандартный"), u"Standard"_q),
				Tr::Get(QString::fromUtf8("Компактный"), u"Compact"_q),
				Tr::Get(QString::fromUtf8("Плитки"), u"Tiles"_q),
			};
			controller->show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = Tr::Value(QString::fromUtf8("Режим отображения"), u"Display mode"_q),
					.options = opts,
					.initialSelection = viewModeIdx(),
					.callback = [=](int idx) {
						if (idx == 0) {
							MakuGram::ChatGrid::SetEnabled(false, &controller->session());
							MakuGram::Settings::instance().setCompactChatList(false);
						} else if (idx == 1) {
							MakuGram::ChatGrid::SetEnabled(false, &controller->session());
							MakuGram::Settings::instance().setCompactChatList(true);
						} else if (idx == 2) {
							MakuGram::Settings::instance().setCompactChatList(false);
							MakuGram::ChatGrid::SetEnabled(true, &controller->session());
						}
					},
				});
			}));
		},
	});
	// Compact-only options
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
			ctx.container,
			object_ptr<Ui::VerticalLayout>(ctx.container));
		const auto inner = wrap->entity();
		const auto ctrl = ctx.controller;
		const auto slider = Ui::CreateChild<Ui::MediaSlider>(inner, st::settingsScale);
		const auto syncSlider = [=](int value) {
			slider->setPseudoDiscrete(
				45,
				[](int i) { return 28 + i; },
				std::clamp(value, 28, 72),
				[](int val) {
					MakuGram::Settings::instance().setCompactChatListHeight(val);
				});
		};
		const auto heightBtn = AddButtonWithLabel(
			inner,
			Tr::Value(QString::fromUtf8("Высота строки"), u"Row height"_q),
			rpl::single(MakuGram::Settings::instance().compactChatListHeight())
				| rpl::then(MakuGram::Settings::instance().compactChatListHeightChanges())
				| rpl::map([](int h) { return u"%1 px"_q.arg(h); }),
			st::settingsButtonNoIcon);
		heightBtn->setClickedCallback([=] {
			ctrl->show(Box([=](not_null<Ui::GenericBox*> box) {
				box->setTitle(Tr::Value(
					QString::fromUtf8("Высота строки (28–72 px)"),
					u"Row height (28–72 px)"_q));
				const auto field = box->verticalLayout()->add(
					object_ptr<Ui::InputField>(
						box->verticalLayout(),
						st::defaultInputField,
						Tr::Value(QString::fromUtf8("Пиксели (28–72)"), u"Pixels (28–72)"_q),
						QString::number(MakuGram::Settings::instance().compactChatListHeight())),
					st::boxRowPadding);
				box->addButton(tr::lng_settings_save(), [=] {
					bool ok = false;
					const auto val = field->getLastText().trimmed().toInt(&ok);
					if (!ok || val < 28 || val > 72) {
						Ui::Toast::Show(Tr::Get(
							QString::fromUtf8("Введите число от 28 до 72"),
							u"Enter a number between 28 and 72"_q));
						return;
					}
					MakuGram::Settings::instance().setCompactChatListHeight(val);
					syncSlider(val);
					box->closeBox();
				});
				box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
			}));
		});
		inner->add(
			object_ptr<Ui::MediaSlider>::fromRaw(slider),
			st::settingsScalePadding);
		syncSlider(MakuGram::Settings::instance().compactChatListHeight());

		auto isCompact = rpl::merge(
			rpl::single(rpl::empty),
			MakuGram::Settings::instance().compactChatListChanges() | rpl::to_empty,
			MakuGram::ChatGrid::Changes()
		) | rpl::map([] {
			return MakuGram::Settings::instance().compactChatList()
				&& !MakuGram::ChatGrid::IsEnabled();
		});
		wrap->toggleOn(std::move(isCompact));
		wrap->finishAnimating();
		return { .widget = std::move(wrap) };
	});

	// Tiles-only options
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto wrap = object_ptr<Ui::SlideWrap<Ui::VerticalLayout>>(
			ctx.container,
			object_ptr<Ui::VerticalLayout>(ctx.container));
		const auto inner = wrap->entity();
		const auto controller = ctx.controller;

		Ui::AddSkip(inner);
		Ui::AddDivider(inner);
		Ui::AddSkip(inner);
		Ui::AddSubsectionTitle(inner, Tr::Value(QString::fromUtf8("Настройки умных плиток"), u"Smart Tiles Settings"_q));

		auto capModeName = [](int m) {
			if (m == 1) return Tr::Get(QString::fromUtf8("Только у выбранных"), u"Selected only"_q);
			if (m == 2) return Tr::Get(QString::fromUtf8("У всех"), u"All tiles"_q);
			return Tr::Get(QString::fromUtf8("Нет"), u"None"_q);
		};
		const auto capBtn = inner->add(
			object_ptr<Ui::SettingsButton>(
				inner,
				Tr::Value(QString::fromUtf8("Подписи на плитках"), u"Tile captions"_q),
				st::settingsButtonNoIcon));
		capBtn->setClickedCallback([=] {
			const std::vector<QString> opts = {
				Tr::Get(QString::fromUtf8("Нет"), u"None"_q),
				Tr::Get(QString::fromUtf8("Только у выбранных (ПКМ на плитке)"), u"Selected only (right-click tile)"_q),
				Tr::Get(QString::fromUtf8("У всех плиток"), u"All tiles"_q),
			};
			controller->show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = Tr::Value(QString::fromUtf8("Подписи на плитках"), u"Tile captions"_q),
					.options = opts,
					.initialSelection = MakuGram::ChatGrid::CaptionMode(),
					.callback = [=](int idx) {
						MakuGram::ChatGrid::SetCaptionMode(idx);
					},
				});
			}));
		});
		(void)capModeName;

		const auto addInnerToggle = [&](rpl::producer<QString> title, Fn<bool()> getter, Fn<void(bool)> setter) {
			const auto b = inner->add(object_ptr<Ui::SettingsButton>(inner, std::move(title), st::settingsButtonNoIcon));
			b->toggleOn(rpl::single(getter()));
			b->toggledValue() | rpl::filter([=](bool v) { return v != getter(); }) | rpl::on_next([=](bool v) { setter(v); }, b->lifetime());
		};
		addInnerToggle(
			Tr::Value(QString::fromUtf8("Разделитель избранных плиток"), u"Favorites divider"_q),
			[] { return MakuGram::ChatGrid::ShowDivider(); },
			[](bool v) { MakuGram::ChatGrid::SetShowDivider(v); });
		addInnerToggle(
			Tr::Value(QString::fromUtf8("Индикатор печати на плитках"), u"Typing indicator on tiles"_q),
			[] { return MakuGram::ChatGrid::ShowTypingInMiniatures(); },
			[](bool v) { MakuGram::ChatGrid::SetShowTypingInMiniatures(v); });

		const auto favBtn = inner->add(object_ptr<Ui::SettingsButton>(
			inner,
			Tr::Value(QString::fromUtf8("Настроить избранные плитки..."), u"Manage favorite tiles..."_q),
			st::settingsButtonNoIcon));
		favBtn->setClickedCallback([=] {
			MakuGram::ChatGrid::ShowChatGridConfigBox(controller);
		});

		Ui::AddDividerText(inner, Tr::Value(
			QString::fromUtf8("Квадратные плитки 2×2 показывают аватар на всю плитку и масштабируются динамически. Потяните за нижний правый угол плитки для изменения размера."),
			u"Square 2×2 tiles fill the tile with a dynamically scaled avatar. Drag the bottom-right corner to resize."_q));

		auto isTiles = rpl::merge(
			rpl::single(rpl::empty),
			MakuGram::ChatGrid::Changes()
		) | rpl::map([] {
			return MakuGram::ChatGrid::IsEnabled();
		});
		wrap->toggleOn(std::move(isTiles));
		wrap->finishAnimating();
		return { .widget = std::move(wrap) };
	});

	builder.addSkip();
	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Истории и новости"), u"Stories & News"_q));
	AddMakuToggle(
		builder,
		u"tigram/disableStories"_q,
		Tr::Value(QString::fromUtf8("Скрыть истории"), u"Hide stories"_q),
		[] { return MakuGram::Settings::instance().disableStories() || AyuSettings::getInstance().disableStories(); },
		[](bool v) {
			MakuGram::Settings::instance().setDisableStories(v);
			AyuSettings::getInstance().setDisableStories(v);
		});
	AddMakuToggle(
		builder,
		u"tigram/disableNewsFeed"_q,
		Tr::Value(QString::fromUtf8("Отключить ленту новостей"), u"Disable news feed"_q),
		[] { return MakuGram::Settings::instance().disableNewsFeed(); },
		[](bool v) { MakuGram::Settings::instance().setDisableNewsFeed(v); });
	AddMakuToggle(
		builder,
		u"tigram/autoNewsNoPremium"_q,
		Tr::Value(QString::fromUtf8("Авто-новости без Premium (из каналов)"), u"Auto news without Premium (from channels)"_q),
		[] { return MakuGram::Settings::instance().autoNewsWithoutPremium(); },
		[](bool v) { MakuGram::Settings::instance().setAutoNewsWithoutPremium(v); });
	builder.addSkip();
});

void ShowAddTopBarItemBox(not_null<Window::SessionController*> controller) {
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(Tr::Value(
			QString::fromUtf8("Добавить элемент на верхнюю панель"),
			u"Add top bar item"_q));
		const auto container = box->verticalLayout();
		const auto items = MakuGram::Settings::instance().topBarItems();
		int hiddenCount = 0;
		for (int i = 0; i < int(items.size()); ++i) {
			if (items[i].enabled) {
				continue;
			}
			++hiddenCount;
			const auto it = items[i];
			const auto btn = container->add(
				object_ptr<Ui::SettingsButton>(
					container,
					rpl::single(it.label),
					st::settingsButton));
			const auto iconWrap = Ui::CreateChild<Ui::RpWidget>(btn);
			iconWrap->setAttribute(Qt::WA_TransparentForMouseEvents, true);
			iconWrap->resize(st::settingsButton.iconLeft + 24, btn->height());
			iconWrap->paintRequest() | rpl::on_next([=] {
				auto p = QPainter(iconWrap);
				MakuGram::IconPack::PaintIcon(
					p,
					QRect(st::settingsButton.iconLeft, (iconWrap->height() - 18) / 2, 18, 18),
					it.type,
					it.icon,
					st::menuIconFg->c,
					st::windowActiveTextFg->c,
					false);
			}, iconWrap->lifetime());
			btn->setClickedCallback([=] {
				auto list = MakuGram::Settings::instance().topBarItems();
				if (i >= 0 && i < int(list.size())) {
					list[i].enabled = true;
					MakuGram::Settings::instance().setTopBarItems(list);
				}
				box->closeBox();
			});
		}
		if (hiddenCount > 0) {
			Ui::AddSkip(container);
			Ui::AddDivider(container);
			Ui::AddSkip(container);
		}
		const auto customBtn = container->add(
			object_ptr<Ui::SettingsButton>(
				container,
				Tr::Value(
					QString::fromUtf8("+ Свой пункт (иконка и путь / чат / ссылка)"),
					u"+ Custom item (icon & path / chat / link)"_q),
				st::settingsButtonNoIcon));
		customBtn->setClickedCallback([=] {
			box->closeBox();
			ShowBarItemEditBox(controller, true, -1);
		});
		box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
	}));
}

void BuildTopBarActiveItemsList(SectionBuilder &builder) {
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto wrap = object_ptr<Ui::VerticalLayout>(ctx.container);
		const auto raw = wrap.data();
		const auto controller = ctx.controller;
		const auto reorder = raw->lifetime().make_state<
			std::unique_ptr<Ui::VerticalLayoutReorder>>();
		const auto rebuild = std::make_shared<Fn<void()>>();
		*rebuild = [=] {
			if (*reorder) {
				(*reorder)->cancel();
				reorder->reset();
			}
			raw->clear();
			const auto suppressClick = std::make_shared<bool>(false);
			const auto items = MakuGram::Settings::instance().topBarItems();
			std::vector<int> activeFullIndices;
			for (int i = 0; i < int(items.size()); ++i) {
				if (!items[i].enabled) {
					continue;
				}
				activeFullIndices.push_back(i);
				const auto item = items[i];
				const auto isCustom = (item.type == u"custom"_q);
				const auto row = raw->add(
					object_ptr<Ui::SettingsButton>(
						raw,
						rpl::single(item.label),
						st::settingsButton));
				const auto iconWrap = Ui::CreateChild<Ui::RpWidget>(row);
				iconWrap->setAttribute(Qt::WA_TransparentForMouseEvents, true);
				iconWrap->resize(st::settingsButton.iconLeft + 24, row->height());
				iconWrap->paintRequest() | rpl::on_next([=] {
					auto p = QPainter(iconWrap);
					MakuGram::IconPack::PaintIcon(
						p,
						QRect(st::settingsButton.iconLeft, (iconWrap->height() - 18) / 2, 18, 18),
						item.type,
						item.icon,
						st::menuIconFg->c,
						st::windowActiveTextFg->c,
						false);
				}, iconWrap->lifetime());

				row->setClickedCallback([=] {
					if (*suppressClick) {
						return;
					}
					ShowBarItemEditBox(controller, true, i);
				});

				// Right-side Edit & Remove icon buttons (transparent, no switches).
				const auto removeBtn = Ui::CreateChild<Ui::RippleButton>(row, st::defaultRippleAnimation);
				removeBtn->resize(style::ConvertScale(32), style::ConvertScale(32));
				removeBtn->setCursor(style::cur_pointer);
				removeBtn->setToolTip(Tr::Get(QString::fromUtf8("Убрать с панели"), u"Remove from bar"_q));
				removeBtn->paintRequest() | rpl::on_next([=] {
					auto p = QPainter(removeBtn);
					st::menuIconDelete.paintInCenter(p, removeBtn->rect(), st::attentionButtonFg->c);
				}, removeBtn->lifetime());
				removeBtn->setClickedCallback([=] {
					crl::on_main(controller, [=] {
						auto list = MakuGram::Settings::instance().topBarItems();
						if (i >= 0 && i < int(list.size())) {
							if (isCustom) {
								list.erase(list.begin() + i);
							} else {
								list[i].enabled = false;
							}
							MakuGram::Settings::instance().setTopBarItems(list);
						}
					});
				});

				const auto editBtn = Ui::CreateChild<Ui::RippleButton>(row, st::defaultRippleAnimation);
				editBtn->resize(style::ConvertScale(32), style::ConvertScale(32));
				editBtn->setCursor(style::cur_pointer);
				editBtn->setToolTip(Tr::Get(QString::fromUtf8("Настроить"), u"Edit"_q));
				editBtn->paintRequest() | rpl::on_next([=] {
					auto p = QPainter(editBtn);
					st::menuIconEdit.paintInCenter(p, editBtn->rect(), st::menuIconFg->c);
				}, editBtn->lifetime());
				editBtn->setClickedCallback([=] {
					ShowBarItemEditBox(controller, true, i);
				});

				row->sizeValue() | rpl::on_next([=](const QSize &sz) {
					const auto y = (sz.height() - removeBtn->height()) / 2;
					removeBtn->moveToRight(style::ConvertScale(10), y, sz.width());
					editBtn->moveToRight(style::ConvertScale(44), y, sz.width());
				}, row->lifetime());
			}
			if (activeFullIndices.size() > 1) {
				*reorder = std::make_unique<Ui::VerticalLayoutReorder>(raw);
				(*reorder)->updates() | rpl::on_next([=](Ui::VerticalLayoutReorder::Single data) {
					if (data.state == Ui::VerticalLayoutReorder::State::Started) {
						*suppressClick = true;
						return;
					}
					crl::on_main(raw, [suppressClick] {
						*suppressClick = false;
					});
					if (data.state != Ui::VerticalLayoutReorder::State::Cancelled
						&& data.oldPosition != data.newPosition
						&& data.oldPosition >= 0 && data.oldPosition < int(activeFullIndices.size())
						&& data.newPosition >= 0 && data.newPosition < int(activeFullIndices.size())) {
						crl::on_main(controller, [=] {
							auto list = MakuGram::Settings::instance().topBarItems();
							const auto fromFull = activeFullIndices[data.oldPosition];
							const auto toFull = activeFullIndices[data.newPosition];
							if (fromFull >= 0 && fromFull < int(list.size())
								&& toFull >= 0 && toFull < int(list.size())
								&& fromFull != toFull) {
								const auto moved = list[fromFull];
								list.erase(list.begin() + fromFull);
								list.insert(list.begin() + toFull, moved);
								MakuGram::Settings::instance().setTopBarItems(list);
							}
						});
					}
				}, raw->lifetime());
				(*reorder)->start();
			}
			Ui::AddSkip(raw);
		};
		(*rebuild)();
		MakuGram::Settings::instance().topBarConfigChanges() | rpl::on_next([=] {
			(*rebuild)();
			raw->resizeToWidth(raw->width());
		}, raw->lifetime());
		return { .widget = std::move(wrap) };
	});

	builder.addButton({
		.id = u"tigram/topBarAdd"_q,
		.title = Tr::Value(QString::fromUtf8("+ Добавить элемент"), u"+ Add element"_q),
		.icon = { &st::menuIconAddToFolder },
		.onClick = [=] {
			ShowAddTopBarItemBox(builder.controller());
		},
	});
	builder.addButton({
		.id = u"tigram/topBarReset"_q,
		.title = Tr::Value(QString::fromUtf8("Сбросить панель по умолчанию"), u"Reset bar to defaults"_q),
		.icon = { &st::menuIconRestore },
		.onClick = [=] {
			MakuGram::Settings::instance().resetTopBarItems();
			Ui::Toast::Show(Tr::Get(QString::fromUtf8("Панель сброшена"), u"Bar reset to defaults"_q));
		},
	});
}

class TopBarPhysicalPreview final : public Ui::RpWidget {
public:
	TopBarPhysicalPreview(
			QWidget *parent,
			not_null<Window::SessionController*> controller)
		: Ui::RpWidget(parent)
		, _controller(controller) {
		setMouseTracking(true);
		setMinimumHeight(style::ConvertScale(72));
		resize(width(), style::ConvertScale(72));

		MakuGram::Settings::instance().topBarConfigChanges() | rpl::on_next([=] {
			recomputeSlots();
			update();
		}, lifetime());
		MakuGram::IconPack::PackChanges() | rpl::on_next([=] {
			update();
		}, lifetime());
		recomputeSlots();
	}

protected:
	void resizeEvent(QResizeEvent *e) override {
		Ui::RpWidget::resizeEvent(e);
		recomputeSlots();
	}

	void paintEvent(QPaintEvent *e) override {
		Q_UNUSED(e);
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);

		const auto barRect = innerBarRect();
		const auto rad = style::ConvertScale(12);
		p.setPen(QPen(st::shadowFg->c, 1.0));
		p.setBrush(st::windowBg->c);
		p.drawRoundedRect(barRect.adjusted(0.5, 0.5, -0.5, -0.5), rad, rad);

		// Hamburger anchor on the left (visual reference only).
		const auto menuRect = hamburgerRect(barRect);
		p.setPen(QPen(st::windowSubTextFg->c, style::ConvertScale(2), Qt::SolidLine, Qt::RoundCap));
		const auto mx = menuRect.center().x();
		const auto my = menuRect.center().y();
		const auto hw = style::ConvertScale(7);
		p.drawLine(QPointF(mx - hw, my - style::ConvertScale(5)), QPointF(mx + hw, my - style::ConvertScale(5)));
		p.drawLine(QPointF(mx - hw, my), QPointF(mx + hw, my));
		p.drawLine(QPointF(mx - hw, my + style::ConvertScale(5)), QPointF(mx + hw, my + style::ConvertScale(5)));

		const auto fg = st::windowSubTextFg->c;
		const auto accent = st::windowActiveTextFg->c;

		for (int i = 0; i < int(_slots.size()); ++i) {
			if (_dragging && i == _dragSlotIdx) {
				continue;
			}
			paintChip(p, _slots[i], _slots[i].rect, i == _hoverSlotIdx && !_dragging, false, fg, accent);
		}

		// '+' add chip on the right edge.
		{
			const auto hoverAdd = (_hoverAdd && !_dragging);
			p.setPen(Qt::NoPen);
			auto bg = hoverAdd ? st::windowBgActive->c : st::windowBgOver->c;
			if (!hoverAdd) {
				bg.setAlphaF(0.85);
			}
			p.setBrush(bg);
			const auto r = QRectF(_addRect).adjusted(1, 1, -1, -1);
			p.drawRoundedRect(r, r.height() / 2.0, r.height() / 2.0);
			p.setPen(QPen(hoverAdd ? st::activeButtonFg->c : accent, style::ConvertScale(2), Qt::SolidLine, Qt::RoundCap));
			const auto cx = r.center().x();
			const auto cy = r.center().y();
			const auto d = style::ConvertScale(5);
			p.drawLine(QPointF(cx - d, cy), QPointF(cx + d, cy));
			p.drawLine(QPointF(cx, cy - d), QPointF(cx, cy + d));
		}

		// Insertion line & floating dragged chip.
		if (_dragging && _dragSlotIdx >= 0 && _dragSlotIdx < int(_slots.size())) {
			const auto insertX = insertionLineX(barRect);
			p.setPen(QPen(st::windowBgActive->c, style::ConvertScale(2), Qt::SolidLine, Qt::RoundCap));
			p.drawLine(
				QPointF(insertX, barRect.top() + style::ConvertScale(7)),
				QPointF(insertX, barRect.bottom() - style::ConvertScale(7)));

			const auto &dragSlot = _slots[_dragSlotIdx];
			auto ghostRect = dragSlot.rect;
			ghostRect.moveLeft(std::clamp(
				_dragCursorX - ghostRect.width() / 2,
				barRect.left(),
				barRect.right() - ghostRect.width()));
			paintChip(p, dragSlot, ghostRect, true, true, fg, accent);
		}
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		const auto pos = e->pos();
		if (_pressedSlotIdx >= 0 && (e->buttons() & Qt::LeftButton)) {
			if (!_dragging && std::abs(pos.x() - _pressPos.x()) > style::ConvertScale(6)) {
				_dragging = true;
				_dragSlotIdx = _pressedSlotIdx;
				_dropSlotIdx = _pressedSlotIdx;
				setCursor(style::cur_sizeall);
			}
			if (_dragging) {
				_dragCursorX = pos.x();
				_dropSlotIdx = computeDropIndex(pos.x());
				update();
				return;
			}
		}

		const auto prevHover = _hoverSlotIdx;
		const auto prevAdd = _hoverAdd;
		_hoverSlotIdx = hitTestSlot(pos);
		_hoverAdd = _addRect.contains(pos);
		if (_hoverSlotIdx >= 0) {
			setCursor(style::cur_pointer);
			const auto &s = _slots[_hoverSlotIdx];
			setToolTip(s.label + u"\n"_q + Tr::Get(
				QString::fromUtf8("Перетащите для переноса • ЛКМ — изменить • ПКМ — меню"),
				u"Drag to reorder • Click to edit • Right-click menu"_q));
		} else if (_hoverAdd) {
			setCursor(style::cur_pointer);
			setToolTip(Tr::Get(QString::fromUtf8("Добавить свой пункт"), u"Add custom item"_q));
		} else {
			setCursor(style::cur_default);
			setToolTip(QString());
		}
		if (prevHover != _hoverSlotIdx || prevAdd != _hoverAdd) {
			update();
		}
	}

	void mousePressEvent(QMouseEvent *e) override {
		const auto pos = e->pos();
		if (e->button() == Qt::LeftButton) {
			_pressPos = pos;
			_pressedSlotIdx = hitTestSlot(pos);
			_pressedAdd = _addRect.contains(pos);
			_dragging = false;
			_dragSlotIdx = -1;
			_dropSlotIdx = -1;
			update();
		} else if (e->button() == Qt::RightButton) {
			const auto idx = hitTestSlot(pos);
			if (idx >= 0) {
				showSlotContextMenu(idx);
			}
		}
	}

	void mouseReleaseEvent(QMouseEvent *e) override {
		if (e->button() != Qt::LeftButton) {
			return;
		}
		const auto wasDragging = _dragging;
		const auto dragIdx = _dragSlotIdx;
		const auto dropIdx = _dropSlotIdx;
		const auto clickedSlot = _pressedSlotIdx;
		const auto clickedAdd = _pressedAdd;

		_dragging = false;
		_dragSlotIdx = -1;
		_dropSlotIdx = -1;
		_pressedSlotIdx = -1;
		_pressedAdd = false;
		setCursor(style::cur_default);

		if (wasDragging && dragIdx >= 0 && dropIdx >= 0 && dragIdx != dropIdx
			&& dragIdx < int(_slots.size()) && dropIdx <= int(_slots.size())) {
			auto list = MakuGram::Settings::instance().topBarItems();
			const auto fromFull = _slots[dragIdx].fullIndex;
			int toFull = -1;
			if (dropIdx >= int(_slots.size())) {
				toFull = int(list.size()) - 1;
			} else {
				const auto targetFull = _slots[dropIdx].fullIndex;
				toFull = (fromFull < targetFull) ? (targetFull - 1) : targetFull;
			}
			if (fromFull >= 0 && fromFull < int(list.size())
				&& toFull >= 0 && toFull < int(list.size())
				&& fromFull != toFull) {
				const auto moved = list[fromFull];
				list.erase(list.begin() + fromFull);
				list.insert(list.begin() + toFull, moved);
				MakuGram::Settings::instance().setTopBarItems(list);
			}
		} else if (!wasDragging) {
			if (clickedAdd) {
				ShowAddTopBarItemBox(_controller);
			} else if (clickedSlot >= 0 && clickedSlot < int(_slots.size())) {
				ShowBarItemEditBox(_controller, true, _slots[clickedSlot].fullIndex);
			}
		}
		recomputeSlots();
		update();
	}

	void leaveEventHook(QEvent *e) override {
		Q_UNUSED(e);
		if (!_dragging) {
			_hoverSlotIdx = -1;
			_hoverAdd = false;
			setCursor(style::cur_default);
			update();
		}
	}

private:
	struct Slot {
		int fullIndex = -1;
		QString type;
		QString icon;
		QString label;
		bool flex = false;
		QRect rect;
	};

	QRect innerBarRect() const {
		const auto mx = st::boxRowPadding.left();
		const auto barH = style::ConvertScale(48);
		const auto top = (height() - barH) / 2;
		return QRect(mx, top, std::max(80, width() - mx * 2), barH);
	}

	QRect hamburgerRect(const QRect &barRect) const {
		const auto s = style::ConvertScale(32);
		return QRect(
			barRect.left() + style::ConvertScale(6),
			barRect.top() + (barRect.height() - s) / 2,
			s,
			s);
	}

	void recomputeSlots() {
		_slots.clear();
		const auto items = MakuGram::Settings::instance().topBarItems();
		bool hasSearchFull = false;
		for (int i = 0; i < int(items.size()); ++i) {
			const auto &it = items[i];
			if (!it.enabled) continue;
			if (it.type == u"search_full"_q) hasSearchFull = true;
			_slots.push_back({ i, it.type, it.icon, it.label, it.type == u"search_full"_q, {} });
		}
		if (!hasSearchFull) {
			for (auto &s : _slots) {
				if (s.type == u"archive_search_full"_q) {
					s.flex = true;
					break;
				}
			}
		}

		const auto barRect = innerBarRect();
		const auto h = style::ConvertScale(32);
		const auto gap = style::ConvertScale(4);
		const auto menuR = hamburgerRect(barRect);
		const auto addW = h;
		_addRect = QRect(
			barRect.right() - style::ConvertScale(6) - addW,
			barRect.top() + (barRect.height() - h) / 2,
			addW,
			h);

		const auto startX = menuR.right() + gap + style::ConvertScale(2);
		const auto endX = _addRect.left() - gap - style::ConvertScale(2);
		const auto availW = std::max(0, endX - startX);

		auto fixedTotal = 0;
		auto flexCount = 0;
		for (const auto &s : _slots) {
			if (s.flex) {
				++flexCount;
			} else if (s.type == u"archive_search_full"_q) {
				fixedTotal += style::ConvertScale(78);
			} else if (s.type == u"weather"_q) {
				fixedTotal += style::ConvertScale(62);
			} else {
				fixedTotal += h;
			}
		}
		const auto totalGaps = _slots.size() > 1 ? int(_slots.size() - 1) * gap : 0;
		const auto flexW = flexCount > 0
			? std::max(style::ConvertScale(54), (availW - fixedTotal - totalGaps) / flexCount)
			: 0;

		auto x = startX;
		const auto y = barRect.top() + (barRect.height() - h) / 2;
		for (auto &s : _slots) {
			int w = h;
			if (s.flex) {
				w = flexW;
			} else if (s.type == u"archive_search_full"_q) {
				w = style::ConvertScale(78);
			} else if (s.type == u"weather"_q) {
				w = style::ConvertScale(62);
			}
			s.rect = QRect(x, y, w, h);
			x += w + gap;
		}
	}

	int hitTestSlot(const QPoint &pos) const {
		for (int i = 0; i < int(_slots.size()); ++i) {
			if (_slots[i].rect.contains(pos)) {
				return i;
			}
		}
		return -1;
	}

	int computeDropIndex(int cursorX) const {
		for (int i = 0; i < int(_slots.size()); ++i) {
			if (cursorX < _slots[i].rect.center().x()) {
				return i;
			}
		}
		return int(_slots.size());
	}

	int insertionLineX(const QRect &barRect) const {
		if (_slots.empty()) {
			return barRect.center().x();
		}
		if (_dropSlotIdx <= 0) {
			return _slots.front().rect.left() - style::ConvertScale(2);
		}
		if (_dropSlotIdx >= int(_slots.size())) {
			return _slots.back().rect.right() + style::ConvertScale(2);
		}
		return (_slots[_dropSlotIdx - 1].rect.right() + _slots[_dropSlotIdx].rect.left()) / 2;
	}

	void paintChip(
			QPainter &p,
			const Slot &s,
			const QRect &rect,
			bool hovered,
			bool dragging,
			const QColor &fg,
			const QColor &accent) const {
		const auto isPill = (s.type == u"search_full"_q || s.type == u"archive_search_full"_q || s.type == u"weather"_q);
		const auto r = QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5);
		const auto rad = r.height() / 2.0;

		if (dragging) {
			p.setPen(QPen(st::windowBgActive->c, 1.5));
			auto bg = st::windowBgOver->c;
			bg.setAlphaF(0.95);
			p.setBrush(bg);
			p.drawRoundedRect(r, rad, rad);
		} else if (isPill) {
			p.setPen(hovered ? QPen(accent, 1.0) : Qt::NoPen);
			auto bg = st::windowBgOver->c;
			bg.setAlphaF(hovered ? 1.0 : 0.72);
			p.setBrush(bg);
			p.drawRoundedRect(r, rad, rad);
		} else if (hovered) {
			p.setPen(QPen(accent, 1.0));
			p.setBrush(st::windowBgOver->c);
			p.drawRoundedRect(r, rad, rad);
		} else {
			p.setPen(Qt::NoPen);
			auto bg = st::windowBgOver->c;
			bg.setAlphaF(0.35);
			p.setBrush(bg);
			p.drawRoundedRect(r, rad, rad);
		}

		if (s.type == u"search_full"_q) {
			const auto iconSize = style::ConvertScale(15);
			const auto iconRect = QRect(rect.left() + style::ConvertScale(10), rect.top() + (rect.height() - iconSize) / 2, iconSize, iconSize);
			MakuGram::IconPack::PaintIcon(p, iconRect, u"search_icon"_q, QString(), fg, accent, false);
			p.setPen(fg);
			p.setFont(st::normalFont);
			const auto tr = QRect(iconRect.right() + style::ConvertScale(6), rect.top(), std::max(0, rect.right() - iconRect.right() - style::ConvertScale(10)), rect.height());
			p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, Tr::Get(QString::fromUtf8("Поиск"), u"Search"_q));
		} else if (s.type == u"archive_search_full"_q) {
			const auto iconSize = style::ConvertScale(15);
			const auto iconRect = QRect(rect.left() + style::ConvertScale(8), rect.top() + (rect.height() - iconSize) / 2, iconSize, iconSize);
			MakuGram::IconPack::PaintIcon(p, iconRect, s.type, s.icon, fg, accent, false);
			p.setPen(fg);
			p.setFont(st::normalFont);
			const auto tr = QRect(iconRect.right() + style::ConvertScale(5), rect.top(), std::max(0, rect.right() - iconRect.right() - style::ConvertScale(8)), rect.height());
			p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, Tr::Get(QString::fromUtf8("Архив"), u"Archive"_q));
		} else if (s.type == u"weather"_q) {
			const auto iconSize = style::ConvertScale(15);
			const auto iconRect = QRect(rect.left() + style::ConvertScale(8), rect.top() + (rect.height() - iconSize) / 2, iconSize, iconSize);
			MakuGram::IconPack::PaintIcon(p, iconRect, s.type, s.icon, fg, accent, false);
			p.setPen(fg);
			p.setFont(st::normalFont);
			const auto tr = QRect(iconRect.right() + style::ConvertScale(4), rect.top(), std::max(0, rect.right() - iconRect.right() - style::ConvertScale(6)), rect.height());
			p.drawText(tr, Qt::AlignVCenter | Qt::AlignLeft, u"22°C"_q);
		} else {
			const auto iconSize = style::ConvertScale(17);
			const auto iconRect = QRect(rect.left() + (rect.width() - iconSize) / 2, rect.top() + (rect.height() - iconSize) / 2, iconSize, iconSize);
			MakuGram::IconPack::PaintIcon(p, iconRect, s.type, s.icon, fg, accent, false);
		}
	}

	void showSlotContextMenu(int slotIdx) {
		if (slotIdx < 0 || slotIdx >= int(_slots.size())) {
			return;
		}
		const auto fullIdx = _slots[slotIdx].fullIndex;
		const auto isCustom = (_slots[slotIdx].type == u"custom"_q);
		_contextMenu = base::make_unique_q<Ui::PopupMenu>(this, st::popupMenuWithIcons);
		_contextMenu->addAction(
			Tr::Get(QString::fromUtf8("Настроить..."), u"Configure..."_q),
			[=] { ShowBarItemEditBox(_controller, true, fullIdx); },
			&st::menuIconEdit);
		_contextMenu->addAction(
			Tr::Get(QString::fromUtf8("Убрать с панели"), u"Remove from bar"_q),
			[=] {
				crl::on_main(_controller, [=] {
					auto list = MakuGram::Settings::instance().topBarItems();
					if (fullIdx >= 0 && fullIdx < int(list.size())) {
						if (isCustom) {
							list.erase(list.begin() + fullIdx);
						} else {
							list[fullIdx].enabled = false;
						}
						MakuGram::Settings::instance().setTopBarItems(list);
					}
				});
			},
			&st::menuIconDelete);
		_contextMenu->popup(QCursor::pos());
	}

	not_null<Window::SessionController*> _controller;
	base::unique_qptr<Ui::PopupMenu> _contextMenu;
	std::vector<Slot> _slots;
	QRect _addRect;
	int _hoverSlotIdx = -1;
	bool _hoverAdd = false;
	int _pressedSlotIdx = -1;
	bool _pressedAdd = false;
	QPoint _pressPos;
	bool _dragging = false;
	int _dragSlotIdx = -1;
	int _dropSlotIdx = -1;
	int _dragCursorX = 0;
};

// 2. Top Bar editor
const auto kTopBarMeta = BuildHelper({
	.id = TiGramTopBar::Id(),
	.parentId = AyuMain::Id(),
	.title = QString::fromUtf8("Верхняя панель"),
	.icon = &st::menuIconShowAll,
}, [](SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(
		QString::fromUtf8("Макет верхней панели"),
		u"Top bar preview"_q));
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto w = object_ptr<TopBarPhysicalPreview>(ctx.container, ctx.controller);
		return { .widget = std::move(w) };
	});
	builder.addDividerText(Tr::Value(
		QString::fromUtf8("Перетаскивайте значки прямо в панели выше. ЛКМ — изменить, ПКМ — скрыть или удалить, «+» — добавить свой пункт."),
		u"Drag icons directly in the bar above. Click to edit, right-click to hide or delete, '+' to add a custom item."_q));
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(
		QString::fromUtf8("Активные пункты (перетаскивайте, клик — правка)"),
		u"Active items (drag to reorder, click to edit)"_q));
	BuildTopBarActiveItemsList(builder);

	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Погода"), u"Weather"_q));
	builder.addButton({
		.id = u"tigram/weatherCity"_q,
		.title = Tr::Value(QString::fromUtf8("Город для погоды"), u"Weather city"_q),
		.label = rpl::single(MakuGram::Settings::instance().weatherCity())
			| rpl::then(MakuGram::Settings::instance().weatherCityChanges())
			| rpl::map([](const QString &c) {
				return c.isEmpty() ? Tr::Get(QString::fromUtf8("Авто"), u"Auto"_q) : c;
			}),
		.onClick = [=] {
			const auto controller = builder.controller();
			controller->show(Box([=](not_null<Ui::GenericBox*> box) {
				box->setTitle(Tr::Value(QString::fromUtf8("Город для погоды"), u"Weather city"_q));
				const auto field = box->verticalLayout()->add(
					object_ptr<Ui::InputField>(
						box->verticalLayout(),
						st::defaultInputField,
						Tr::Value(QString::fromUtf8("Пусто = авто по IP"), u"Empty = auto by IP"_q),
						MakuGram::Settings::instance().weatherCity()),
					st::boxRowPadding);
				box->addButton(tr::lng_settings_save(), [=] {
					MakuGram::Settings::instance().setWeatherCity(field->getLastText());
					box->closeBox();
				});
				box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
			}));
		},
	});
	builder.addSkip();
});

// 3. Left Sidebar editor
const auto kSidebarMeta = BuildHelper({
	.id = TiGramSidebar::Id(),
	.parentId = AyuMain::Id(),
	.title = QString::fromUtf8("Боковая панель"),
	.icon = &st::menuIconManage,
}, [](SectionBuilder &builder) {
	builder.addSkip();
	AddMakuToggle(
		builder,
		u"tigram/sidebarCompact"_q,
		Tr::Value(QString::fromUtf8("Компактное боковое меню"), u"Compact sidebar menu"_q),
		[] { return MakuGram::Settings::instance().sidebarCompact(); },
		[](bool v) { MakuGram::Settings::instance().setSidebarCompact(v); });
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto wrap = object_ptr<Ui::VerticalLayout>(ctx.container);
		const auto inner = wrap.data();
		const auto ctrl = ctx.controller;
		const auto fontStream = std::make_shared<rpl::event_stream<int>>();
		const auto loadFont = [] {
			QSettings s(u"MakuGram"_q, u"MakuGram"_q);
			return std::clamp(s.value(u"sidebarTileFontSize"_q, 12).toInt(), 9, 18);
		};
		const auto saveFont = [=](int val) {
			const auto clamped = std::clamp(val, 9, 18);
			QSettings s(u"MakuGram"_q, u"MakuGram"_q);
			s.setValue(u"sidebarTileFontSize"_q, clamped);
			fontStream->fire_copy(clamped);
			MakuGram::DrawerGrid::ReloadTileFontSize();
		};
		const auto slider = Ui::CreateChild<Ui::MediaSlider>(inner, st::settingsScale);
		const auto syncSlider = [=](int val) {
			slider->setPseudoDiscrete(
				10,
				[](int i) { return 9 + i; },
				std::clamp(val, 9, 18),
				saveFont);
		};
		const auto btn = AddButtonWithLabel(
			inner,
			Tr::Value(
				QString::fromUtf8("Размер шрифта плиток бокового меню"),
				u"Sidebar tile font size"_q),
			rpl::single(loadFont())
				| rpl::then(fontStream->events())
				| rpl::map([](int px) { return u"%1 px"_q.arg(px); }),
			st::settingsButtonNoIcon);
		btn->setClickedCallback([=] {
			ctrl->show(Box([=](not_null<Ui::GenericBox*> box) {
				box->setTitle(Tr::Value(
					QString::fromUtf8("Размер шрифта плиток (9–18 px)"),
					u"Tile font size (9–18 px)"_q));
				const auto field = box->verticalLayout()->add(
					object_ptr<Ui::InputField>(
						box->verticalLayout(),
						st::defaultInputField,
						Tr::Value(QString::fromUtf8("Пиксели (9–18)"), u"Pixels (9–18)"_q),
						QString::number(loadFont())),
					st::boxRowPadding);
				box->addButton(tr::lng_settings_save(), [=] {
					bool ok = false;
					const auto val = field->getLastText().trimmed().toInt(&ok);
					if (!ok || val < 9 || val > 18) {
						Ui::Toast::Show(Tr::Get(
							QString::fromUtf8("Введите число от 9 до 18"),
							u"Enter a number between 9 and 18"_q));
						return;
					}
					saveFont(val);
					syncSlider(val);
					box->closeBox();
				});
				box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
			}));
		});
		inner->add(
			object_ptr<Ui::MediaSlider>::fromRaw(slider),
			st::settingsScalePadding);
		syncSlider(loadFont());
		return { .widget = std::move(wrap) };
	});
	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(
		QString::fromUtf8("Единый список пунктов бокового меню (перетаскивайте мышкой, ПКМ — правка)"),
		u"Unified sidebar items (drag to reorder, right-click to edit)"_q));
	BuildBarEditorList(builder, false);

	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(
		QString::fromUtf8("Свои пункты на панели папок (слева)"),
		u"Custom items on folder rail"_q));

	builder.add([=](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto wrap = object_ptr<Ui::VerticalLayout>(ctx.container);
		const auto raw = wrap.data();
		const auto controller = ctx.controller;
		const auto rebuild = std::make_shared<Fn<void()>>();
		*rebuild = [=] {
			raw->clear();
			const auto items = MakuGram::FolderRail::Items();
			for (int i = 0; i < int(items.size()); ++i) {
				const auto item = items[i];
				const auto row = raw->add(
					object_ptr<Ui::SettingsButton>(
						raw,
						rpl::single(item.label),
						st::settingsButton));
				if (const auto *fi = MakuGram::IconPack::LookupFolderIconByName(item.icon)) {
					const auto iconWrap = Ui::CreateChild<Ui::RpWidget>(row);
					iconWrap->setAttribute(Qt::WA_TransparentForMouseEvents, true);
					iconWrap->resize(st::settingsButton.iconLeft + 24, row->height());
					iconWrap->paintRequest() | rpl::on_next([=] {
						auto p = QPainter(iconWrap);
						fi->paintInCenter(p, QRect(st::settingsButton.iconLeft, 0, 24, iconWrap->height()), st::menuIconFg->c);
					}, iconWrap->lifetime());
				}
				row->toggleOn(rpl::single(item.enabled));
				row->toggledValue() | rpl::filter([=](bool v) { return v != item.enabled; }) | rpl::on_next([=](bool v) {
					auto list = MakuGram::FolderRail::Items();
					if (i < int(list.size())) {
						list[i].enabled = v;
						MakuGram::FolderRail::SetItems(list);
					}
				}, row->lifetime());
				row->setAcceptBoth(true);
				row->addClickHandler([=](Qt::MouseButton btn) {
					if (btn != Qt::RightButton) return;
					const auto menuPtr = raw->lifetime().make_state<base::unique_qptr<Ui::PopupMenu>>();
					*menuPtr = base::make_unique_q<Ui::PopupMenu>(raw, st::popupMenuWithIcons);
					const auto menu = menuPtr->get();
					if (i > 0) {
						menu->addAction(QString::fromUtf8("Выше"), [=] {
							crl::on_main(raw, [=] {
								auto list = MakuGram::FolderRail::Items();
								if (i > 0 && i < int(list.size())) {
									std::swap(list[i], list[i - 1]);
									MakuGram::FolderRail::SetItems(list);
								}
							});
						}, &st::menuIconPin);
					}
					menu->addAction(QString::fromUtf8("Удалить"), [=] {
						crl::on_main(raw, [=] {
							auto list = MakuGram::FolderRail::Items();
							if (i < int(list.size())) {
								list.erase(list.begin() + i);
								MakuGram::FolderRail::SetItems(list);
							}
						});
					}, &st::menuIconDelete);
					menu->popup(QCursor::pos());
				});
			}
		};
		(*rebuild)();
		MakuGram::FolderRail::Changes() | rpl::on_next([=] {
			(*rebuild)();
			raw->resizeToWidth(raw->width());
		}, raw->lifetime());
		return { .widget = std::move(wrap) };
	});

	builder.addButton({
		.id = u"tigram/railAddSystem"_q,
		.title = Tr::Value(
			QString::fromUtf8("+ Добавить системный пункт (Лента, Контакты, Звонки...)"),
			u"+ Add system item (News, Contacts, Calls...)"_q),
		.icon = { &st::menuIconAddToFolder },
		.onClick = [=] {
			const auto controller = builder.controller();
			const auto presets = MakuGram::FolderRail::SystemPresets();
			std::vector<QString> names;
			for (const auto &p : presets) names.push_back(p.label);
			controller->show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = Tr::Value(QString::fromUtf8("Добавить на панель папок"), u"Add to folder rail"_q),
					.options = names,
					.initialSelection = 0,
					.callback = [=](int idx) {
						if (idx >= 0 && idx < int(presets.size())) {
							auto list = MakuGram::FolderRail::Items();
							auto entry = presets[idx];
							entry.id = u"%1_%2"_q.arg(entry.id).arg(QDateTime::currentMSecsSinceEpoch());
							list.push_back(entry);
							MakuGram::FolderRail::SetItems(list);
						}
					},
				});
			}));
		},
	});
	builder.addButton({
		.id = u"tigram/railAddCustom"_q,
		.title = Tr::Value(
			QString::fromUtf8("+ Добавить человека / чат / ссылку на панель папок"),
			u"+ Add person / chat / link to folder rail"_q),
		.icon = { &st::menuIconUserShow },
		.onClick = [=] {
			const auto controller = builder.controller();
			controller->show(Box([=](not_null<Ui::GenericBox*> box) {
				box->setTitle(Tr::Value(QString::fromUtf8("Пункт на панели папок"), u"Folder rail item"_q));
				const auto container = box->verticalLayout();
				const auto labelField = container->add(
					object_ptr<Ui::InputField>(container, st::defaultInputField, Tr::Value(QString::fromUtf8("Короткое название"), u"Short label"_q), QString()),
					st::boxRowPadding);
				const auto targetField = container->add(
					object_ptr<Ui::InputField>(container, st::defaultInputField, Tr::Value(QString::fromUtf8("@username, ID, URL, tg:// или путь"), u"@username, ID, URL, tg:// or path"_q), QString()),
					st::boxRowPadding);
				const auto iconField = container->add(
					object_ptr<Ui::InputField>(container, st::defaultInputField, Tr::Value(QString::fromUtf8("Значок (filter:home, filter:private...)"), u"Icon (filter:home...)"_q), u"filter:favorite"_q),
					st::boxRowPadding);
				box->addButton(tr::lng_settings_save(), [=] {
					const auto target = targetField->getLastText().trimmed();
					if (target.isEmpty()) return;
					MakuGram::FolderRail::RailItem entry;
					entry.id = u"rail_%1"_q.arg(QDateTime::currentMSecsSinceEpoch());
					entry.type = (target.startsWith('@') || target.toLongLong() > 0) ? u"open_chat"_q : u"custom"_q;
					entry.label = labelField->getLastText().trimmed();
					if (entry.label.isEmpty()) entry.label = target.left(10);
					entry.target = target;
					entry.icon = iconField->getLastText().trimmed();
					entry.enabled = true;
					auto list = MakuGram::FolderRail::Items();
					list.push_back(entry);
					MakuGram::FolderRail::SetItems(list);
					box->closeBox();
				});
				box->addButton(tr::lng_cancel(), [=] { box->closeBox(); });
			}));
		},
	});
	builder.addSkip();
});

// 4. Live Wallpapers
const auto kWallpapersMeta = BuildHelper({
	.id = TiGramWallpapers::Id(),
	.parentId = AyuMain::Id(),
	.title = QString::fromUtf8("Живые обои"),
	.icon = &st::menuIconPhoto,
}, [](SectionBuilder &builder) {
	builder.addSkip();
	AddMakuToggle(
		builder,
		u"tigram/liveWallpapersEnabled"_q,
		Tr::Value(QString::fromUtf8("Включить живые обои"), u"Enable live wallpapers"_q),
		[] { return MakuGram::Settings::instance().liveWallpapersEnabled(); },
		[](bool v) { MakuGram::Settings::instance().setLiveWallpapersEnabled(v); });
	AddMakuToggle(
		builder,
		u"tigram/liveWallpapersKeepPlaying"_q,
		Tr::Value(QString::fromUtf8("Не ставить на паузу при сворачивании"), u"Keep playing when minimized"_q),
		[] { return MakuGram::Settings::instance().liveWallpapersKeepPlayingMinimized(); },
		[](bool v) { MakuGram::Settings::instance().setLiveWallpapersKeepPlayingMinimized(v); });
	builder.addButton({
		.id = u"tigram/liveWallpapersManage"_q,
		.title = Tr::Value(QString::fromUtf8("Открыть менеджер живых обоев..."), u"Open live wallpapers manager..."_q),
		.icon = { &st::menuIconPhoto },
		.onClick = [=] { MakuGram::SettingsBoxes::ShowLiveWallpapers(builder.controller()); },
	});
	builder.addSkip();
});

// 5. Moderation & Profile
const auto kModerationMeta = BuildHelper({
	.id = TiGramModeration::Id(),
	.parentId = AyuMain::Id(),
	.title = QString::fromUtf8("Модерация и профиль"),
	.icon = &st::menuIconAdmin,
}, [](SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Журнал и модерация"), u"Activity Log & Moderation"_q));
	AddMakuToggle(
		builder,
		u"tigram/adminLogBtn"_q,
		Tr::Value(
			QString::fromUtf8("Кнопка журнала действий (админ / локальный архив)"),
			u"Activity log button (admin / local history)"_q),
		[] { return MakuGram::Settings::instance().showAdminLogButtonInTopBar(); },
		[](bool v) { MakuGram::Settings::instance().setShowAdminLogButtonInTopBar(v); });
	AddMakuToggle(
		builder,
		u"tigram/quickBanInRequests"_q,
		Tr::Value(QString::fromUtf8("Кнопка бана в заявках на вступление"), u"Quick ban in join requests"_q),
		[] { return MakuGram::Settings::instance().quickBanInRequests(); },
		[](bool v) { MakuGram::Settings::instance().setQuickBanInRequests(v); });
	AddMakuToggle(
		builder,
		u"tigram/massJoinRequests"_q,
		Tr::Value(QString::fromUtf8("Массовые действия с заявками"), u"Mass join request actions"_q),
		[] { return MakuGram::Settings::instance().massJoinRequests(); },
		[](bool v) { MakuGram::Settings::instance().setMassJoinRequests(v); });
	AddMakuToggle(
		builder,
		u"tigram/massBanSelected"_q,
		Tr::Value(QString::fromUtf8("Массовый бан выбранных сообщений"), u"Mass ban selected messages"_q),
		[] { return MakuGram::Settings::instance().massBanSelectedMessages(); },
		[](bool v) { MakuGram::Settings::instance().setMassBanSelectedMessages(v); });
	AddMakuToggle(
		builder,
		u"tigram/autoRefreshSubs"_q,
		Tr::Value(QString::fromUtf8("Автообновление подписчиков канала"), u"Auto-refresh channel subscribers"_q),
		[] { return MakuGram::Settings::instance().autoRefreshChannelSubscribers(); },
		[](bool v) { MakuGram::Settings::instance().setAutoRefreshChannelSubscribers(v); });

	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Профиль и скрытые пользователи"), u"Profile & Hidden Users"_q));
	AddMakuToggle(
		builder,
		u"tigram/showProfileDetails"_q,
		Tr::Value(QString::fromUtf8("Дата регистрации и доп. инфо в профиле"), u"Registration date & extra info in profile"_q),
		[] { return MakuGram::Settings::instance().showProfileDetails(); },
		[](bool v) { MakuGram::Settings::instance().setShowProfileDetails(v); });
	AddMakuToggle(
		builder,
		u"tigram/showNewbieBadge"_q,
		Tr::Value(QString::fromUtf8("Бейдж «Новичок» в чатах"), u"Newbie badge in chats"_q),
		[] { return MakuGram::Settings::instance().showNewbieBadge(); },
		[](bool v) { MakuGram::Settings::instance().setShowNewbieBadge(v); });
	builder.addButton({
		.id = u"tigram/newbieDays"_q,
		.title = Tr::Value(QString::fromUtf8("Период «Новичка»..."), u"Newbie period..."_q),
		.onClick = [=] { MakuGram::SettingsBoxes::ShowNewbiePeriod(builder.controller()); },
	});
	builder.addButton({
		.id = u"tigram/hiddenUsers"_q,
		.title = Tr::Value(QString::fromUtf8("Скрытые пользователи..."), u"Hidden users..."_q),
		.onClick = [=] { MakuGram::SettingsBoxes::ShowHiddenUsers(builder.controller()); },
	});
	builder.addButton({
		.id = u"tigram/fullHiddenUsers"_q,
		.title = Tr::Value(QString::fromUtf8("Полностью скрытые пользователи..."), u"Fully hidden users..."_q),
		.onClick = [=] { MakuGram::SettingsBoxes::ShowFullHiddenUsers(builder.controller()); },
	});
	builder.addButton({
		.id = u"tigram/contextMenu"_q,
		.title = Tr::Value(QString::fromUtf8("Контекстное меню чатов..."), u"Chat context menu..."_q),
		.onClick = [=] { MakuGram::SettingsBoxes::ShowContextMenu(builder.controller()); },
	});
	builder.addSkip();
});

// 6. Media & Notifications
const auto kMediaNotifyMeta = BuildHelper({
	.id = TiGramMediaNotify::Id(),
	.parentId = AyuMain::Id(),
	.title = QString::fromUtf8("Медиа и уведомления"),
	.icon = &st::menuIconNotifications,
}, [](SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Медиа"), u"Media"_q));
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		const auto container = ctx.container;
		const auto ctrl = ctx.controller;
		const auto boostName = [](int mode) {
			if (mode == 2) return QString::fromUtf8("Экстремальный (16 потоков)");
			if (mode == 1) return QString::fromUtf8("Быстрый (exteraGram, 12 потоков)");
			return QString::fromUtf8("Стандартный (выкл)");
		};
		const auto labelStream = std::make_shared<rpl::event_stream<QString>>();
		auto btn = object_ptr<Ui::SettingsButton>(
			container,
			rpl::single(QString::fromUtf8("Ускорение загрузки: ")
				+ boostName(MakuGram::FolderRail::DownloadSpeedBoost()))
				| rpl::then(labelStream->events()),
			st::settingsButtonNoIcon);
		btn->setClickedCallback([=] {
			ctrl->show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = Tr::Value(QString::fromUtf8("Ускорение загрузки (exteraGram)"), u"Download speed boost"_q),
					.options = std::vector<QString>{
						boostName(0),
						boostName(1),
						boostName(2),
					},
					.initialSelection = MakuGram::FolderRail::DownloadSpeedBoost(),
					.callback = [=](int selected) {
						MakuGram::FolderRail::SetDownloadSpeedBoost(selected);
						labelStream->fire_copy(QString::fromUtf8("Ускорение загрузки: ") + boostName(selected));
					},
				});
			}));
		});
		return { .widget = std::move(btn) };
	});
	AddMakuToggle(
		builder,
		u"tigram/alwaysZoomMedia"_q,
		Tr::Value(QString::fromUtf8("Открывать медиа по размеру окна"), u"Fit media to window"_q),
		[] { return MakuGram::Settings::instance().alwaysZoomMediaToScreen(); },
		[](bool v) { MakuGram::Settings::instance().setAlwaysZoomMediaToScreen(v); });
	AddMakuToggle(
		builder,
		u"tigram/sendMediaHQ"_q,
		Tr::Value(QString::fromUtf8("Отправлять медиа в высоком качестве"), u"Send media in high quality"_q),
		[] { return MakuGram::Settings::instance().sendMediaHighQuality(); },
		[](bool v) { MakuGram::Settings::instance().setSendMediaHighQuality(v); });
	AddMakuToggle(
		builder,
		u"tigram/showMediaRes"_q,
		Tr::Value(QString::fromUtf8("Показывать разрешение медиа"), u"Show media resolution"_q),
		[] { return MakuGram::Settings::instance().showMediaResolution(); },
		[](bool v) { MakuGram::Settings::instance().setShowMediaResolution(v); });
	AddMakuToggle(
		builder,
		u"tigram/fullscreenMediaSel"_q,
		Tr::Value(QString::fromUtf8("Полноэкранный выбор медиа"), u"Fullscreen media selection"_q),
		[] { return MakuGram::Settings::instance().fullscreenMediaSelection(); },
		[](bool v) { MakuGram::Settings::instance().setFullscreenMediaSelection(v); });
	AddMakuToggle(
		builder,
		u"tigram/expandSendDialog"_q,
		Tr::Value(QString::fromUtf8("Расширенное окно отправки файлов"), u"Expanded file send dialog"_q),
		[] { return MakuGram::Settings::instance().expandMediaSendDialog(); },
		[](bool v) { MakuGram::Settings::instance().setExpandMediaSendDialog(v); });
	AddMakuToggle(
		builder,
		u"tigram/videoVolumeWheel"_q,
		Tr::Value(QString::fromUtf8("Громкость видео колёсиком мыши"), u"Video volume with mouse wheel"_q),
		[] { return MakuGram::Settings::instance().videoVolumeWheel(); },
		[](bool v) { MakuGram::Settings::instance().setVideoVolumeWheel(v); });

	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Уведомления и лента"), u"Notifications & Feed"_q));
	AddMakuToggle(
		builder,
		u"tigram/disableNotificationsDelay"_q,
		Tr::Value(QString::fromUtf8("Без задержки уведомлений"), u"No notification delay"_q),
		[] { return AyuSettings::getInstance().disableNotificationsDelay(); },
		[](bool v) { AyuSettings::getInstance().setDisableNotificationsDelay(v); });
	AddMakuToggle(
		builder,
		u"tigram/disableReactionNotify"_q,
		Tr::Value(QString::fromUtf8("Отключить уведомления о реакциях"), u"Disable reaction notifications"_q),
		[] { return MakuGram::Settings::instance().disableReactionNotifications(); },
		[](bool v) { MakuGram::Settings::instance().setDisableReactionNotifications(v); });
	builder.addButton({
		.id = u"tigram/recentPosts"_q,
		.title = Tr::Value(QString::fromUtf8("Недавно прочитанные посты..."), u"Recently read posts..."_q),
		.onClick = [=] { MakuGram::SettingsBoxes::ShowRecentReadPosts(builder.controller()); },
	});
	builder.addSkip();
});

// 7. Developers
const auto kDevelopersMeta = BuildHelper({
	.id = TiGramDevelopers::Id(),
	.parentId = AyuMain::Id(),
	.title = QString::fromUtf8("Разработчики"),
	.icon = &st::menuIconInfo,
}, [](SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("О проекте TiGram"), u"About TiGram"_q));
	builder.addDividerText(Tr::Value(
		QString::fromUtf8("TiGram — объединённый клиент Telegram Desktop v%1.\n"
			"Собрано на базе:\n"
			"• Telegram Desktop\n"
			"• AyuGram Desktop (Ghost Mode, история удалённых/изменённых, фильтры)\n"
			"• Умные плитки, живые обои, Material You, модерация\n"
			"• exteraGram-совместимый Python SDK для плагинов (Windows)").arg(QString::fromLatin1(AppVersionStr)),
		u"TiGram — unified Telegram Desktop client v%1.\n"
			"Built on:\n"
			"• Telegram Desktop\n"
			"• AyuGram Desktop (Ghost Mode, deleted/edited history, filters)\n"
			"• Smart tiles, live wallpapers, Material You, moderation\n"
			"• exteraGram-compatible Python Plugin SDK (Windows)"_q.arg(QString::fromLatin1(AppVersionStr))));
	builder.addSkip();
});

// 8. Links
const auto kLinksMeta = BuildHelper({
	.id = TiGramLinks::Id(),
	.parentId = AyuMain::Id(),
	.title = QString::fromUtf8("Ссылки"),
	.icon = &st::menuIconLink,
}, [](SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Полезные ссылки"), u"Useful Links"_q));
	builder.addButton({
		.id = u"tigram/linkPluginDocs"_q,
		.title = Tr::Value(QString::fromUtf8("Документация плагинов exteraGram"), u"exteraGram Plugins Docs"_q),
		.icon = { &st::menuIconTranslate },
		.label = rpl::single(u"plugins.exteragram.app"_q),
		.onClick = [] {
			QDesktopServices::openUrl(QUrl(u"https://plugins.exteragram.app/docs"_q));
		},
	});
	builder.addButton({
		.id = u"tigram/linkTelegram"_q,
		.title = rpl::single(u"Telegram"_q),
		.icon = { &st::menuIconChannel },
		.label = rpl::single(u"telegram.org"_q),
		.onClick = [] {
			QDesktopServices::openUrl(QUrl(u"https://telegram.org"_q));
		},
	});
	builder.addButton({
		.id = u"tigram/linkPluginsFolder"_q,
		.title = Tr::Value(QString::fromUtf8("Открыть папку плагинов"), u"Open plugins folder"_q),
		.icon = { &st::menuIconShowInFolder },
		.onClick = [] {
			Plugins::OpenPluginsFolder();
		},
	});
	builder.addSkip();
});

} // namespace

// 9. Advanced ("Для опытных")
const auto kAdvancedMeta = BuildHelper({
	.id = TiGramAdvanced::Id(),
	.parentId = AyuMain::Id(),
	.title = QString::fromUtf8("Для опытных"),
	.icon = &st::menuIconManage,
}, [](SectionBuilder &builder) {
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("API ID и API Hash"), u"API ID & API Hash"_q));
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		const auto ctrl = ctx.controller;
		const auto modeText = [] {
			return MakuGram::FolderRail::UseCustomApiCredentials()
				? QString::fromUtf8("Свои (id: %1)").arg(MakuGram::FolderRail::CustomApiId())
				: QString::fromUtf8("По умолчанию");
		};
		const auto stream = std::make_shared<rpl::event_stream<QString>>();
		auto btn = object_ptr<Ui::SettingsButton>(
			ctx.container,
			rpl::single(QString::fromUtf8("Режим API: ") + modeText())
				| rpl::then(stream->events()),
			st::settingsButtonNoIcon);
		btn->setClickedCallback([=] {
			MakuGram::FolderRail::ShowApiCredentialsBox(&ctrl->window());
		});
		MakuGram::FolderRail::ApiCredentialsChanges() | rpl::on_next([=] {
			stream->fire_copy(QString::fromUtf8("Режим API: ") + modeText());
		}, btn->lifetime());
		return { .widget = std::move(btn) };
	});
	builder.addButton({
		.id = u"tigram/apiReset"_q,
		.title = Tr::Value(QString::fromUtf8("Сбросить на значения по умолчанию"), u"Reset to default"_q),
		.icon = { &st::menuIconRestore },
		.onClick = [=] {
			MakuGram::FolderRail::SetCustomApiCredentials(false, 0, QString());
			Ui::Toast::Show(Tr::Get(
				QString::fromUtf8("Установлены api_id и api_hash по умолчанию"),
				u"Reset to default api_id and api_hash"_q));
		},
	});
	builder.addSkip();
	builder.addDividerText(Tr::Value(
		QString::fromUtf8("Изменение api_id и api_hash применяется только для новых аккаунтов (при регистрации или новом входе). Для текущего аккаунта данные API закреплены и отображаются под блюром в разделе «Мой профиль»."),
		u"Changing api_id and api_hash applies only to new accounts (when registering or logging in). Current account credentials are locked and shown blurred in My Profile."_q));
	builder.addSkip();
	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Пароль при запуске TiGram"), u"Startup password lock"_q));
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		const auto ctrl = ctx.controller;
		const auto toggleStream = std::make_shared<rpl::event_stream<bool>>();
		auto btn = object_ptr<Ui::SettingsButton>(
			ctx.container,
			Tr::Value(
				QString::fromUtf8("Требовать пароль при запуске / перезапуске"),
				u"Require password on launch / restart"_q),
			st::settingsButtonNoIcon);
		btn->toggleOn(
			rpl::single(MakuGram::FolderRail::StartupPasswordEnabled())
				| rpl::then(toggleStream->events()));
		btn->toggledValue() | rpl::filter([](bool v) {
			return v != MakuGram::FolderRail::StartupPasswordEnabled();
		}) | rpl::on_next([=](bool v) {
			if (v) {
				if (!MakuGram::FolderRail::HasStartupPassword()) {
					MakuGram::FolderRail::ShowStartupPasswordSetupBox(ctrl, [=](bool enabled) {
						toggleStream->fire_copy(enabled);
					});
				} else {
					MakuGram::FolderRail::SetStartupPasswordEnabled(true);
				}
			} else {
				MakuGram::FolderRail::ShowStartupPasswordSetupBox(ctrl, [=](bool enabled) {
					toggleStream->fire_copy(enabled);
				});
			}
		}, btn->lifetime());
		return { .widget = std::move(btn) };
	});
	builder.addButton({
		.id = u"tigram/startupPassChange"_q,
		.title = Tr::Value(QString::fromUtf8("Задать / изменить пароль запуска"), u"Set / change startup password"_q),
		.icon = { &st::menuIconLock },
		.onClick = [=] {
			MakuGram::FolderRail::ShowStartupPasswordSetupBox(builder.controller());
		},
	});
	builder.addSkip();
	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Резервная копия (.tigram)"), u"Backup & Restore (.tigram)"_q));
	builder.addButton({
		.id = u"tigram/exportBackup"_q,
		.title = Tr::Value(QString::fromUtf8("Экспортировать все настройки в .tigram..."), u"Export all settings to .tigram..."_q),
		.icon = { &st::menuIconDownload },
		.onClick = [=] {
			const auto ctrl = builder.controller();
			const auto defaultName = u"TiGram_Settings_%1.tigram"_q.arg(
				QDateTime::currentDateTime().toString(u"yyyyMMdd_HHmmss"_q));
			FileDialog::GetWritePath(
				ctrl->widget().get(),
				Tr::Get(QString::fromUtf8("Экспорт настроек TiGram"), u"Export TiGram Settings"_q),
				u"TiGram Settings (*.tigram)"_q,
				defaultName,
				[=](const QString &path) {
					if (path.isEmpty()) return;
					QString err;
					if (MakuGram::FolderRail::ExportAllTiGramSettings(path, &err)) {
						Ui::Toast::Show(Tr::Get(
							QString::fromUtf8("Настройки сохранены в .tigram"),
							u"Settings exported to .tigram"_q));
					} else {
						Ui::Toast::Show(err.isEmpty() ? u"Export error"_q : err);
					}
				});
		},
	});
	builder.addButton({
		.id = u"tigram/importBackup"_q,
		.title = Tr::Value(QString::fromUtf8("Восстановить настройки из .tigram..."), u"Restore settings from .tigram..."_q),
		.icon = { &st::menuIconRestore },
		.onClick = [=] {
			const auto ctrl = builder.controller();
			FileDialog::GetOpenPath(
				ctrl->widget().get(),
				Tr::Get(QString::fromUtf8("Восстановление настроек TiGram"), u"Restore TiGram Settings"_q),
				u"TiGram Settings (*.tigram);;All files (*.*)"_q,
				[=](const FileDialog::OpenResult &res) {
					if (res.paths.isEmpty()) return;
					const auto path = res.paths.front();
					ctrl->show(Ui::MakeConfirmBox({
						.text = rpl::single(QString::fromUtf8("Восстановить ВСЕ настройки из файла?\nТекущие параметры будут заменены.")),
						.confirmed = [=](Fn<void()> close) {
							close();
							QString err;
							if (MakuGram::FolderRail::ImportAllTiGramSettings(path, &err)) {
								Ui::Toast::Show(QString::fromUtf8("Все настройки восстановлены!"));
							} else {
								Ui::Toast::Show(err.isEmpty() ? u"Import error"_q : err);
							}
						},
						.confirmText = rpl::single(QString::fromUtf8("Восстановить")),
					}));
				});
		},
	});
	builder.addSkip();
});

#define TIGRAM_SECTION_IMPL(ClassName, Meta, TitleExpr) \
	rpl::producer<QString> ClassName::title() { return TitleExpr; } \
	ClassName::ClassName(QWidget *parent, not_null<Window::SessionController*> controller) \
	: Section(parent, controller) { setupContent(); } \
	void ClassName::setupContent() { \
		const auto content = Ui::CreateChild<Ui::VerticalLayout>(this); \
		build(content, Meta.build); \
		Ui::ResizeFitChild(this, content); \
	}

TIGRAM_SECTION_IMPL(TiGramChatList, kChatListMeta, Tr::Value(QString::fromUtf8("Список чатов и плитки"), u"Chat List & Tiles"_q))
TIGRAM_SECTION_IMPL(TiGramTopBar, kTopBarMeta, Tr::Value(QString::fromUtf8("Верхняя панель"), u"Top Bar"_q))
TIGRAM_SECTION_IMPL(TiGramSidebar, kSidebarMeta, Tr::Value(QString::fromUtf8("Боковая панель"), u"Left Sidebar"_q))
TIGRAM_SECTION_IMPL(TiGramWallpapers, kWallpapersMeta, Tr::Value(QString::fromUtf8("Живые обои"), u"Live Wallpapers"_q))
TIGRAM_SECTION_IMPL(TiGramModeration, kModerationMeta, Tr::Value(QString::fromUtf8("Модерация и профиль"), u"Moderation & Profile"_q))
TIGRAM_SECTION_IMPL(TiGramMediaNotify, kMediaNotifyMeta, Tr::Value(QString::fromUtf8("Медиа и уведомления"), u"Media & Notifications"_q))
TIGRAM_SECTION_IMPL(TiGramDevelopers, kDevelopersMeta, Tr::Value(QString::fromUtf8("Разработчики"), u"Developers"_q))
TIGRAM_SECTION_IMPL(TiGramLinks, kLinksMeta, Tr::Value(QString::fromUtf8("Ссылки"), u"Links"_q))
TIGRAM_SECTION_IMPL(TiGramAdvanced, kAdvancedMeta, Tr::Value(QString::fromUtf8("Для опытных"), u"Advanced"_q))

#undef TIGRAM_SECTION_IMPL

} // namespace Settings
