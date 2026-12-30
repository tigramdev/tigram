/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#include "plugins/settings_plugins.h"

#include "apiwrap.h"
#include "chat_helpers/stickers_lottie.h"
#include "core/file_utilities.h"
#include "data/data_document.h"
#include "data/data_document_media.h"
#include "data/data_file_origin.h"
#include "data/data_session.h"
#include "data/stickers/data_stickers_set.h"
#include "history/view/media/history_view_sticker_player.h"
#include "main/main_session.h"
#include "makugram/makugram_lang.h"
#include "plugins/plugins_manager.h"
#include "plugins/plugins_ui.h"
#include "settings/sections/settings_main.h"
#include "settings/settings_common_session.h"
#include "ui/boxes/confirm_box.h"
#include "ui/painter.h"
#include "ui/toast/toast.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/widgets/popup_menu.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"

#include "styles/style_chat_helpers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"

#include <QtCore/QFile>
#include <QtCore/QHash>
#include <QtCore/QSettings>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainterPath>
#include <QtGui/QPixmap>
#include <algorithm>
#include <memory>
#include <vector>

namespace Plugins {
void ShowEditPluginBox(
	not_null<Window::SessionController*> controller,
	const PluginInfo &info);
void SharePluginFile(
	not_null<Window::SessionController*> controller,
	const PluginInfo &info);
} // namespace Plugins

namespace Settings {
namespace {

using namespace MakuGram;

QHash<QString, QPixmap> gPluginPixmapCache;
QHash<QString, DocumentData*> gPluginStickerDocCache;

[[nodiscard]] QPixmap CachedPluginPixmap(const QString &path) {
	if (path.isEmpty() || !QFile::exists(path)) {
		return {};
	}
	if (const auto it = gPluginPixmapCache.find(path); it != gPluginPixmapCache.end()) {
		return it.value();
	}
	QPixmap pm(path);
	if (!pm.isNull()) {
		gPluginPixmapCache.insert(path, pm);
	}
	return pm;
}

bool gViewModeLoaded = false;
int gViewMode = 0;
rpl::event_stream<int> gViewModeChanges;

void EnsureViewModeLoaded() {
	if (gViewModeLoaded) {
		return;
	}
	gViewModeLoaded = true;
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	gViewMode = std::clamp(s.value(u"pluginsViewMode"_q, 0).toInt(), 0, 1);
}

[[nodiscard]] bool PluginHasSettings(const QString &pluginId) {
	return !Plugins::Manager::instance().pluginSettings(pluginId).empty();
}

void ShowPluginContextMenu(
		not_null<QWidget*> parent,
		not_null<Window::SessionController*> controller,
		const Plugins::PluginInfo &info,
		bool hasSettings,
		const QPoint &globalPos) {
	const auto menu = Ui::CreateChild<Ui::PopupMenu>(parent, st::popupMenuWithIcons);
	menu->addAction(
		Tr::Get(QString::fromUtf8("О плагине"), u"About plugin"_q),
		[=] { Plugins::ShowPluginInfoBox(controller, info); },
		&st::menuIconInfo);
	if (hasSettings) {
		menu->addAction(
			Tr::Get(QString::fromUtf8("Настройки"), u"Settings"_q),
			[=] { Plugins::ShowPluginSettingsBox(controller, info.id, info.name); },
			&st::menuIconSettings);
	}
	menu->addAction(
		Tr::Get(QString::fromUtf8("Редактировать плагин"), u"Edit Plugin"_q),
		[=] { Plugins::ShowEditPluginBox(controller, info); },
		&st::menuIconEdit);
	menu->addAction(
		Tr::Get(QString::fromUtf8("Поделиться плагином"), u"Share Plugin"_q),
		[=] { Plugins::SharePluginFile(controller, info); },
		&st::menuIconShare);
	menu->addAction(
		Tr::Get(QString::fromUtf8("Открыть файл плагина"), u"Open Plugin File"_q),
		[=] { File::Launch(info.filePath); },
		&st::menuIconShowInFolder);
	menu->addAction(
		Tr::Get(QString::fromUtf8("Показать в папке"), u"Show in Folder"_q),
		[=] { File::ShowInFolder(info.filePath); },
		&st::menuIconShowInFolder);
	menu->addAction(
		Tr::Get(QString::fromUtf8("Логи"), u"Logs"_q),
		[=] { Plugins::ShowPluginLogsBox(controller, info.id, info.name); },
		&st::menuIconInfo);
	menu->addAction(
		Tr::Get(QString::fromUtf8("Удалить"), u"Delete"_q),
		[=] {
			controller->show(Ui::MakeConfirmBox({
				.text = rpl::single(Tr::Get(
					QString::fromUtf8("Удалить плагин «%1»?"),
					u"Delete plugin \"%1\"?"_q).arg(info.name)),
				.confirmed = [=](Fn<void()> &&close) {
					Plugins::Manager::instance().deletePlugin(info.id);
					close();
				},
			}));
		},
		&st::menuIconDelete);
	menu->setDestroyedCallback([=] { menu->deleteLater(); });
	menu->popup(globalPos);
}

void PaintSwitch(QPainter &p, const QRectF &sw, bool on) {
	p.setPen(Qt::NoPen);
	p.setBrush(on ? st::windowBgActive : st::windowBgRipple);
	p.drawRoundedRect(sw, sw.height() / 2.0, sw.height() / 2.0);
	const auto pad = style::ConvertScale(3);
	const auto knobSz = sw.height() - pad * 2.0;
	const auto knobX = on ? (sw.right() - knobSz - pad) : (sw.left() + pad);
	p.setBrush(QColor(255, 255, 255));
	p.drawEllipse(QRectF(knobX, sw.top() + pad, knobSz, knobSz));
}

class PluginListRow final : public Ui::RpWidget {
public:
	PluginListRow(
		QWidget *parent,
		not_null<Window::SessionController*> controller,
		Plugins::PluginInfo info,
		bool hasSettings)
	: Ui::RpWidget(parent)
	, _controller(controller)
	, _info(std::move(info))
	, _hasSettings(hasSettings) {
		setMouseTracking(true);
		setCursor(style::cur_pointer);
	}

