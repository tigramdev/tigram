/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include "ui/effects/animations.h"

namespace Ui {

class Snowflakes final {
public:
	Snowflakes(Fn<void(const QRect &r)> updateCallback);

	void paint(QPainter &p, const QRectF &rect);
	void setPaused(bool paused);
	void setBrush(QBrush brush);
	void setIntensity(int level); // 1 = light, 2 = normal, 3 = heavy

private:
	enum class Type : uchar {
		Dot,
		Snowflake,
	};

	struct Interval {
		int from = 0;
		int length = 0;
	};

	struct Particle {
		crl::time birthTime = 0;
		crl::time deathTime = 0;
		float64 scale = 0.;
		float64 relativeX = 0.;
		float64 relativeY = 0.;
		float64 velocityX = 0.;
		float64 velocityY = 0.;
		Type type = Type::Dot;
	};

	void createParticle(crl::time now);
	[[nodiscard]] crl::time timeNow() const;
	[[nodiscard]] uint32 nextRand();
	[[nodiscard]] int randomInterval(const Interval &interval);

	Interval _lifeLength;
	const Interval _deathTime;
	const Interval _scale;
	const Interval _velocity;
	const Interval _angle;
	const Interval _relativeX;
	const Interval _relativeY;

	const float64 _appearProgressTill;
	const float64 _disappearProgressAfter;
	const QMargins _renderMargins;

	int _maxParticles = 36;
	uint64 _rngState = 0x9E3779B97F4A7C15ULL;
	crl::time _lastUpdateTime = 0;

	Ui::Animations::Basic _animation;
	QImage _sprite;
	QImage _dotSprite;

	std::vector<Particle> _particles;

	crl::time _nextBirthTime = 0;
	struct {
		crl::time diff = 0;
		crl::time at = 0;
	} _paused;
	QBrush _brush;

	QRect _rectToUpdate;
	QRect _lastPaintRect;
};

} // namespace Ui
