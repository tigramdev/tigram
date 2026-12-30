// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/settings/settings_appearance.h"

#include "lang_auto.h"
#include "api/api_news_feed.h"
#include "ayu/ui/boxes/font_selector.h"
#include "ayu/ui/components/avatar_corners_preview.h"
#include "ayu/ui/components/icon_picker.h"
#include "ayu/ui/ayu_logo.h"
#include "core/application.h"
#include "core/file_utilities.h"
#include "main/main_domain.h"
#include "tray.h"
#include "ui/toast/toast.h"
#include "window/main_window.h"
#include "window/window_controller.h"
#ifdef Q_OS_WIN
#include "ayu/utils/windows_utils.h"
#endif
#include "ayu/ui/settings/ayu_builder.h"
#include "ayu/ui/settings/settings_ayu_utils.h"
#include "ayu/ui/settings/settings_main.h"
#include "ayu/ayu_settings.h"
#include "ayu/ayu_ui_settings.h"
#include "makugram/makugram_icon_pack.h"
#include "makugram/makugram_lang.h"
#include "makugram/makugram_settings.h"
#include "makugram/settings_makugram.h"
#include "ui/layers/generic_box.h"
#include "ui/boxes/single_choice_box.h"
#include <QtCore/QUrl>
#include <QtGui/QDesktopServices>
#include "inline_bots/bot_attach_web_view.h"
#include "main/main_app_config.h"
#include "main/main_session.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/padding_wrap.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/painter.h"
#include "window/window_session_controller.h"

#include "styles/style_ayu_icons.h"
#include "styles/style_ayu_styles.h"
#include "styles/style_dialogs.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "styles/style_wallet.h"

namespace Settings {

using namespace Builder;
using namespace AyuBuilder;

namespace {

bool HasDrawerBots(not_null<Window::SessionController*> controller) {
	// todo: maybe iterate through all accounts
	const auto bots = &controller->session().attachWebView();
	for (const auto &bot : bots->attachBots()) {
		if (!bot.inMainMenu || !bot.media) {
			continue;
		}
		return true;
	}
	return false;
}

void BuildAppIcon(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle({
		.id = u"ayu/appIcon"_q,
		.title = tr::ayu_AppIconHeader(),
	});

	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		return {
			.widget = object_ptr<IconPicker>(ctx.container),
			.margin = st::settingsButtonNoIcon.padding,
		};
	});

	builder.addButton({
		.id = u"tigram/customAppIcon"_q,
		.title = MakuGram::Tr::Value(
			QString::fromUtf8("Выбрать свой значок приложения..."),
			u"Choose custom app icon..."_q),
		.icon = { &st::menuIconPhoto },
		.onClick = [=] {
			const auto controller = builder.controller();
			const auto weak = base::make_weak(controller);
			FileDialog::GetOpenPath(
				QPointer<QWidget>(controller->window().widget()),
				MakuGram::Tr::Get(
					QString::fromUtf8("Выберите изображение для значка"),
					u"Choose icon image"_q),
				u"Images (*.png *.jpg *.jpeg *.svg *.ico *.webp)"_q,
				[weak](FileDialog::OpenResult &&result) {
					if (result.paths.isEmpty()) return;
					QString err;
					if (!AyuAssets::installCustomAppIcon(result.paths.front(), &err)) {
						Ui::Toast::Show(err.isEmpty() ? u"Failed to set icon"_q : err);
						return;
					}
					if (AyuSettings::getInstance().appIcon() == AyuAssets::CUSTOM_ICON) {
						AyuSettings::getInstance().setAppIcon(AyuAssets::TIGRAM_ICON);
					}
					AyuSettings::getInstance().setAppIcon(AyuAssets::CUSTOM_ICON);
#ifdef Q_OS_WIN
					AyuAssets::loadAppIco();
					reloadAppIconFromTaskBar();
#endif
					Window::OverrideApplicationIcon(AyuAssets::currentAppLogo());
					Core::App().refreshApplicationIcon();
					Core::App().tray().updateIconCounters();
					Core::App().domain().notifyUnreadBadgeChanged();
					Ui::Toast::Show(MakuGram::Tr::Get(
						QString::fromUtf8("Значок приложения обновлён"),
						u"App icon updated"_q));
				});
		},
	});

#if defined Q_OS_WIN || defined Q_OS_MAC
	builder.addDivider();
	builder.addSkip();
	ayu.addSettingToggle({
		.id = u"ayu/hideNotificationBadge"_q,
		.title = tr::ayu_HideNotificationBadge(),
		.getter = &AyuSettings::hideNotificationBadge,
		.setter = &AyuSettings::setHideNotificationBadge,
	});
	builder.addSkip();
	builder.addDividerText(tr::ayu_HideNotificationBadgeDescription());
	builder.addSkip();
#else // Q_OS_WIN || Q_OS_MAC
	builder.addDivider();
	builder.addSkip();
#endif // Q_OS_WIN || Q_OS_MAC
}

