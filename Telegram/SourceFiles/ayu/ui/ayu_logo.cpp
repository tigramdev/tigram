// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/ayu_logo.h"

#include "ayu/ayu_settings.h"
#include "ui/rect.h"

#include "styles/style_ayu_styles.h"

#include <QBuffer>
#include <QDataStream>
#include <QFile>
#include <QSvgRenderer>

namespace AyuAssets {
namespace {

constexpr auto kLogoSize = 256;
constexpr auto kLogoPadding = 12;

QString LastLoadedName;
QImage LastLoaded;
QImage LastLoadedPad;

[[nodiscard]] QString CustomPngPath() {
	return cWorkingDir() + u"tdata/TiGram-user-custom.png"_q;
}

[[nodiscard]] QString CustomIcoPath() {
	return cWorkingDir() + u"tdata/TiGram-user-custom.ico"_q;
}

[[nodiscard]] QImage CreateImage(
		const QString &name,
		const QSize resultImageSize,
		const int padding = 0) {
	const auto iconSize = resultImageSize.shrunkBy(
		QMargins(padding, padding, padding, padding));
	const auto iconRect = QRect(
		padding,
		padding,
		iconSize.width(),
		iconSize.height());

	if (name == CUSTOM_ICON && QFile::exists(CustomPngPath())) {
		const auto loaded = QImage(CustomPngPath()).scaled(
			iconSize,
			Qt::KeepAspectRatio,
			Qt::SmoothTransformation);
		auto res = QImage(
			resultImageSize * style::DevicePixelRatio(),
			QImage::Format_ARGB32_Premultiplied);
		res.setDevicePixelRatio(style::DevicePixelRatio());
		res.fill(Qt::transparent);
		{
			auto p = QPainter(&res);
			p.drawImage(iconRect, loaded);
		}
		return res;
	}

	const auto pngPath = u":/gui/art/ayu/%1/app.png"_q.arg(name);
	if (QFile::exists(pngPath)) {
		const auto loaded = QImage(pngPath).scaled(
			iconSize,
			Qt::KeepAspectRatio,
			Qt::SmoothTransformation);
		auto res = QImage(
			resultImageSize * style::DevicePixelRatio(),
			QImage::Format_ARGB32_Premultiplied);
		res.setDevicePixelRatio(style::DevicePixelRatio());
		res.fill(Qt::transparent);
		{
			auto p = QPainter(&res);
			p.drawImage(iconRect, loaded);
		}
		return res;
	}

	const auto svgPath = u":/gui/art/ayu/%1/app.svg"_q.arg(name);
	if (!QFile::exists(svgPath)) {
		return {};
	}

	auto svg = QSvgRenderer(svgPath);
	auto image = QImage(
		resultImageSize * style::DevicePixelRatio(),
		QImage::Format_ARGB32_Premultiplied);
	image.setDevicePixelRatio(style::DevicePixelRatio());
	image.fill(Qt::transparent);
	{
		auto p = QPainter(&image);

		auto path = QPainterPath();
		path.addRoundedRect(
			iconRect,
			iconSize.width() / 2.0f,
			iconSize.height() / 2.0f);

		p.save();

		p.setRenderHint(QPainter::Antialiasing, true);
		p.setClipPath(path);
		p.setRenderHint(QPainter::Antialiasing, false);

		svg.render(&p, iconRect);

		p.restore();
	}
	return image;
}

[[nodiscard]] QString ResolveIconName(const QString &name) {
	if (name == CUSTOM_ICON && hasCustomAppIcon()) {
		return name;
	}
	if (name == TIGRAM_ICON || name == DEFAULT_ICON || name == TELEGRAM_ICON) {
		return name;
	}
	return TIGRAM_ICON;
}

void LoadIcons() {
	const auto &settings = AyuSettings::getInstance();
	const auto resolved = ResolveIconName(settings.appIcon());
	if (LastLoadedName != resolved) {
		LastLoadedName = resolved;
		LastLoaded = CreateImage(resolved, Size(kLogoSize));
		LastLoadedPad = CreateImage(
			resolved,
			Size(kLogoSize),
			kLogoPadding);
	}
}

} // namespace

bool hasCustomAppIcon() {
	const auto legacyPng = cWorkingDir() + u"tdata/TiGram-custom.png"_q;
	if (!QFile::exists(CustomPngPath()) && QFile::exists(legacyPng)) {
		QFile::copy(legacyPng, CustomPngPath());
	}
	return QFile::exists(CustomPngPath()) && QFile::exists(CustomIcoPath());
}

bool installCustomAppIcon(const QString &sourcePath, QString *errorOut) {
	QImage src;
	if (sourcePath.endsWith(u".svg"_q, Qt::CaseInsensitive)) {
		QSvgRenderer svg(sourcePath);
		if (!svg.isValid()) {
			if (errorOut) *errorOut = u"Invalid SVG file"_q;
			return false;
		}
		src = QImage(512, 512, QImage::Format_ARGB32_Premultiplied);
		src.fill(Qt::transparent);
		QPainter p(&src);
		p.setRenderHint(QPainter::Antialiasing, true);
		svg.render(&p, QRectF(0, 0, 512, 512));
	} else {
		src = QImage(sourcePath);
	}
	if (src.isNull()) {
		if (errorOut) *errorOut = u"Could not load image"_q;
		return false;
	}

	const auto side = std::min(src.width(), src.height());
	const auto cropped = src.copy(
		(src.width() - side) / 2,
		(src.height() - side) / 2,
		side,
		side).convertToFormat(QImage::Format_ARGB32_Premultiplied);

	auto makeCircular = [&](int px) {
		QImage out(px, px, QImage::Format_ARGB32_Premultiplied);
		out.fill(Qt::transparent);
		QPainter p(&out);
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setRenderHint(QPainter::SmoothPixmapTransform, true);
		QPainterPath path;
		path.addEllipse(QRectF(0, 0, px, px));
		p.setClipPath(path);
		p.drawImage(QRect(0, 0, px, px), cropped.scaled(px, px, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
		return out;
	};

	QDir().mkpath(cWorkingDir() + u"tdata"_q);
	const auto png256 = makeCircular(256);
	if (!png256.save(CustomPngPath(), "PNG")) {
		if (errorOut) *errorOut = u"Failed to save custom icon PNG"_q;
		return false;
	}

	// Build multi-resolution PNG-in-ICO file.
	constexpr int kSizes[] = { 16, 32, 48, 64, 128, 256 };
	QVector<QByteArray> pngBlobs;
	for (const auto s : kSizes) {
		QByteArray ba;
		QBuffer buf(&ba);
		buf.open(QIODevice::WriteOnly);
		makeCircular(s).save(&buf, "PNG");
		pngBlobs.push_back(ba);
	}

	QFile icoFile(CustomIcoPath());
	if (!icoFile.open(QIODevice::WriteOnly)) {
		if (errorOut) *errorOut = u"Failed to save custom icon ICO"_q;
		return false;
	}
	QDataStream ds(&icoFile);
	ds.setByteOrder(QDataStream::LittleEndian);
	ds << quint16(0) << quint16(1) << quint16(pngBlobs.size());
	quint32 offset = 6 + 16 * pngBlobs.size();
	for (int i = 0; i < pngBlobs.size(); ++i) {
		const auto dim = (kSizes[i] >= 256) ? quint8(0) : quint8(kSizes[i]);
		const auto sz = quint32(pngBlobs[i].size());
		ds << dim << dim << quint8(0) << quint8(0) << quint16(1) << quint16(32) << sz << offset;
		offset += sz;
	}
	for (const auto &blob : pngBlobs) {
		icoFile.write(blob);
	}
	icoFile.close();

	LastLoadedName.clear();
	LastLoaded = QImage();
	LastLoadedPad = QImage();
	return true;
}

QString appIcoPath() {
	const auto &settings = AyuSettings::getInstance();
	return cWorkingDir()
		+ u"tdata/TiGram-"_q
		+ ResolveIconName(settings.appIcon())
		+ u".ico"_q;
}

void loadAppIco() {
	const auto &settings = AyuSettings::getInstance();
	const auto iconName = ResolveIconName(settings.appIcon());
	const auto iconPath = appIcoPath();

	auto f = QFile(iconPath);
	if (f.exists()) {
		f.setPermissions(QFile::WriteOther);
		f.remove();
	}
	f.close();
	if (iconName == CUSTOM_ICON && QFile::exists(CustomIcoPath())) {
		QFile::copy(CustomIcoPath(), iconPath);
	} else {
		QFile::copy(
			u":/gui/art/ayu/%1/app_icon.ico"_q.arg(iconName),
			iconPath);
	}
}

QImage loadPreview(const QString &name) {
	return CreateImage(
		name,
		Size(st::iconPickerIconSize),
		st::iconPickerImagePadding);
}

QString currentAppLogoName() {
	LoadIcons();
	return LastLoadedName;
}

QImage currentAppLogo() {
	LoadIcons();
	return LastLoaded;
}

QImage currentAppLogoPad() {
	LoadIcons();
	return LastLoadedPad;
}

} // namespace AyuAssets