	int resizeGetHeight(int) override {
		return style::ConvertScale(56);
	}

protected:
	void paintEvent(QPaintEvent *) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto r = rect();
		if (_hovered) {
			p.setPen(Qt::NoPen);
			p.setBrush(st::windowBgOver);
			p.drawRoundedRect(
				r.adjusted(style::ConvertScale(8), 2, -style::ConvertScale(8), -2),
				style::ConvertScale(10),
				style::ConvertScale(10));
		}

		auto textLeft = style::ConvertScale(20);
		if (_hasSettings) {
			const auto gr = gearRect();
			if (_hoverGear) {
				p.setPen(Qt::NoPen);
				auto bg = st::windowActiveTextFg->c;
				bg.setAlpha(35);
				p.setBrush(bg);
				p.drawRoundedRect(gr, style::ConvertScale(8), style::ConvertScale(8));
			}
			st::menuIconSettings.paintInCenter(
				p,
				gr,
				_hoverGear ? st::windowActiveTextFg->c : st::menuIconFg->c);
			textLeft = gr.right() + style::ConvertScale(8);
		}

		const auto sw = switchRect();
		const auto shr = shareRect();
		const auto edr = editRect();
		const auto textRight = edr.left() - style::ConvertScale(8);
		const auto textW = std::max(40, textRight - textLeft);

		p.setFont(st::semiboldFont);
		p.setPen(st::windowBoldFg);
		p.drawText(
			QRect(textLeft, style::ConvertScale(9), textW, st::semiboldFont->height),
			Qt::AlignLeft | Qt::AlignVCenter,
			st::semiboldFont->elided(_info.name, textW));

		auto sub = QStringLiteral("v%1").arg(_info.version);
		if (!_info.author.isEmpty()) sub += u" • "_q + _info.author;
		if (!_info.error.isEmpty()) sub += u" [ERROR]"_q;
		p.setFont(st::normalFont);
		p.setPen(_info.error.isEmpty() ? st::windowSubTextFg : st::attentionButtonFg);
		p.drawText(
			QRect(textLeft, style::ConvertScale(11) + st::semiboldFont->height, textW, st::normalFont->height),
			Qt::AlignLeft | Qt::AlignVCenter,
			st::normalFont->elided(sub, textW));

