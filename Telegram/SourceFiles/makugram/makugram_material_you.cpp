/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#include "makugram/makugram_material_you.h"

#include "ayu/ayu_settings.h"
#include "ayu/ayu_ui_settings.h"
#include "makugram/makugram_settings.h"
#include "rpl/lifetime.h"
#include "ui/material_you_state.h"
#include "window/themes/window_theme.h"

#include "styles/style_window.h"

#include <QtCore/QLibrary>
#include <QtCore/QString>
#include <QtCore/QTimer>
#include <QtWidgets/QApplication>
#include <algorithm>

#ifdef Q_OS_WIN
#include <windows.h>
#endif // Q_OS_WIN

namespace MakuGram::MaterialYou {
namespace {

rpl::lifetime gLifetime;
bool gApplying = false;

QColor Tonal(const QColor &seed, float saturationScale, float lightness) {
	float h = 0.0f, s = 0.0f, l = 0.0f, a = 1.0f;
	seed.getHslF(&h, &s, &l, &a);
	if (h < 0.0f) {
		h = 0.72f; // lavender fallback for neutral grays
	}
	return QColor::fromHslF(
		h,
		std::clamp(s * saturationScale, 0.0f, 1.0f),
		std::clamp(lightness, 0.0f, 1.0f));
}

QString Hex(const QColor &c) {
	return c.name(QColor::HexRgb);
}

QString HexAlpha(const QColor &c, int alpha) {
	return QStringLiteral("#%1%2%3%4")
		.arg(c.red(), 2, 16, QLatin1Char('0'))
		.arg(c.green(), 2, 16, QLatin1Char('0'))
		.arg(c.blue(), 2, 16, QLatin1Char('0'))
		.arg(std::clamp(alpha, 0, 255), 2, 16, QLatin1Char('0'));
}

QColor ActiveSeed() {
	auto &settings = Settings::instance();
	if (settings.materialYouUseSystemAccent()) {
		return SystemAccentColor();
	}
	const auto c = settings.materialYouAccentColor();
	return c.isValid() ? c : QColor(0x67, 0x50, 0xA4);
}

} // namespace

bool IsMaterialYou() {
	return Settings::instance().uiStyle() == UiStyle::MaterialYou;
}

QColor SystemAccentColor() {
	const QColor fallback(0x67, 0x50, 0xA4);
#ifdef Q_OS_WIN
	using DwmGetColorizationColorFn = HRESULT(WINAPI *)(DWORD*, BOOL*);
	QLibrary dwm(u"dwmapi"_q);
	if (const auto fn = reinterpret_cast<DwmGetColorizationColorFn>(
			dwm.resolve("DwmGetColorizationColor"))) {
		DWORD color = 0;
		BOOL opaque = FALSE;
		if (SUCCEEDED(fn(&color, &opaque))) {
			const auto r = int((color >> 16) & 0xFF);
			const auto g = int((color >> 8) & 0xFF);
			const auto b = int(color & 0xFF);
			const QColor parsed(r, g, b);
			if (parsed.isValid()) {
				return parsed;
			}
		}
	}
#endif // Q_OS_WIN
	return fallback;
}

QByteArray GenerateMaterialYouPalette(const QColor &seed, bool dark) {
	const auto baseSeed = seed.isValid() ? seed : QColor(0x67, 0x50, 0xA4);

	const auto surface = dark ? Tonal(baseSeed, 0.14f, 0.08f) : Tonal(baseSeed, 0.22f, 0.98f);
	const auto containerLow = dark ? Tonal(baseSeed, 0.15f, 0.11f) : Tonal(baseSeed, 0.26f, 0.95f);
	const auto containerHigh = dark ? Tonal(baseSeed, 0.18f, 0.16f) : Tonal(baseSeed, 0.30f, 0.91f);
	const auto containerHighest = dark ? Tonal(baseSeed, 0.20f, 0.21f) : Tonal(baseSeed, 0.32f, 0.87f);
	const auto primary = dark ? Tonal(baseSeed, 0.72f, 0.62f) : Tonal(baseSeed, 0.72f, 0.42f);
	const auto primaryOver = dark ? Tonal(baseSeed, 0.78f, 0.68f) : Tonal(baseSeed, 0.78f, 0.36f);
	const auto primaryContainer = dark ? Tonal(baseSeed, 0.46f, 0.26f) : Tonal(baseSeed, 0.65f, 0.86f);
	const auto secondaryContainer = dark ? Tonal(baseSeed, 0.30f, 0.23f) : Tonal(baseSeed, 0.45f, 0.89f);
	const auto onSurface = dark ? Tonal(baseSeed, 0.10f, 0.92f) : Tonal(baseSeed, 0.14f, 0.12f);
	const auto onSurfaceVariant = dark ? Tonal(baseSeed, 0.12f, 0.70f) : Tonal(baseSeed, 0.14f, 0.40f);
	const auto onPrimary = QColor(0xFF, 0xFF, 0xFF);
	const auto mutedBadgeBg = dark ? Tonal(baseSeed, 0.18f, 0.32f) : Tonal(baseSeed, 0.18f, 0.72f);
	const auto onContainer = dark ? Tonal(baseSeed, 0.55f, 0.92f) : Tonal(baseSeed, 0.55f, 0.16f);
	const auto outBg = dark ? Tonal(baseSeed, 0.42f, 0.24f) : Tonal(baseSeed, 0.60f, 0.88f);
	const auto outBgSel = dark ? Tonal(baseSeed, 0.48f, 0.30f) : Tonal(baseSeed, 0.65f, 0.80f);
	const auto shadow = dark ? QColor(0, 0, 0) : Tonal(baseSeed, 0.20f, 0.10f);

	QStringList lines;
	auto set = [&](const char *key, const QString &val) {
		lines.push_back(QString::fromLatin1(key) + u": "_q + val + ';');
	};

	// Window & surfaces
	set("windowBg", Hex(surface));
	set("windowFg", Hex(onSurface));
	set("windowBgOver", Hex(containerHigh));
	set("windowBgRipple", Hex(containerHighest));
	set("windowSubTextFg", Hex(onSurfaceVariant));
	set("windowSubTextFgOver", Hex(onSurface));
	set("windowBoldFg", Hex(onSurface));
	set("windowBoldFgOver", Hex(onSurface));
	set("windowBgActive", Hex(primary));
	set("windowFgActive", Hex(onPrimary));
	set("windowActiveTextFg", Hex(primary));
	set("windowShadowFg", HexAlpha(shadow, dark ? 96 : 36));
	set("shadowFg", HexAlpha(shadow, dark ? 40 : 18));

	// Dialogs (pill-friendly tonal containers)
	set("dialogsBg", Hex(surface));
	set("dialogsBgOver", Hex(containerLow));
	set("dialogsBgRipple", Hex(containerHigh));
	set("dialogsBgActive", Hex(secondaryContainer));
	set("dialogsNameFg", Hex(onSurface));
	set("dialogsNameFgActive", Hex(onContainer));
	set("dialogsTextFg", Hex(onSurfaceVariant));
	set("dialogsTextFgActive", Hex(onContainer));
	set("dialogsDateFg", Hex(onSurfaceVariant));
	set("dialogsDateFgActive", Hex(onContainer));
	set("dialogsUnreadBg", Hex(primary));
	set("dialogsUnreadBgActive", Hex(primary));
	set("dialogsUnreadFg", Hex(onPrimary));
	set("dialogsUnreadFgOver", Hex(onPrimary));
	set("dialogsUnreadFgActive", Hex(onPrimary));
	set("dialogsUnreadBgMuted", Hex(mutedBadgeBg));
	set("dialogsUnreadBgMutedActive", Hex(mutedBadgeBg));

	// Left drawer, top bar, menus, boxes
	set("mainMenuBg", Hex(containerLow));
	set("mainMenuCoverBg", Hex(primaryContainer));
	set("mainMenuCoverFg", Hex(onContainer));
	set("topBarBg", Hex(surface));
	set("boxBg", Hex(containerLow));
	set("menuBg", Hex(containerLow));
	set("menuBgOver", Hex(containerHigh));
	set("menuBgRipple", Hex(containerHighest));

	// Composer & message bubbles
	set("historyComposeAreaBg", Hex(containerLow));
	set("historyComposeAreaFg", Hex(onSurface));
	set("msgInBg", Hex(containerLow));
	set("msgInBgSelected", Hex(containerHigh));
	set("msgOutBg", Hex(outBg));
	set("msgOutBgSelected", Hex(outBgSel));
	set("msgServiceBg", HexAlpha(containerHigh, 210));
	set("msgServiceFg", Hex(onSurface));

	// Buttons (visible Material 3 tonal pills)
	set("activeButtonBg", Hex(primary));
	set("activeButtonBgOver", Hex(primaryOver));
	set("activeButtonBgRipple", Hex(primaryOver));
	set("activeButtonFg", Hex(onPrimary));
	set("activeButtonFgOver", Hex(onPrimary));
	set("lightButtonBg", Hex(containerHigh));
	set("lightButtonBgOver", Hex(containerHighest));
	set("lightButtonBgRipple", Hex(primaryContainer));
	set("lightButtonFg", Hex(dark ? Tonal(baseSeed, 0.85f, 0.82f) : primary));
	set("lightButtonFgOver", Hex(onSurface));

	// Left folder sidebar (fixes sidebar resetting & dark unreadable badges)
	set("sideBarBg", Hex(containerLow));
	set("sideBarBgActive", Hex(secondaryContainer));
	set("sideBarBgRipple", Hex(containerHigh));
	set("sideBarTextFg", Hex(onSurfaceVariant));
	set("sideBarTextFgActive", Hex(dark ? Tonal(baseSeed, 0.82f, 0.80f) : primary));
	set("sideBarIconFg", Hex(onSurfaceVariant));
	set("sideBarIconFgActive", Hex(dark ? Tonal(baseSeed, 0.82f, 0.80f) : primary));
	set("sideBarBadgeBg", Hex(primary));
	set("sideBarBadgeBgActive", Hex(primary));
	set("sideBarBadgeBgMuted", Hex(mutedBadgeBg));
	set("sideBarBadgeBgMutedActive", Hex(mutedBadgeBg));
	set("sideBarBadgeFg", Hex(onPrimary));

	// Menu text & subtle separator (fixes thick bright white bar in PopupMenu)
	set("menuSeparatorFg", HexAlpha(onSurfaceVariant, dark ? 44 : 52));
	set("menuFg", Hex(onSurface));
	set("menuFgOver", Hex(onSurface));
	set("menuFgShortcut", Hex(onSurfaceVariant));
	set("menuFgShortcutOver", Hex(onSurface));

	// Title bar, inputs, dividers, checkboxes, menu icons
	set("titleBg", Hex(surface));
	set("titleBgActive", Hex(surface));
	set("titleButtonBg", Hex(surface));
	set("titleButtonBgActive", Hex(surface));
	set("titleButtonBgOver", Hex(containerHigh));
	set("titleButtonBgActiveOver", Hex(containerHigh));
	set("filterInputInactiveBg", Hex(containerHigh));
	set("filterInputActiveBg", Hex(containerHighest));
	set("filterInputBorderFg", Hex(primary));
	set("boxDividerBg", Hex(containerLow));
	set("boxDividerFg", HexAlpha(shadow, dark ? 40 : 18));
	set("checkboxFg", Hex(onSurfaceVariant));
	set("menuIconFg", Hex(onSurfaceVariant));
	set("menuIconFgOver", Hex(primary));
	set("dialogsMenuIconFg", Hex(onSurfaceVariant));
	set("dialogsMenuIconFgOver", Hex(primary));

	// Box titles, labels, placeholders, contacts, toasts (fixes invisible dark title text)
	set("boxTitleFg", Hex(onSurface));
	set("boxTitleAdditionalFg", Hex(onSurfaceVariant));
	set("boxTitleCloseFg", Hex(onSurfaceVariant));
	set("boxTitleCloseFgOver", Hex(onSurface));
	set("boxTextFg", Hex(onSurface));
	set("boxSearchBg", Hex(containerHigh));
	set("placeholderFg", Hex(onSurfaceVariant));
	set("placeholderFgActive", Hex(onSurface));
	set("contactsNameFg", Hex(onSurface));
	set("contactsStatusFg", Hex(onSurfaceVariant));
	set("contactsStatusFgOver", Hex(onSurface));
	set("menuFgDisabled", HexAlpha(onSurfaceVariant, 128));
	set("toastBg", HexAlpha(containerHighest, 240));
	set("toastFg", Hex(onSurface));

	return lines.join('\n').toUtf8();
}

void ApplyCurrentStyle() {
	if (gApplying) {
		return;
	}
	gApplying = true;
	const auto enabled = IsMaterialYou();
	Ui::SetMaterialYouEnabled(enabled);
	AyuUiSettings::setMaterialSwitches(enabled || AyuSettings::getInstance().materialSwitches());
	if (enabled) {
		const auto dark = Window::Theme::IsNightMode();
		const auto palette = GenerateMaterialYouPalette(ActiveSeed(), dark);
		if (Window::Theme::ApplyEditedPalette(palette)) {
			Window::Theme::KeepApplied();
		}
	} else {
		const auto dark = Window::Theme::IsNightMode();
		Window::Theme::ApplyDefaultWithPath(
			dark ? Window::Theme::NightThemePath() : QString());
		Window::Theme::KeepApplied();
	}
	for (auto *w : QApplication::allWidgets()) {
		w->update();
	}
	gApplying = false;
}

void Initialize() {
	static bool initialized = false;
	if (initialized) {
		return;
	}
	initialized = true;

	auto &settings = Settings::instance();
	settings.uiStyleChanges(
	) | rpl::on_next([](UiStyle) {
		ApplyCurrentStyle();
	}, gLifetime);

	settings.materialYouUseSystemAccentChanges(
	) | rpl::on_next([](bool) {
		if (IsMaterialYou()) {
			ApplyCurrentStyle();
		}
	}, gLifetime);

	settings.materialYouAccentColorChanges(
	) | rpl::on_next([](const QColor &) {
		if (IsMaterialYou()) {
			ApplyCurrentStyle();
		}
	}, gLifetime);

	Window::Theme::IsNightModeValue(
	) | rpl::skip(1) | rpl::on_next([](bool) {
		if (IsMaterialYou()) {
			ApplyCurrentStyle();
		}
	}, gLifetime);

	// Guard against Telegram theme sync resetting sideBarBg to default blue-grey.
	Window::Theme::Background()->updates(
	) | rpl::on_next([](const Window::Theme::BackgroundUpdate &update) {
		if (gApplying
			|| !IsMaterialYou()
			|| update.type != Window::Theme::BackgroundUpdate::Type::New) {
			return;
		}
		QTimer::singleShot(120, [] {
			if (gApplying || !IsMaterialYou()) {
				return;
			}
			const auto c = st::sideBarBg->c;
			if (c == QColor(0x29, 0x3a, 0x4c) || c == QColor(0x17, 0x21, 0x2b)) {
				ApplyCurrentStyle();
			}
		});
	}, gLifetime);

	if (IsMaterialYou()) {
		ApplyCurrentStyle();
	}
}

} // namespace MakuGram::MaterialYou