void BuildAvatarCorners(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	const auto settings = &AyuSettings::getInstance();
	const auto controller = builder.controller();

	const auto mapRadius = [](int val) {
		if (val == 0) {
			return tr::ayu_AvatarCornersSquare(tr::now).toUpper();
		} else if (val == AyuUiSettings::kMaxAvatarCorners) {
			return tr::ayu_AvatarCornersCircle(tr::now).toUpper();
		}
		return QString::number(val);
	};

	builder.add([=](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		const auto container = ctx.container;
		auto title = object_ptr<Ui::FlatLabel>(
			container,
			tr::ayu_AvatarCorners(),
			st::defaultSubsectionTitle);
		const auto titleRaw = title.data();

		const auto badge = Ui::CreateChild<Ui::PaddingWrap<Ui::FlatLabel>>(
			container,
			object_ptr<Ui::FlatLabel>(
				container,
				settings->avatarCornersValue() | rpl::map(mapRadius),
				st::settingsPremiumNewBadge),
			st::ayuBetaBadgePadding);
		badge->show();
		badge->setAttribute(Qt::WA_TransparentForMouseEvents);
		badge->paintRequest() | rpl::on_next([=] {
			auto p = QPainter(badge);
			auto hq = PainterHighQualityEnabler(p);
			p.setPen(Qt::NoPen);
			p.setBrush(st::windowBgActive);
			const auto r = st::ayuBetaBadgePadding.left();
			p.drawRoundedRect(badge->rect(), r, r);
		}, badge->lifetime());

		titleRaw->geometryValue() | rpl::on_next([=](QRect geometry) {
			badge->moveToLeft(
				geometry.x()
					+ titleRaw->textMaxWidth()
					+ st::settingsPremiumNewBadgePosition.x(),
				geometry.y()
					+ (geometry.height() - badge->height()) / 2);
		}, badge->lifetime());

		return {
			.widget = std::move(title),
			.margin = st::defaultSubsectionTitlePadding,
		};
	}, [] {
		return SearchEntry{
			.id = u"ayu/avatarCorners"_q,
			.title = tr::ayu_AvatarCorners(tr::now),
		};
	});

	auto previewRaw = static_cast<AvatarCornersPreview*>(nullptr);
	builder.add([&](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto preview = object_ptr<AvatarCornersPreview>(
			ctx.container,
			controller);
		previewRaw = preview.data();
		const auto vMargin = st::settingsButtonNoIcon.padding
			- st::defaultDialogRow.padding;
		return {
			.widget = std::move(preview),
			.margin = QMargins(0, vMargin.top(), 0, vMargin.bottom()),
		};
	});

	ayu.addSlider({
		.id = u"ayu/avatarCornersSlider"_q,
		.title = rpl::single(QString()),
		.showTitle = false,
		.steps = AyuUiSettings::kMaxAvatarCorners + 1,
		.current = settings->avatarCorners(),
		.onChanged = [=](int val) {
			AyuSettings::getInstance().setAvatarCorners(val);
			if (previewRaw) {
				previewRaw->update();
			}
		},
		.onFinalChanged = [=](int val) {
			AyuSettings::getInstance().setAvatarCorners(val);
			ShowRestartPrompt(controller);
		},
	});

	ayu.addSettingToggle({
		.id = u"ayu/singleCornerRadius"_q,
		.title = tr::ayu_SingleCornerRadius(),
		.getter = &AyuSettings::singleCornerRadius,
		.setter = &AyuSettings::setSingleCornerRadius,
	});

	builder.addSkip();
	builder.addDividerText(tr::ayu_SingleCornerRadiusDescription());
	builder.addSkip();
}

