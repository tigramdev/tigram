/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#include "makugram/makugram_icon_pack.h"

#include "core/application.h"
#include "makugram/makugram_lang.h"
#include "rpl/event_stream.h"
#include "ui/filter_icons.h"
#include "ui/painter.h"
#include "styles/style_menu_icons.h"

#include <QtCore/QDir>
#include <QtCore/QFile>
#include <QtCore/QHash>
#include <QtCore/QSettings>
#include <QtGui/QImage>
#include <QtGui/QPainterPath>
#include <QtSvg/QSvgRenderer>
#include <cmath>

namespace MakuGram::IconPack {
namespace {

rpl::event_stream<> gChanges;
bool gLoaded = false;
PackId gPack = PackId::Material;
QHash<QString, QImage> gImageCache;

void EnsureLoaded() {
	if (gLoaded) {
		return;
	}
	gLoaded = true;
	QSettings s("MakuGram", "MakuGram");
	const auto raw = s.value(u"iconPackId"_q, int(PackId::Material)).toInt();
	if (raw >= int(PackId::Classic) && raw <= int(PackId::Custom)) {
		gPack = static_cast<PackId>(raw);
	}
}

bool PaintFileIcon(QPainter &p, const QRect &rect, const QString &path) {
	if (path.isEmpty() || !QFile::exists(path)) {
		return false;
	}
	const auto dpr = std::max(1.0, p.device()->devicePixelRatioF());
	const auto px = std::max(1, int(std::round(std::min(rect.width(), rect.height()) * dpr)));
	const auto key = path + u"@"_q + QString::number(px);
	auto it = gImageCache.find(key);
	if (it == gImageCache.end()) {
		QImage img;
		if (path.endsWith(u".svg"_q, Qt::CaseInsensitive)) {
			QSvgRenderer svg(path);
			if (svg.isValid()) {
				img = QImage(px, px, QImage::Format_ARGB32_Premultiplied);
				img.fill(Qt::transparent);
				QPainter ip(&img);
				ip.setRenderHint(QPainter::Antialiasing, true);
				svg.render(&ip, QRectF(0, 0, px, px));
			}
		} else {
			QImage loaded(path);
			if (!loaded.isNull()) {
				img = loaded.scaled(
					px,
					px,
					Qt::KeepAspectRatio,
					Qt::SmoothTransformation);
			}
		}
		it = gImageCache.insert(key, img);
	}
	if (it->isNull()) {
		return false;
	}
	p.save();
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);
	p.drawImage(rect, *it);
	p.restore();
	return true;
}

bool TryPaintCustomPack(QPainter &p, const QRect &rect, const QString &type) {
	const auto dir = CustomPackDir();
	for (const auto &ext : { u".svg"_q, u".png"_q, u".ico"_q }) {
		const auto candidate = dir + '/' + type + ext;
		if (PaintFileIcon(p, rect, candidate)) {
			return true;
		}
	}
	return false;
}

void PaintVector(
		QPainter &p,
		const QRectF &r,
		const QString &type,
		PackId pack,
		const QColor &fg,
		const QColor &accent,
		bool active) {
	const auto cx = r.center().x();
	const auto cy = r.center().y();
	const auto s = std::min(r.width(), r.height());
	const auto strokeW = (pack == PackId::Minimal)
		? std::max(1.2, s * 0.068)
		: (pack == PackId::Material)
		? std::max(1.8, s * 0.105)
		: std::max(1.5, s * 0.088);

	const auto primaryColor = active ? accent : fg;
	QColor duotoneFill = active ? accent : fg;
	duotoneFill.setAlphaF(active ? 0.28 : 0.16);
	const auto filled = (pack == PackId::Material);
	const auto duotone = (pack == PackId::Duotone);

	p.save();
	p.setRenderHint(QPainter::Antialiasing, true);
	QPen pen(primaryColor, strokeW, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
	p.setPen(pen);
	p.setBrush(Qt::NoBrush);

	if (type == u"search_icon"_q || type == u"archive_search_icon"_q || type == u"archive_search_full"_q) {
		if (type == u"archive_search_icon"_q || type == u"archive_search_full"_q) {
			// Crisp archive box with magnifier badge
			const auto boxTop = QRectF(cx - s * 0.42, cy - s * 0.38, s * 0.84, s * 0.22);
			const auto boxBody = QRectF(cx - s * 0.34, cy - s * 0.16, s * 0.68, s * 0.48);
			if (duotone || filled) {
				p.setBrush(duotone ? duotoneFill : QColor(primaryColor.red(), primaryColor.green(), primaryColor.blue(), 46));
			}
			p.drawRoundedRect(boxTop, s * 0.06, s * 0.06);
			p.drawRoundedRect(boxBody, s * 0.08, s * 0.08);
			// Small magnifier bottom-right
			const auto mr = s * 0.16;
			const auto mx = cx + s * 0.24;
			const auto my = cy + s * 0.20;
			p.setBrush(QColor(0, 0, 0, 0));
			p.setPen(QPen(active ? accent : primaryColor, strokeW * 0.95, Qt::SolidLine, Qt::RoundCap));
			p.drawEllipse(QPointF(mx, my), mr, mr);
			p.drawLine(QPointF(mx + mr * 0.72, my + mr * 0.72), QPointF(mx + mr * 1.45, my + mr * 1.45));
		} else {
			// Clean magnifying glass
			const auto mr = s * 0.27;
			const auto mc = QPointF(cx - s * 0.07, cy - s * 0.07);
			if (duotone) {
				p.setBrush(duotoneFill);
			}
			p.drawEllipse(mc, mr, mr);
			p.drawLine(
				QPointF(mc.x() + mr * 0.72, mc.y() + mr * 0.72),
				QPointF(cx + s * 0.37, cy + s * 0.37));
		}
	} else if (type == u"archive"_q) {
		const auto boxTop = QRectF(cx - s * 0.44, cy - s * 0.36, s * 0.88, s * 0.24);
		const auto boxBody = QRectF(cx - s * 0.36, cy - s * 0.12, s * 0.72, s * 0.50);
		if (duotone || filled) {
			p.setBrush(duotone ? duotoneFill : primaryColor);
			if (filled) {
				p.setPen(Qt::NoPen);
			}
		}
		p.drawRoundedRect(boxTop, s * 0.07, s * 0.07);
		p.drawRoundedRect(boxBody, s * 0.09, s * 0.09);
		p.setPen(QPen(filled ? QColor(255, 255, 255, 230) : primaryColor, strokeW, Qt::SolidLine, Qt::RoundCap));
		p.drawLine(QPointF(cx - s * 0.14, cy + s * 0.10), QPointF(cx + s * 0.14, cy + s * 0.10));
	} else if (type == u"unread"_q) {
		QPainterPath bubble;
		const auto br = QRectF(cx - s * 0.38, cy - s * 0.34, s * 0.76, s * 0.56);
		bubble.addRoundedRect(br, s * 0.18, s * 0.18);
		if (duotone) {
			p.setBrush(duotoneFill);
		}
		p.drawPath(bubble);
		p.setBrush(accent);
		p.setPen(Qt::NoPen);
		p.drawEllipse(QPointF(cx + s * 0.28, cy - s * 0.28), s * 0.14, s * 0.14);
	} else if (type == u"weather"_q) {
		QPainterPath cloud;
		cloud.moveTo(cx - s * 0.28, cy + s * 0.22);
		cloud.arcTo(QRectF(cx - s * 0.42, cy - s * 0.08, s * 0.32, s * 0.30), 270, -180);
		cloud.arcTo(QRectF(cx - s * 0.20, cy - s * 0.26, s * 0.42, s * 0.42), 180, -165);
		cloud.arcTo(QRectF(cx + s * 0.10, cy - s * 0.06, s * 0.32, s * 0.28), 90, -180);
		cloud.closeSubpath();
		if (duotone || filled) {
			p.setBrush(duotone ? duotoneFill : primaryColor);
		}
		p.drawPath(cloud);
	} else if (type == u"theme_toggle"_q) {
		QPainterPath moon;
		moon.addEllipse(QPointF(cx, cy), s * 0.34, s * 0.34);
		QPainterPath cut;
		cut.addEllipse(QPointF(cx + s * 0.18, cy - s * 0.14), s * 0.29, s * 0.29);
		const auto crescent = moon.subtracted(cut);
		if (filled || duotone) {
			p.setBrush(duotone ? duotoneFill : primaryColor);
			if (filled) p.setPen(Qt::NoPen);
		}
		p.drawPath(crescent);
	} else if (type == u"ghost_toggle"_q) {
		QPainterPath ghost;
		ghost.moveTo(cx - s * 0.30, cy + s * 0.34);
		ghost.lineTo(cx - s * 0.30, cy - s * 0.06);
		ghost.arcTo(QRectF(cx - s * 0.30, cy - s * 0.38, s * 0.60, s * 0.62), 180, -180);
		ghost.lineTo(cx + s * 0.30, cy + s * 0.34);
		ghost.lineTo(cx + s * 0.15, cy + s * 0.22);
		ghost.lineTo(cx, cy + s * 0.34);
		ghost.lineTo(cx - s * 0.15, cy + s * 0.22);
		ghost.closeSubpath();
		if (filled || duotone || active) {
			p.setBrush(active ? accent : (duotone ? duotoneFill : primaryColor));
			if (filled || active) p.setPen(Qt::NoPen);
		}
		p.drawPath(ghost);
		const auto eyeColor = (filled || active) ? QColor(255, 255, 255) : primaryColor;
		p.setBrush(eyeColor);
		p.setPen(Qt::NoPen);
		p.drawEllipse(QPointF(cx - s * 0.11, cy - s * 0.05), s * 0.065, s * 0.08);
		p.drawEllipse(QPointF(cx + s * 0.11, cy - s * 0.05), s * 0.065, s * 0.08);
	} else if (type == u"open_settings"_q) {
		const auto outerR = s * 0.36;
		const auto innerR = s * 0.25;
		QPainterPath gear;
		for (int i = 0; i < 8; ++i) {
			const auto a0 = (i * 45.0 - 11.0) * M_PI / 180.0;
			const auto a1 = (i * 45.0 + 11.0) * M_PI / 180.0;
			const auto a2 = (i * 45.0 + 22.5) * M_PI / 180.0;
			const QPointF p0(cx + std::cos(a0) * outerR, cy + std::sin(a0) * outerR);
			const QPointF p1(cx + std::cos(a1) * outerR, cy + std::sin(a1) * outerR);
			const QPointF p2(cx + std::cos(a2) * innerR, cy + std::sin(a2) * innerR);
			if (i == 0) gear.moveTo(p0);
			else gear.lineTo(p0);
			gear.lineTo(p1);
			gear.lineTo(p2);
		}
		gear.closeSubpath();
		if (duotone || filled) {
			p.setBrush(duotone ? duotoneFill : primaryColor);
			if (filled) p.setPen(Qt::NoPen);
		}
		p.drawPath(gear);
		p.setBrush(filled ? QColor(255, 255, 255, 220) : Qt::NoBrush);
		p.drawEllipse(QPointF(cx, cy), s * 0.12, s * 0.12);
	} else if (type == u"open_chat"_q) {
		QPainterPath chat;
		chat.addRoundedRect(QRectF(cx - s * 0.38, cy - s * 0.30, s * 0.76, s * 0.50), s * 0.16, s * 0.16);
		if (duotone || filled) {
			p.setBrush(duotone ? duotoneFill : primaryColor);
		}
		p.drawPath(chat);
		QPainterPath tail;
		tail.moveTo(cx - s * 0.18, cy + s * 0.19);
		tail.lineTo(cx - s * 0.30, cy + s * 0.36);
		tail.lineTo(cx - s * 0.02, cy + s * 0.19);
		p.drawPath(tail);
	} else if (type == u"quit_app"_q) {
		p.drawArc(QRectF(cx - s * 0.32, cy - s * 0.28, s * 0.64, s * 0.64), 130 * 16, 280 * 16);
		p.drawLine(QPointF(cx, cy - s * 0.38), QPointF(cx, cy - s * 0.04));
	} else {
		// Clean rounded star for custom items without custom image
		QPainterPath star;
		for (int i = 0; i < 10; ++i) {
			const auto rad = (i % 2 == 0) ? s * 0.38 : s * 0.17;
			const auto ang = (-90.0 + i * 36.0) * M_PI / 180.0;
			const QPointF pt(cx + std::cos(ang) * rad, cy + std::sin(ang) * rad);
			if (i == 0) star.moveTo(pt);
			else star.lineTo(pt);
		}
		star.closeSubpath();
		if (filled || duotone) {
			p.setBrush(duotone ? duotoneFill : primaryColor);
		}
		p.drawPath(star);
	}

	p.restore();
}

const std::vector<std::pair<QString, Ui::FilterIcon>> &FolderIconMap() {
	static const std::vector<std::pair<QString, Ui::FilterIcon>> map = {
		{ u"home"_q, Ui::FilterIcon::Home },
		{ u"work"_q, Ui::FilterIcon::Work },
		{ u"cat"_q, Ui::FilterIcon::Cat },
		{ u"game"_q, Ui::FilterIcon::Game },
		{ u"favorite"_q, Ui::FilterIcon::Favorite },
		{ u"book"_q, Ui::FilterIcon::Book },
		{ u"study"_q, Ui::FilterIcon::Study },
		{ u"travel"_q, Ui::FilterIcon::Travel },
		{ u"sport"_q, Ui::FilterIcon::Sport },
		{ u"note"_q, Ui::FilterIcon::Note },
		{ u"palette"_q, Ui::FilterIcon::Palette },
		{ u"money"_q, Ui::FilterIcon::Money },
		{ u"crown"_q, Ui::FilterIcon::Crown },
		{ u"flower"_q, Ui::FilterIcon::Flower },
		{ u"love"_q, Ui::FilterIcon::Love },
		{ u"mask"_q, Ui::FilterIcon::Mask },
		{ u"party"_q, Ui::FilterIcon::Party },
		{ u"trade"_q, Ui::FilterIcon::Trade },
		{ u"airplane"_q, Ui::FilterIcon::Airplane },
		{ u"light"_q, Ui::FilterIcon::Light },
		{ u"like"_q, Ui::FilterIcon::Like },
		{ u"private"_q, Ui::FilterIcon::Private },
		{ u"groups"_q, Ui::FilterIcon::Groups },
		{ u"channels"_q, Ui::FilterIcon::Channels },
		{ u"bots"_q, Ui::FilterIcon::Bots },
		{ u"unread"_q, Ui::FilterIcon::Unread },
		{ u"all"_q, Ui::FilterIcon::All },
		{ u"custom"_q, Ui::FilterIcon::Custom },
	};
	return map;
}

const std::vector<std::pair<QString, const style::icon*>> &ExtraMenuIcons() {
	static const std::vector<std::pair<QString, const style::icon*>> map = {
		{ u"settings"_q, &st::menuIconSettings },
		{ u"notifications"_q, &st::menuIconNotifications },
		{ u"search"_q, &st::menuIconSearch },
		{ u"pin"_q, &st::menuIconPin },
		{ u"archive"_q, &st::menuIconArchive },
		{ u"phone"_q, &st::menuIconPhone },
		{ u"saved"_q, &st::menuIconSavedMessages },
		{ u"night"_q, &st::menuIconNightMode },
		{ u"stealth"_q, &st::menuIconStealth },
		{ u"manage"_q, &st::menuIconManage },
		{ u"news"_q, &st::menuIconNews },
		{ u"link"_q, &st::menuIconLink },
		{ u"info"_q, &st::menuIconInfo },
		{ u"stats"_q, &st::menuIconStats },
		{ u"photo"_q, &st::menuIconPhoto },
		{ u"folder"_q, &st::menuIconShowInFolder },
		{ u"admin"_q, &st::menuIconAdmin },
		{ u"palette_menu"_q, &st::menuIconPalette },
	};
	return map;
}

} // namespace

const style::internal::Icon *LookupFolderIconByName(const QString &key) {
	auto clean = key.trimmed().toLower();
	if (clean.startsWith(u"filter:"_q)) {
		clean = clean.mid(7);
	}
	for (const auto &[name, icon] : FolderIconMap()) {
		if (name == clean) {
			return Ui::LookupFilterIcon(icon).normal.get();
		}
	}
	for (const auto &[name, icon] : ExtraMenuIcons()) {
		if (name == clean) {
			return icon;
		}
	}
	return nullptr;
}

std::vector<QString> FolderIconKeys() {
	std::vector<QString> keys;
	keys.reserve(FolderIconMap().size() + ExtraMenuIcons().size());
	for (const auto &[name, _] : FolderIconMap()) {
		keys.push_back(name);
	}
	for (const auto &[name, _] : ExtraMenuIcons()) {
		keys.push_back(name);
	}
	return keys;
}

PackId CurrentPack() {
	EnsureLoaded();
	return gPack;
}

void SetCurrentPack(PackId pack) {
	EnsureLoaded();
	if (gPack == pack) {
		return;
	}
	gPack = pack;
	gImageCache.clear();
	QSettings s("MakuGram", "MakuGram");
	s.setValue(u"iconPackId"_q, int(pack));
	gChanges.fire({});
}

rpl::producer<> PackChanges() {
	return gChanges.events();
}

QString PackDisplayName(PackId pack) {
	namespace Tr = MakuGram::Tr;
	switch (pack) {
	case PackId::Classic: return Tr::Get(QString::fromUtf8("Классический"), u"Classic"_q);
	case PackId::Material: return Tr::Get(QString::fromUtf8("Material Rounded"), u"Material Rounded"_q);
	case PackId::Minimal: return Tr::Get(QString::fromUtf8("Минималистичный"), u"Minimal"_q);
	case PackId::Duotone: return Tr::Get(QString::fromUtf8("Двухцветный"), u"Duotone"_q);
	case PackId::Custom: return Tr::Get(QString::fromUtf8("Свой пакет (папка)"), u"Custom pack (folder)"_q);
	}
	return u"Material Rounded"_q;
}

QString CustomPackDir() {
	const auto dir = QDir::cleanPath(cWorkingDir() + u"tdata/icon_packs/custom"_q);
	QDir().mkpath(dir);
	return dir;
}

void PaintIcon(
		QPainter &p,
		const QRect &rect,
		const QString &type,
		const QString &customIconPathOrGlyph,
		const QColor &fg,
		const QColor &accent,
		bool active) {
	EnsureLoaded();

	// 1. Folder icon key ("filter:<name>")
	if (customIconPathOrGlyph.startsWith(u"filter:"_q, Qt::CaseInsensitive)) {
		if (const auto *fi = LookupFolderIconByName(customIconPathOrGlyph)) {
			fi->paintInCenter(p, rect, active ? accent : fg);
			return;
		}
	}
	// 2. Explicit file path on the item
	if (!customIconPathOrGlyph.isEmpty() && PaintFileIcon(p, rect, customIconPathOrGlyph)) {
		return;
	}
	// 2. Custom icon pack folder (<tdata>/icon_packs/custom/<type>.svg|.png|.ico)
	if (gPack == PackId::Custom && TryPaintCustomPack(p, rect, type)) {
		return;
	}
	// 3. Explicit custom glyph for custom items
	if (type == u"custom"_q && !customIconPathOrGlyph.isEmpty() && customIconPathOrGlyph.size() <= 4) {
		p.save();
		p.setPen(active ? accent : fg);
		p.drawText(rect, Qt::AlignCenter, customIconPathOrGlyph);
		p.restore();
		return;
	}
	// 4. Built-in crisp vector icon styled by active IconPack
	const auto effectivePack = (gPack == PackId::Custom) ? PackId::Material : gPack;
	PaintVector(p, QRectF(rect), type, effectivePack, fg, accent, active);
}

} // namespace MakuGram::IconPack
