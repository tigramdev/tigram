/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#pragma once

#include <QtCore/QByteArray>
#include <QtGui/QColor>

namespace MakuGram::MaterialYou {

void Initialize();
[[nodiscard]] bool IsMaterialYou();
[[nodiscard]] QColor SystemAccentColor();
[[nodiscard]] QByteArray GenerateMaterialYouPalette(
	const QColor &seed,
	bool dark);
void ApplyCurrentStyle();

} // namespace MakuGram::MaterialYou