void BuildAppearance(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	const auto settings = &AyuSettings::getInstance();

	builder.addSubsectionTitle(tr::ayu_CategoryAppearance());

	ayu.addSettingToggle({
		.id = u"ayu/materialSwitches"_q,
		.altIds = { u"ayu/newSwitchStyle"_q },
		.title = tr::ayu_MaterialSwitches(),
		.getter = &AyuSettings::materialSwitches,
		.setter = &AyuSettings::setMaterialSwitches,
	});
	ayu.addSettingToggle({
		.id = u"ayu/disableCustomBackgrounds"_q,
		.altIds = { u"ayu/customThemes"_q },
		.title = tr::ayu_DisableCustomBackgrounds(),
		.getter = &AyuSettings::disableCustomBackgrounds,
		.setter = &AyuSettings::setDisableCustomBackgrounds,
	});
	ayu.addSettingToggle({
		.id = u"ayu/hidePremiumStatuses"_q,
		.title = tr::ayu_HidePremiumStatuses(),
		.getter = &AyuSettings::hidePremiumStatuses,
		.setter = &AyuSettings::setHidePremiumStatuses,
	});

	const auto controller = builder.controller();
	builder.addButton({
		.id = u"ayu/monoFont"_q,
		.title = tr::ayu_MonospaceFont(),
		.st = &st::settingsButtonNoIcon,
		.label = rpl::combine(
			settings->monoFontValue(),
			tr::ayu_FontDefault()
		) | rpl::map([](const QString &font, const QString &fallback) {
			return font.isEmpty() ? fallback : font;
		}),
		.onClick = [=] {
			AyuUi::FontSelectorBox::Show(
				controller,
				[=](const QString &font) {
					AyuSettings::getInstance().setMonoFont(font);
				});
		},
	});

	ayu.addSectionDivider();
}

void BuildChatFolders(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle(tr::ayu_ChatFoldersHeader());

	ayu.addSettingToggle({
		.id = u"ayu/hideNotificationCounters"_q,
		.altIds = { u"ayu/tabCounter"_q },
		.title = tr::ayu_HideNotificationCounters(),
		.getter = &AyuSettings::hideNotificationCounters,
		.setter = &AyuSettings::setHideNotificationCounters,
	});
	ayu.addSettingToggle({
		.id = u"ayu/hideAllChatsFolder"_q,
		.altIds = { u"ayu/hideAllChats"_q },
		.title = tr::ayu_HideAllChats(),
		.getter = &AyuSettings::hideAllChatsFolder,
		.setter = &AyuSettings::setHideAllChatsFolder,
	});

	ayu.addSectionDivider();
}

void BuildTrayElements(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	builder.addSubsectionTitle(tr::ayu_TrayElementsHeader());

	ayu.addSettingToggle({
		.id = u"ayu/showGhostToggleInTray"_q,
		.title = tr::ayu_EnableGhostModeTray(),
		.getter = &AyuSettings::showGhostToggleInTray,
		.setter = &AyuSettings::setShowGhostToggleInTray,
	});

#if defined Q_OS_WIN || defined Q_OS_MAC
	ayu.addSettingToggle({
		.id = u"ayu/showStreamerToggleInTray"_q,
		.title = tr::ayu_EnableStreamerModeTray(),
		.getter = &AyuSettings::showStreamerToggleInTray,
		.setter = &AyuSettings::setShowStreamerToggleInTray,
	});
#endif // Q_OS_WIN || Q_OS_MAC

	ayu.addSectionDivider();
}