		if (_hoverEdit) {
			p.setPen(Qt::NoPen);
			auto bg = st::windowActiveTextFg->c;
			bg.setAlpha(35);
			p.setBrush(bg);
			p.drawRoundedRect(edr, style::ConvertScale(8), style::ConvertScale(8));
		}
		st::menuIconEdit.paintInCenter(
			p,
			edr,
			_hoverEdit ? st::windowActiveTextFg->c : st::menuIconFg->c);

		if (_hoverShare) {
			p.setPen(Qt::NoPen);
			auto bg = st::windowActiveTextFg->c;
			bg.setAlpha(35);
			p.setBrush(bg);
			p.drawRoundedRect(shr, style::ConvertScale(8), style::ConvertScale(8));
		}
		st::menuIconShare.paintInCenter(
			p,
			shr,
			_hoverShare ? st::windowActiveTextFg->c : st::menuIconFg->c);

		PaintSwitch(p, sw, _info.enabled);
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		const auto pos = e->pos();
		const auto h = true;
		const auto hg = _hasSettings && gearRect().contains(pos);
		const auto he = editRect().contains(pos);
		const auto hs = shareRect().contains(pos);
		if (h != _hovered || hg != _hoverGear || he != _hoverEdit || hs != _hoverShare) {
			_hovered = h;
			_hoverGear = hg;
			_hoverEdit = he;
			_hoverShare = hs;
			update();
		}
	}

	void leaveEventHook(QEvent *) override {
		if (_hovered || _hoverGear || _hoverEdit || _hoverShare) {
			_hovered = false;
			_hoverGear = false;
			_hoverEdit = false;
			_hoverShare = false;
			update();
		}
	}

	void mousePressEvent(QMouseEvent *e) override {
		if (e->button() == Qt::RightButton) {
			ShowPluginContextMenu(this, _controller, _info, _hasSettings, e->globalPosition().toPoint());
			return;
		}
		if (e->button() != Qt::LeftButton) return;
		const auto pos = e->pos();
		if (_hasSettings && gearRect().contains(pos)) {
			Plugins::ShowPluginSettingsBox(_controller, _info.id, _info.name);
		} else if (editRect().contains(pos)) {
			Plugins::ShowEditPluginBox(_controller, _info);
		} else if (shareRect().contains(pos)) {
			Plugins::SharePluginFile(_controller, _info);
		} else if (switchRect().adjusted(-6, -6, 6, 6).contains(pos)) {
			Plugins::Manager::instance().setPluginEnabled(_info.id, !_info.enabled);
		} else {
			Plugins::ShowPluginInfoBox(_controller, _info);
		}
	}

private:
	[[nodiscard]] QRect gearRect() const {
		const auto sz = style::ConvertScale(32);
		return QRect(style::ConvertScale(14), (height() - sz) / 2, sz, sz);
	}

	[[nodiscard]] QRect shareRect() const {
		const auto sz = style::ConvertScale(28);
		const auto sw = switchRect();
		return QRect(int(sw.left()) - sz - style::ConvertScale(8), (height() - sz) / 2, sz, sz);
	}

	[[nodiscard]] QRect editRect() const {
		const auto sz = style::ConvertScale(28);
		const auto sr = shareRect();
		return QRect(sr.left() - sz - style::ConvertScale(4), (height() - sz) / 2, sz, sz);
	}

	[[nodiscard]] QRectF switchRect() const {
		const auto sw = style::ConvertScale(36);
		const auto sh = style::ConvertScale(20);
		return QRectF(width() - sw - style::ConvertScale(20), (height() - sh) / 2.0, sw, sh);
	}

