// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/settings/settings_main.h"
#include "ayu/ui/settings/settings_tigram.h"
#include "settings/sections/settings_shortcuts.h"
#include "makugram/makugram_lang.h"
#include "plugins/settings_plugins.h"

#include "lang_auto.h"
#include "ayu/ui/settings/settings_appearance.h"
#include "ayu/ui/settings/settings_ayu.h"
#include "ayu/ui/settings/settings_chats.h"
#include "ayu/ui/settings/settings_filters.h"
#include "ayu/ui/settings/settings_general.h"
#include "ayu/ui/settings/settings_other.h"
#include "ayu/ui/ayu_logo.h"
#include "ayu/ayu_settings.h"
#include "core/version.h"
#include "data/data_chat_participant_status.h"
#include "settings/sections/settings_main.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "ui/painter.h"
#include "window/window_session_controller.h"
#include "window/window_session_controller_link_info.h"

#include "styles/style_ayu_settings.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QDesktopServices>

namespace Settings {

using namespace Builder;

namespace {

void BuildLogo(SectionBuilder &builder) {
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto logo = object_ptr<Ui::RpWidget>(ctx.container);
		const auto logoRaw = logo.data();
		logoRaw->resize(
			st::settingsCloudPasswordIconSize,
			st::settingsCloudPasswordIconSize);
		logoRaw->setNaturalWidth(st::settingsCloudPasswordIconSize);
		logoRaw->paintRequest(
		) | rpl::on_next([=] {
			auto p = QPainter(logoRaw);
			const auto image = AyuAssets::currentAppLogoPad();
			if (!image.isNull()) {
				const auto size = st::settingsCloudPasswordIconSize;
				const auto scaled = image.scaled(
					size * style::DevicePixelRatio(),
					size * style::DevicePixelRatio(),
					Qt::KeepAspectRatio,
					Qt::SmoothTransformation);
				p.drawImage(QRect(0, 0, size, size), scaled);
			}
		}, logoRaw->lifetime());
		return { .widget = std::move(logo), .align = style::al_top };
	});
}

void BuildVersionInfo(SectionBuilder &builder) {
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		return {
			.widget = object_ptr<Ui::FlatLabel>(
				ctx.container,
				rpl::single(
					u"TiGram Desktop v"_q
						+ QString::fromLatin1(AppVersionStr)),
				st::boxTitle),
			.align = style::al_top,
		};
	});

	builder.addSkip();

	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		return {
			.widget = object_ptr<Ui::FlatLabel>(
				ctx.container,
				tr::ayu_SettingsDescription(),
				st::centeredBoxLabel),
			.align = style::al_top,
		};
	});
}

void BuildCategories(SectionBuilder &builder) {
	namespace Tr = MakuGram::Tr;
	builder.addSkip();
	builder.addSkip();
	builder.addDivider();
	builder.addSkip();

	// Block 1: Кастомизация
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Кастомизация"), u"Customization"_q));
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Оформление и снег"), u"Appearance & Snow"_q),
		.targetSection = AyuAppearance::Id(),
		.icon = { &st::menuIconPalette },
	});
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Список чатов и плитки"), u"Chat List & Tiles"_q),
		.targetSection = TiGramChatList::Id(),
		.icon = { &st::menuIconChatBubble },
	});
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Верхняя панель"), u"Top Bar"_q),
		.targetSection = TiGramTopBar::Id(),
		.icon = { &st::menuIconShowAll },
	});
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Боковая панель"), u"Left Sidebar"_q),
		.targetSection = TiGramSidebar::Id(),
		.icon = { &st::menuIconManage },
	});
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Живые обои"), u"Live Wallpapers"_q),
		.targetSection = TiGramWallpapers::Id(),
		.icon = { &st::menuIconPhoto },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryChats(),
		.targetSection = AyuChats::Id(),
		.icon = { &st::menuIconChatBubble },
	});

	builder.addSkip();
	builder.addDivider();
	builder.addSkip();

	// Block 2: Прочие
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Прочие"), u"General & Other"_q));
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Режим призрака и приватность"), u"Ghost Mode & Privacy"_q),
		.targetSection = AyuGhost::Id(),
		.icon = { &st::menuIconGroupReactions },
	});
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Фильтры и спам"), u"Filters & Spam"_q),
		.targetSection = AyuFilters::Id(),
		.icon = { &st::menuIconTagFilter },
	});
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Модерация и профиль"), u"Moderation & Profile"_q),
		.targetSection = TiGramModeration::Id(),
		.icon = { &st::menuIconAdmin },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryGeneral(),
		.targetSection = AyuGeneral::Id(),
		.icon = { &st::menuIconShowAll },
	});
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Медиа и уведомления"), u"Media & Notifications"_q),
		.targetSection = TiGramMediaNotify::Id(),
		.icon = { &st::menuIconNotifications },
	});
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Плагины"), u"Plugins"_q),
		.targetSection = Settings::PluginsId(),
		.icon = { &st::menuIconManage },
	});
	builder.addSectionButton({
		.title = tr::ayu_CategoryOther(),
		.targetSection = AyuOther::Id(),
		.icon = { &st::menuIconFave },
	});

	builder.addSkip();
	builder.addDivider();
	builder.addSkip();

	// Block 3: Дополнительно
	builder.addSubsectionTitle(Tr::Value(QString::fromUtf8("Дополнительно"), u"Additional"_q));
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Разработчики"), u"Developers"_q),
		.targetSection = TiGramDevelopers::Id(),
		.icon = { &st::menuIconInfo },
	});
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Ссылки"), u"Links"_q),
		.targetSection = TiGramLinks::Id(),
		.icon = { &st::menuIconLink },
	});
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Горячие клавиши"), u"Keyboard Shortcuts"_q),
		.targetSection = ShortcutsId(),
		.icon = { &st::menuIconShortcut },
	});
	builder.addSectionButton({
		.title = Tr::Value(QString::fromUtf8("Для опытных"), u"Advanced (API)"_q),
		.targetSection = TiGramAdvanced::Id(),
		.icon = { &st::menuIconManage },
	});
}

const auto kMeta = BuildHelper({
	.id = AyuMain::Id(),
	.parentId = MainId(),
	.title = &tr::ayu_AyuPreferences,
	.icon = &st::menuIconPremium,
}, [](SectionBuilder &builder) {
	BuildLogo(builder);
	builder.addSkip();
	BuildVersionInfo(builder);
	BuildCategories(builder);
	builder.addSkip();
});

} // namespace

rpl::producer<QString> AyuMain::title() {
	return rpl::single(QString());
}

AyuMain::AyuMain(
		QWidget *parent,
		not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

void AyuMain::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

Type AyuMainId() {
	return AyuMain::Id();
}

} // namespace Settings