void BuildTiGramStyleAndSnow(SectionBuilder &builder, AyuSectionBuilder &ayu) {
	namespace Tr = MakuGram::Tr;
	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Стиль интерфейса"), u"UI Style"_q));
	builder.addButton({
		.id = u"tigram/uiStyleBox"_q,
		.title = Tr::Value(QString::fromUtf8("Стиль: Классический / Material You..."), u"Style: Classic / Material You..."_q),
		.icon = { &st::menuIconPalette },
		.onClick = [=] { MakuGram::SettingsBoxes::ShowUiStyle(builder.controller()); },
	});
	builder.addButton({
		.id = u"tigram/iconPackBox"_q,
		.title = Tr::Value(QString::fromUtf8("Пакет иконок верхней панели"), u"Top bar icon pack"_q),
		.icon = { &st::menuIconShowAll },
		.label = rpl::single(MakuGram::IconPack::PackDisplayName(MakuGram::IconPack::CurrentPack()))
			| rpl::then(MakuGram::IconPack::PackChanges() | rpl::map([] {
				return MakuGram::IconPack::PackDisplayName(MakuGram::IconPack::CurrentPack());
			})),
		.onClick = [=] {
			const auto controller = builder.controller();
			const auto packs = std::vector{
				MakuGram::IconPack::PackId::Classic,
				MakuGram::IconPack::PackId::Material,
				MakuGram::IconPack::PackId::Minimal,
				MakuGram::IconPack::PackId::Duotone,
				MakuGram::IconPack::PackId::Custom,
			};
			std::vector<QString> names;
			for (const auto p : packs) {
				names.push_back(MakuGram::IconPack::PackDisplayName(p));
			}
			controller->show(Box([=](not_null<Ui::GenericBox*> box) {
				SingleChoiceBox(box, {
					.title = Tr::Value(QString::fromUtf8("Пакет иконок"), u"Icon Pack"_q),
					.options = names,
					.initialSelection = int(MakuGram::IconPack::CurrentPack()),
					.callback = [=](int idx) {
						if (idx >= 0 && idx < int(packs.size())) {
							MakuGram::IconPack::SetCurrentPack(packs[idx]);
						}
					},
				});
			}));
		},
	});
	builder.addButton({
		.id = u"tigram/iconPackFolder"_q,
		.title = Tr::Value(QString::fromUtf8("Открыть папку пакетов иконок"), u"Open icon packs folder"_q),
		.icon = { &st::menuIconShowInFolder },
		.onClick = [] {
			QDesktopServices::openUrl(QUrl::fromLocalFile(MakuGram::IconPack::CustomPackDir()));
		},
	});

	builder.addDivider();
	builder.addSkip();
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Падающий снег (всегда)"), u"Falling Snow (always on)"_q));

	const auto addToggle = [&](const QString &id, rpl::producer<QString> title, Fn<bool()> getter, Fn<void(bool)> setter) {
		if (const auto btn = builder.addButton({
			.id = id,
			.title = std::move(title),
			.st = &st::settingsButtonNoIcon,
			.toggled = rpl::single(getter()),
		})) {
			btn->toggledValue() | rpl::filter([=](bool v) { return v != getter(); }) | rpl::on_next([=](bool v) { setter(v); }, btn->lifetime());
		}
	};

	addToggle(
		u"tigram/snowEnabled"_q,
		Tr::Value(QString::fromUtf8("Включить снег круглый год"), u"Enable snow year-round"_q),
		[] { return MakuGram::Settings::instance().snowEnabled(); },
		[](bool v) { MakuGram::Settings::instance().setSnowEnabled(v); });
	addToggle(
		u"tigram/snowInDrawer"_q,
		Tr::Value(QString::fromUtf8("Снег в боковом меню"), u"Snow in drawer menu"_q),
		[] { return MakuGram::Settings::instance().snowInDrawer(); },
		[](bool v) { MakuGram::Settings::instance().setSnowInDrawer(v); });
	addToggle(
		u"tigram/snowInChatBg"_q,
		Tr::Value(QString::fromUtf8("Снег на фоне чатов"), u"Snow on chat background"_q),
		[] { return MakuGram::Settings::instance().snowInChatBackground(); },
		[](bool v) { MakuGram::Settings::instance().setSnowInChatBackground(v); });
	addToggle(
		u"tigram/snowInChatFg"_q,
		Tr::Value(QString::fromUtf8("Снег поверх сообщений"), u"Snow over messages"_q),
		[] { return MakuGram::Settings::instance().snowInChatForeground(); },
		[](bool v) { MakuGram::Settings::instance().setSnowInChatForeground(v); });
	ayu.addSlider({
		.id = u"tigram/snowIntensity"_q,
		.title = Tr::Value(QString::fromUtf8("Плотность снега"), u"Snow intensity"_q),
		.showTitle = true,
		.steps = 3,
		.current = MakuGram::Settings::instance().snowIntensity() - 1,
		.onChanged = [](int val) { MakuGram::Settings::instance().setSnowIntensity(val + 1); },
	});
	builder.addSkip();
}

const auto kMeta = BuildHelper({
	.id = AyuAppearance::Id(),
	.parentId = AyuMain::Id(),
	.title = &tr::ayu_CategoryAppearance,
	.icon = &st::menuIconPalette,
}, [](SectionBuilder &builder) {
	auto ayu = AyuSectionBuilder(builder);

	builder.addSkip();
	BuildAppIcon(builder, ayu);
	BuildAvatarCorners(builder, ayu);
	BuildAppearance(builder, ayu);
	BuildTiGramStyleAndSnow(builder, ayu);
	BuildChatFolders(builder, ayu);
	BuildTrayElements(builder, ayu);
	builder.addSkip();
});

} // namespace

rpl::producer<QString> AyuAppearance::title() {
	return tr::ayu_CategoryAppearance();
}

AyuAppearance::AyuAppearance(
		QWidget *parent,
		not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

void AyuAppearance::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

Type AyuAppearanceId() {
	return AyuAppearance::Id();
}

} // namespace Settings