	not_null<Window::SessionController*> _controller;
	Plugins::PluginInfo _info;
	bool _hasSettings = false;
	bool _hovered = false;
	bool _hoverGear = false;
	bool _hoverEdit = false;
	bool _hoverShare = false;
};

class PluginCardsWidget final : public Ui::RpWidget {
public:
	PluginCardsWidget(
		QWidget *parent,
		not_null<Window::SessionController*> controller,
		std::vector<Plugins::PluginInfo> items)
	: Ui::RpWidget(parent)
	, _controller(controller)
	, _items(std::move(items)) {
		setMouseTracking(true);
		setCursor(style::cur_pointer);
		_hasSettings.reserve(_items.size());
		_icons.resize(_items.size());
		for (size_t i = 0; i < _items.size(); ++i) {
			const auto &it = _items[i];
			_hasSettings.push_back(PluginHasSettings(it.id));
			if (!it.icon.isEmpty()) {
				loadIconFor(i, it.icon);
			}
		}
	}

	int resizeGetHeight(int newWidth) override {
		const auto pad = style::ConvertScale(16);
		const auto gap = style::ConvertScale(10);
		const auto cardH = style::ConvertScale(136);
		const auto cardW = std::max(style::ConvertScale(120), (newWidth - pad * 2 - gap) / 2);
		_rects.clear();
		_rects.reserve(_items.size());
		for (size_t i = 0; i < _items.size(); ++i) {
			const auto col = int(i % 2);
			const auto row = int(i / 2);
			_rects.push_back(QRect(pad + col * (cardW + gap), style::ConvertScale(6) + row * (cardH + gap), cardW, cardH));
		}
		const auto rows = (int(_items.size()) + 1) / 2;
		return std::max(style::ConvertScale(20), rows * (cardH + gap) + style::ConvertScale(12));
	}

protected:
	void paintEvent(QPaintEvent *) override {
		auto p = QPainter(this);
		auto hq = PainterHighQualityEnabler(p);
		const auto iconSz = style::ConvertScale(26);
		for (int i = 0; i < int(_items.size()) && i < int(_rects.size()); ++i) {
			const auto &info = _items[i];
			const auto &card = _rects[i];
			const auto hasSet = _hasSettings[i];
			const auto hov = (i == _hovered);

			auto bg = st::windowBgOver->c;
			if (hov) {
				bg = st::windowActiveTextFg->c;
				bg.setAlpha(20);
			}
			p.setBrush(bg);
			p.setPen(QPen(hov ? st::windowActiveTextFg->c : st::windowBgRipple->c, hov ? 1.5 : 1.0));
			p.drawRoundedRect(card, style::ConvertScale(12), style::ConvertScale(12));

			const auto innerPad = style::ConvertScale(12);
			const auto sw = cardSwitchRect(card);
			auto titleLeft = card.x() + innerPad;

			if (cardHasVisibleIcon(i)) {
				const auto ir = QRect(card.x() + style::ConvertScale(10), card.y() + style::ConvertScale(9), iconSz, iconSz);
				const auto &ic = _icons[i];
				if (ic.player && ic.player->ready()) {
					const auto frame = ic.player->frame(
						QSize(iconSz, iconSz),
						QColor(0, 0, 0, 0),
						false,
						crl::now(),
						false);
					if (!frame.image.isNull()) {
						p.save();
						QPainterPath clip;
						clip.addRoundedRect(QRectF(ir), style::ConvertScale(6), style::ConvertScale(6));
						p.setClipPath(clip);
						p.drawImage(ir, frame.image);
						p.restore();
						ic.player->markFrameShown();
					}
				} else if (!ic.pixmap.isNull()) {
					p.save();
					QPainterPath clip;
					clip.addRoundedRect(QRectF(ir), style::ConvertScale(6), style::ConvertScale(6));
					p.setClipPath(clip);
					p.drawPixmap(ir, ic.pixmap.scaled(ir.size(), Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation));
					p.restore();
				} else if (!ic.emoji.isEmpty()) {
					p.setPen(st::windowBoldFg);
					p.setFont(st::semiboldFont);
					p.drawText(ir, Qt::AlignCenter, ic.emoji);
				}
				titleLeft = ir.right() + style::ConvertScale(6);
			}

			if (hasSet) {
				const auto gr = cardGearRect(i, card);
				if (i == _hovered && _hoverGear) {
					p.setPen(Qt::NoPen);
					auto gb = st::windowActiveTextFg->c;
					gb.setAlpha(35);
					p.setBrush(gb);
					p.drawRoundedRect(gr, style::ConvertScale(6), style::ConvertScale(6));
				}
				st::menuIconSettings.paintInCenter(
					p,
					gr,
					(i == _hovered && _hoverGear) ? st::windowActiveTextFg->c : st::menuIconFg->c);
				titleLeft = gr.right() + style::ConvertScale(5);
			}

			const auto titleW = std::max(24, int(sw.left()) - titleLeft - style::ConvertScale(6));
			p.setFont(st::semiboldFont);
			p.setPen(st::windowBoldFg);
			p.drawText(
				QRect(titleLeft, card.y() + style::ConvertScale(10), titleW, style::ConvertScale(26)),
				Qt::AlignLeft | Qt::AlignVCenter,
				st::semiboldFont->elided(info.name, titleW));

			PaintSwitch(p, sw, info.enabled);

			auto meta = QStringLiteral("v%1").arg(info.version);
			if (!info.author.isEmpty()) meta += u" • "_q + info.author;
			p.setFont(st::normalFont);
			p.setPen(st::windowSubTextFg);
			const auto metaTop = card.y() + style::ConvertScale(40);
			const auto fullW = card.width() - innerPad * 2;
			p.drawText(
				QRect(card.x() + innerPad, metaTop, fullW, st::normalFont->height),
				Qt::AlignLeft | Qt::AlignVCenter,
				st::normalFont->elided(meta, fullW));

			const auto descTop = metaTop + st::normalFont->height + style::ConvertScale(6);
			const auto actionH = style::ConvertScale(28);
			const auto descH = std::max(16, card.bottom() - descTop - actionH - style::ConvertScale(8));
			const auto descText = !info.error.isEmpty()
				? info.error
				: (info.description.trimmed().isEmpty()
					? Tr::Get(QString::fromUtf8("Нажмите для подробностей"), u"Click for details"_q)
					: info.description.trimmed());
			p.setPen(!info.error.isEmpty() ? st::attentionButtonFg : st::windowSubTextFg);
			p.drawText(
				QRect(card.x() + innerPad, descTop, fullW, descH),
				Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap,
				descText);

			const auto edr = cardEditRect(card);
			const auto shr = cardShareRect(card);
			if (i == _hovered && _hoverEdit) {
				p.setPen(Qt::NoPen);
				auto gb = st::windowActiveTextFg->c;
				gb.setAlpha(35);
				p.setBrush(gb);
				p.drawRoundedRect(edr, style::ConvertScale(6), style::ConvertScale(6));
			}
			st::menuIconEdit.paintInCenter(
				p,
				edr,
				(i == _hovered && _hoverEdit) ? st::windowActiveTextFg->c : st::menuIconFg->c);
			if (i == _hovered && _hoverShare) {
				p.setPen(Qt::NoPen);
				auto gb = st::windowActiveTextFg->c;
				gb.setAlpha(35);
				p.setBrush(gb);
				p.drawRoundedRect(shr, style::ConvertScale(6), style::ConvertScale(6));
			}
			st::menuIconShare.paintInCenter(
				p,
				shr,
				(i == _hovered && _hoverShare) ? st::windowActiveTextFg->c : st::menuIconFg->c);
		}
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		const auto pos = e->pos();
		int h = -1;
		bool hg = false, he = false, hs = false;
		for (int i = 0; i < int(_rects.size()); ++i) {
			if (_rects[i].contains(pos)) {
				h = i;
				hg = _hasSettings[i] && cardGearRect(i, _rects[i]).contains(pos);
				he = cardEditRect(_rects[i]).contains(pos);
				hs = cardShareRect(_rects[i]).contains(pos);
				break;
			}
		}
		if (h != _hovered || hg != _hoverGear || he != _hoverEdit || hs != _hoverShare) {
			_hovered = h;
			_hoverGear = hg;
			_hoverEdit = he;
			_hoverShare = hs;
			update();
		}
	}

