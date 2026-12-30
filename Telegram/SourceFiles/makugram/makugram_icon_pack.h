/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#pragma once

#include "rpl/producer.h"

#include <QtCore/QRect>
#include <QtCore/QString>
#include <QtGui/QColor>

class QPainter;

namespace style {
namespace internal {
class Icon;
} // namespace internal
} // namespace style

namespace MakuGram::IconPack {

enum class PackId {
	Classic = 0,
	Material = 1,
	Minimal = 2,
	Duotone = 3,
	Custom = 4,
};

[[nodiscard]] PackId CurrentPack();
void SetCurrentPack(PackId pack);
[[nodiscard]] rpl::producer<> PackChanges();
[[nodiscard]] QString PackDisplayName(PackId pack);
[[nodiscard]] QString CustomPackDir();
[[nodiscard]] const style::internal::Icon *LookupFolderIconByName(
	const QString &key);
[[nodiscard]] std::vector<QString> FolderIconKeys();

void PaintIcon(
	QPainter &p,
	const QRect &rect,
	const QString &type,
	const QString &customIconPathOrGlyph,
	const QColor &fg,
	const QColor &accent,
	bool active = false);

} // namespace MakuGram::IconPack
