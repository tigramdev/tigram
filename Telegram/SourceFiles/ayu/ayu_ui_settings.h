#pragma once

#include <QtCore/QString>
#include <algorithm>

namespace AyuUiSettings {

inline constexpr int kMaxAvatarCorners = 16;

inline QString &MonoFontStorage() {
	static QString value;
	return value;
}
inline double &WideMultiplierStorage() {
	static double value = 1.0;
	return value;
}
inline bool &MaterialSwitchesStorage() {
	static bool value = false;
	return value;
}
inline int &AvatarCornersStorage() {
	static int value = kMaxAvatarCorners;
	return value;
}

inline QString getMonoFont() { return MonoFontStorage(); }
inline void setMonoFont(const QString &font) { MonoFontStorage() = font; }

inline double getWideMultiplier() { return WideMultiplierStorage(); }
inline void setWideMultiplier(double val) { WideMultiplierStorage() = val; }

inline bool getMaterialSwitches() { return MaterialSwitchesStorage(); }
inline void setMaterialSwitches(bool val) { MaterialSwitchesStorage() = val; }

inline int getAvatarCorners() { return AvatarCornersStorage(); }
inline void setAvatarCorners(int val) {
	AvatarCornersStorage() = std::clamp(val, 0, kMaxAvatarCorners);
}

} // namespace AyuUiSettings