	void leaveEventHook(QEvent *) override {
		if (_hovered != -1 || _hoverGear || _hoverEdit || _hoverShare) {
			_hovered = -1;
			_hoverGear = false;
			_hoverEdit = false;
			_hoverShare = false;
			update();
		}
	}

	void mousePressEvent(QMouseEvent *e) override {
		const auto pos = e->pos();
		int idx = -1;
		for (int i = 0; i < int(_rects.size()); ++i) {
			if (_rects[i].contains(pos)) {
				idx = i;
				break;
			}
		}
		if (idx < 0) return;
		const auto &info = _items[idx];
		const auto hasSet = _hasSettings[idx];
		if (e->button() == Qt::RightButton) {
			ShowPluginContextMenu(this, _controller, info, hasSet, e->globalPosition().toPoint());
			return;
		}
		if (e->button() != Qt::LeftButton) return;
		if (hasSet && cardGearRect(idx, _rects[idx]).contains(pos)) {
			Plugins::ShowPluginSettingsBox(_controller, info.id, info.name);
		} else if (cardEditRect(_rects[idx]).contains(pos)) {
			Plugins::ShowEditPluginBox(_controller, info);
		} else if (cardShareRect(_rects[idx]).contains(pos)) {
			Plugins::SharePluginFile(_controller, info);
		} else if (cardSwitchRect(_rects[idx]).adjusted(-6, -6, 6, 6).contains(pos)) {
			Plugins::Manager::instance().setPluginEnabled(info.id, !info.enabled);
		} else {
			Plugins::ShowPluginInfoBox(_controller, info);
		}
	}

private:
	struct CardIcon {
		QPixmap pixmap;
		QString emoji;
		std::shared_ptr<Data::DocumentMedia> media;
		std::unique_ptr<HistoryView::StickerPlayer> player;
	};

