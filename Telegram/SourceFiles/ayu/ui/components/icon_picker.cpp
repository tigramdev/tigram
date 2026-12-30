// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/components/icon_picker.h"

#include "ayu/ui/ayu_logo.h"
#include "ayu/ayu_settings.h"
#include "core/application.h"
#include "main/main_domain.h"
#include "tray.h"
#include "ui/painter.h"
#include "window/main_window.h"

#include "styles/style_ayu_styles.h"

#ifdef Q_OS_WIN
#include "ayu/utils/windows_utils.h"
#endif // Q_OS_WIN

namespace {

constexpr auto kSelectDuration = crl::time(200);
constexpr auto kLabelHeight = 22;

struct IconChoice {
	QString id;
	QString label;
};

std::vector<IconChoice> CurrentChoices() {
	std::vector<IconChoice> list = {
		{ AyuAssets::TIGRAM_ICON, u"TiGram"_q },
		{ AyuAssets::DEFAULT_ICON, u"AyuGram"_q },
		{ AyuAssets::TELEGRAM_ICON, u"Telegram"_q },
	};
	if (AyuAssets::hasCustomAppIcon()) {
		list.push_back({ AyuAssets::CUSTOM_ICON, QString::fromUtf8("Свой") });
	}
	return list;
}

[[nodiscard]] QString NormalizedIcon(const QString &name) {
	for (const auto &choice : CurrentChoices()) {
		if (choice.id == name) {
			return name;
		}
	}
	return AyuAssets::TIGRAM_ICON;
}

void ApplyIcon() {
#ifdef Q_OS_WIN
	AyuAssets::loadAppIco();
	reloadAppIconFromTaskBar();
#endif // Q_OS_WIN

	Window::OverrideApplicationIcon(AyuAssets::currentAppLogo());
	Core::App().refreshApplicationIcon();
	Core::App().tray().updateIconCounters();
	Core::App().domain().notifyUnreadBadgeChanged();
}

} // namespace

IconPicker::IconPicker(QWidget *parent)
: RpWidget(parent) {
	widthValue() | rpl::on_next([=](int w) {
		const auto iconSize = st::iconPickerIconSize;
		const auto contentSize = iconSize + st::iconPickerImagePadding * 2 + kLabelHeight;
		resize(w, contentSize);
	}, lifetime());
	AyuSettings::getInstance().appIconChanges() | rpl::on_next([=](const QString &) {
		_cachedIcons.clear();
		update();
	}, lifetime());
}

void IconPicker::drawIcon(
		QPainter &p,
		const QImage &icon,
		int x,
		int y,
		float strokeOpacity) {
	{
		auto hq = PainterHighQualityEnabler(p);
		p.save();
		p.setPen(QPen(st::boxDividerBg, 0));
		p.setBrush(QBrush(st::boxDividerBg));
		p.setOpacity(strokeOpacity);
		p.drawRoundedRect(
			x + st::iconPickerSelectedPadding,
			y + st::iconPickerSelectedPadding,
			st::iconPickerIconSize + st::iconPickerSelectedPadding * 2,
			st::iconPickerIconSize + st::iconPickerSelectedPadding * 2,
			st::iconPickerSelectedRounding,
			st::iconPickerSelectedRounding);
		p.restore();
	}

	const auto rect = QRect(
		x + st::iconPickerImagePadding,
		y + st::iconPickerImagePadding,
		st::iconPickerIconSize,
		st::iconPickerIconSize);
	p.drawImage(rect, icon);
}

int IconPicker::cellWidth() const {
	const auto count = std::max(1, int(CurrentChoices().size()));
	return width() / count;
}

void IconPicker::paintEvent(QPaintEvent *e) {
	auto p = QPainter(this);
	p.setFont(st::normalFont);

	const auto choices = CurrentChoices();
	const auto cell = cellWidth();
	const auto iconSize = st::iconPickerIconSize;
	const auto currentId = NormalizedIcon(AyuSettings::getInstance().appIcon());

	for (int i = 0; i < int(choices.size()); ++i) {
		const auto &choice = choices[i];
		const auto &iconName = choice.id;
		const auto previewImg = (iconName == AyuAssets::CUSTOM_ICON)
			? AyuAssets::loadPreview(iconName)
			: [&] {
				auto cached = _cachedIcons.find(iconName);
				if (cached == _cachedIcons.end()) {
					cached = _cachedIcons.emplace(
						iconName,
						AyuAssets::loadPreview(iconName)).first;
				}
				return cached->second;
			}();
		const auto isSelected = (iconName == currentId);
		auto opacity = 0.0f;
		if (iconName == _wasSelected) {
			opacity = 1.0f - _animation.value(1.0f);
		} else if (isSelected) {
			opacity = _wasSelected.isEmpty()
				? 1.0f
				: _animation.value(1.0f);
		}

		const auto x = i * cell + (cell - iconSize) / 2;
		const auto y = 0;

		drawIcon(p, previewImg, x, y, opacity);

		const auto labelRect = QRect(
			i * cell,
			y + iconSize + st::iconPickerImagePadding,
			cell,
			kLabelHeight);
		p.setPen(isSelected ? st::windowActiveTextFg : st::windowFg);
		p.drawText(labelRect, Qt::AlignHCenter | Qt::AlignVCenter, choice.label);
	}
}

void IconPicker::mousePressEvent(QMouseEvent *e) {
	auto &settings = AyuSettings::getInstance();
	const auto choices = CurrentChoices();
	const auto currentId = NormalizedIcon(settings.appIcon());
	auto changed = false;

	const auto cell = cellWidth();
	const auto iconSize = st::iconPickerIconSize;
	const auto hitHeight = iconSize + st::iconPickerImagePadding * 2 + kLabelHeight;

	for (int i = 0; i < int(choices.size()); ++i) {
		const auto tileX = i * cell;
		if (e->pos().x() >= tileX && e->pos().x() <= tileX + cell
			&& e->pos().y() >= 0 && e->pos().y() <= hitHeight) {
			const auto &iconName = choices[i].id;
			if (currentId != iconName) {
				_wasSelected = currentId;
				_animation.start(
					[=] { update(); },
					0.0,
					1.0,
					kSelectDuration,
					anim::easeOutCubic);

				settings.setAppIcon(iconName);
				changed = true;
				break;
			}
		}
	}

	if (changed) {
		ApplyIcon();
		repaint();
	}
}