	[[nodiscard]] bool cardHasVisibleIcon(int idx) const {
		if (idx < 0 || idx >= int(_items.size())) return false;
		return !_items[idx].icon.trimmed().isEmpty();
	}

	void loadIconFor(size_t idx, const QString &iconSpec) {
		const auto parts = iconSpec.split('/');
		if (parts.size() == 2 && !QFile::exists(iconSpec)) {
			const auto session = &_controller->session();
			const auto iconSz = style::ConvertScale(26);
			const auto weak = QPointer<PluginCardsWidget>(this);
			const auto attachDoc = [=](DocumentData *doc) {
				if (!weak || idx >= _icons.size() || !doc || !doc->sticker()) return;
				const auto media = doc->createMediaView();
				media->checkStickerLarge();
				_icons[idx].media = media;
				const auto initPlayer = [=] {
					if (!weak || idx >= _icons.size()) return;
					const auto sticker = doc->sticker();
					if (!sticker) return;
					if (sticker->isLottie()) {
						_icons[idx].player = std::make_unique<HistoryView::LottiePlayer>(
							ChatHelpers::LottiePlayerFromDocument(
								media.get(),
								ChatHelpers::StickerLottieSize::StickerSet,
								QSize(iconSz, iconSz),
								Lottie::Quality::Default));
					} else if (sticker->isWebm()) {
						_icons[idx].player = std::make_unique<HistoryView::WebmPlayer>(
							media->owner()->location(),
							media->bytes(),
							QSize(iconSz, iconSz));
					} else {
						_icons[idx].player = std::make_unique<HistoryView::StaticStickerPlayer>(
							media->owner()->location(),
							media->bytes(),
							QSize(iconSz, iconSz));
					}
					_icons[idx].player->setRepaintCallback([=] {
						if (weak) weak->update();
					});
					weak->update();
				};
				if (media->loaded()) {
					initPlayer();
				} else {
					rpl::single() | rpl::then(
						session->downloaderTaskFinished()
					) | rpl::filter([=] {
						return media->loaded();
					}) | rpl::take(1) | rpl::on_next(initPlayer, lifetime());
					media->automaticLoad(doc->stickerSetOrigin(), nullptr);
				}
			};
			if (const auto cached = gPluginStickerDocCache.value(iconSpec, nullptr)) {
				attachDoc(cached);
				return;
			}
			const auto shortName = parts[0];
			const auto stickerIdx = parts[1].toInt();
			session->api().request(MTPmessages_GetStickerSet(
				Data::InputStickerSet({ .shortName = shortName }),
				MTP_int(0)
			)).done(crl::guard(this, [=](const MTPmessages_StickerSet &result) {
				DocumentData *doc = nullptr;
				result.match([&](const MTPDmessages_stickerSet &data) {
					const auto &v = data.vdocuments().v;
					if (stickerIdx >= 0 && stickerIdx < v.size()) {
						doc = session->data().processDocument(v[stickerIdx]);
					}
				}, [](const MTPDmessages_stickerSetNotModified &) {});
				if (doc) {
					gPluginStickerDocCache.insert(iconSpec, doc);
					attachDoc(doc);
				}
			})).send();
		} else if (QFile::exists(iconSpec)) {
			_icons[idx].pixmap = CachedPluginPixmap(iconSpec);
		} else if (iconSpec.size() <= 4) {
			_icons[idx].emoji = iconSpec;
		}
	}

	[[nodiscard]] QRect cardGearRect(int idx, const QRect &card) const {
		const auto sz = style::ConvertScale(24);
		const auto x = cardHasVisibleIcon(idx)
			? (card.x() + style::ConvertScale(40))
			: (card.x() + style::ConvertScale(8));
		return QRect(x, card.y() + style::ConvertScale(10), sz, sz);
	}

	[[nodiscard]] QRect cardShareRect(const QRect &card) const {
		const auto sz = style::ConvertScale(26);
		return QRect(card.right() - sz - style::ConvertScale(8), card.bottom() - sz - style::ConvertScale(6), sz, sz);
	}

	[[nodiscard]] QRect cardEditRect(const QRect &card) const {
		const auto sz = style::ConvertScale(26);
		const auto sr = cardShareRect(card);
		return QRect(sr.left() - sz - style::ConvertScale(4), sr.top(), sz, sz);
	}

	[[nodiscard]] QRectF cardSwitchRect(const QRect &card) const {
		const auto sw = style::ConvertScale(34);
		const auto sh = style::ConvertScale(18);
		return QRectF(card.right() - sw - style::ConvertScale(10), card.y() + style::ConvertScale(14), sw, sh);
	}

	not_null<Window::SessionController*> _controller;
	std::vector<Plugins::PluginInfo> _items;
	std::vector<bool> _hasSettings;
	std::vector<CardIcon> _icons;
	std::vector<QRect> _rects;
	int _hovered = -1;
	bool _hoverGear = false;
	bool _hoverEdit = false;
	bool _hoverShare = false;
};

void RebuildPluginsList(
		not_null<Ui::VerticalLayout*> list,
		not_null<Window::SessionController*> controller,
		int viewMode) {
	list->clear();
	const auto items = Plugins::Manager::instance().plugins();
	if (items.empty()) {
		list->add(
			object_ptr<Ui::FlatLabel>(
				list,
				Tr::Value(
					QString::fromUtf8("Плагины пока не установлены. Откройте файл .plugin / .py или нажмите на него в чате."),
					u"No plugins installed yet. Open a .plugin / .py file or click one in chat."_q),
				st::boxDividerLabel),
			st::boxRowPadding);
		return;
	}
	if (viewMode == 1) {
		list->add(object_ptr<PluginCardsWidget>(list, controller, items));
		return;
	}
	for (size_t i = 0; i < items.size(); ++i) {
		const auto hasSet = PluginHasSettings(items[i].id);
		list->add(object_ptr<PluginListRow>(list, controller, items[i], hasSet));
		if (i + 1 < items.size()) {
			Ui::AddDivider(list);
		}
	}
}

class PluginsSection final : public Section<PluginsSection> {
public:
	PluginsSection(
		QWidget *parent,
		not_null<Window::SessionController*> controller);

	[[nodiscard]] rpl::producer<QString> title() override;

private:
	void setupContent();
};

PluginsSection::PluginsSection(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

rpl::producer<QString> PluginsSection::title() {
	return Tr::Value(QString::fromUtf8("Плагины"), u"Plugins"_q);
}

void PluginsSection::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	const auto ctrl = controller();

	Ui::AddSubsectionTitle(
		content,
		Tr::Value(QString::fromUtf8("Управление плагинами"), u"Plugin Manager"_q));

	AddButtonWithIcon(
		content,
		Tr::Value(
			QString::fromUtf8("Открыть файл плагина (.plugin / .py)"),
			u"Open Plugin File (.plugin / .py)"_q),
		st::settingsButton,
		{ &st::menuIconShowInFolder }
	)->setClickedCallback([=] {
		Plugins::OpenPluginFileDialog(ctrl);
	});

	AddButtonWithIcon(
		content,
		Tr::Value(
			QString::fromUtf8("Открыть папку плагинов"),
			u"Open Plugins Folder"_q),
		st::settingsButton,
		{ &st::menuIconShowInFolder }
	)->setClickedCallback([=] {
		Plugins::OpenPluginsFolder();
	});

	AddButtonWithIcon(
		content,
		Tr::Value(
			QString::fromUtf8("Перезагрузить все плагины"),
			u"Reload All Plugins"_q),
		st::settingsButton,
		{ &st::menuIconRestore }
	)->setClickedCallback([=] {
		Plugins::Manager::instance().reloadAll();
		Ui::Toast::Show(Tr::Get(
			QString::fromUtf8("Плагины перезагружены"),
			u"Plugins reloaded"_q));
	});

	const auto safeBtn = AddButtonWithIcon(
		content,
		Tr::Value(
			QString::fromUtf8("Безопасный режим"),
			u"Safe Mode"_q),
		st::settingsButton,
		{ &st::menuIconStealth });
	safeBtn->toggleOn(rpl::single(Plugins::Manager::instance().safeMode()));
	safeBtn->toggledChanges(
	) | rpl::filter([](bool checked) {
		return checked != Plugins::Manager::instance().safeMode();
	}) | rpl::on_next([](bool checked) {
		Plugins::Manager::instance().setSafeMode(checked);
	}, safeBtn->lifetime());

	Ui::AddDividerText(
		content,
		rpl::single(Plugins::Manager::instance().isPythonRuntimeAvailable()
			? Tr::Get(
				QString::fromUtf8("Python-движок активен (совместимость с высокоуровневым SDK exteraGram)."),
				u"Python runtime active (exteraGram-compatible high-level SDK)."_q)
			: Tr::Get(
				QString::fromUtf8("Сборка без встроенного CPython: доступно управление файлами и метаданными."),
				u"Built without embedded CPython: file & metadata management active."_q)));

	Ui::AddSubsectionTitle(
		content,
		Tr::Value(QString::fromUtf8("Установленные плагины"), u"Installed Plugins"_q));

	const auto list = content->add(object_ptr<Ui::VerticalLayout>(content));
	RebuildPluginsList(list, ctrl, PluginsViewMode());

	PluginsViewModeChanges() | rpl::on_next([=](int mode) {
		RebuildPluginsList(list, ctrl, mode);
	}, list->lifetime());

	Plugins::Manager::instance().changes(
	) | rpl::on_next([=] {
		RebuildPluginsList(list, ctrl, PluginsViewMode());
	}, list->lifetime());

	Ui::AddDividerText(
		content,
		Tr::Value(
			QString::fromUtf8("Нажмите на плагин для карточки с информацией. Значок в правом верхнем углу переключает вид «Список / Карточки»."),
			u"Click a plugin for its info card. The top-right button switches List / Cards view."_q));

	Ui::ResizeFitChild(this, content);
}

} // namespace

Type PluginsId() {
	return PluginsSection::Id();
}

int PluginsViewMode() {
	EnsureViewModeLoaded();
	return gViewMode;
}

void TogglePluginsViewMode() {
	EnsureViewModeLoaded();
	gViewMode = (gViewMode == 0) ? 1 : 0;
	QSettings s(u"MakuGram"_q, u"MakuGram"_q);
	s.setValue(u"pluginsViewMode"_q, gViewMode);
	gViewModeChanges.fire_copy(gViewMode);
}

rpl::producer<int> PluginsViewModeChanges() {
	return gViewModeChanges.events();
}

} // namespace Settings
