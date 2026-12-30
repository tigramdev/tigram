/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#include "ui/effects/snowflakes.h"

#include "ui/effects/animation_value_f.h"
#include "ui/painter.h"

#include <QtCore/QtMath>

namespace Ui {
namespace {

[[nodiscard]] QImage PrepareSnowflake(QBrush brush) {
	constexpr auto kPenWidth = 1.;
	constexpr auto kTailCount = 6;
	constexpr auto kAngle = (-M_PI / 2.);
	constexpr auto kTailSize = 6.;
	constexpr auto kSubtailPositionRatio = 2 / 3.;
	constexpr auto kSubtailSize = kTailSize / 3;
	constexpr auto kSubtailAngle1 = -M_PI / 6.;
	constexpr auto kSubtailAngle2 = -M_PI - kSubtailAngle1;
	constexpr auto kSpriteSize = (kTailSize + kPenWidth / 2.) * 2;

	const auto x = float64(style::ConvertScaleExact(kSpriteSize / 2.));
	const auto y = float64(style::ConvertScaleExact(kSpriteSize / 2.));
	const auto tailSize = style::ConvertScaleExact(kTailSize);
	const auto subtailSize = style::ConvertScaleExact(kSubtailSize);
	const auto endTail = QPointF(
		std::cos(kAngle) * tailSize,
		std::sin(kAngle) * tailSize);
	const auto startSubtail = endTail * kSubtailPositionRatio;
	const auto endSubtail1 = startSubtail + QPointF(
		subtailSize * std::cos(kSubtailAngle1),
		subtailSize * std::sin(kSubtailAngle1));
	const auto endSubtail2 = startSubtail + QPointF(
		subtailSize * std::cos(kSubtailAngle2),
		subtailSize * std::sin(kSubtailAngle2));

	const auto pen = QPen(
		std::move(brush),
		style::ConvertScaleExact(kPenWidth),
		Qt::SolidLine,
		Qt::RoundCap,
		Qt::RoundJoin);

	const auto dpr = style::DevicePixelRatio();
	const auto s = std::max(1, int(std::ceil(style::ConvertScaleExact(kSpriteSize) * dpr)));
	auto result = QImage(QSize(s, s), QImage::Format_ARGB32_Premultiplied);
	result.setDevicePixelRatio(dpr);
	result.fill(Qt::transparent);
	{
		auto p = QPainter(&result);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(pen);
		p.setBrush(Qt::NoBrush);
		p.translate(x, y);
		const auto step = 360. / kTailCount;
		for (auto i = 0; i < kTailCount; i++) {
			p.rotate(step);
			p.drawLine(QPointF(), endTail);
			p.drawLine(startSubtail, endSubtail1);
			p.drawLine(startSubtail, endSubtail2);
		}
	}
	return result;
}

[[nodiscard]] QImage PrepareDot(QBrush brush) {
	constexpr auto kDotSize = 7.;
	const auto dpr = style::DevicePixelRatio();
	const auto s = std::max(1, int(std::ceil(style::ConvertScaleExact(kDotSize) * dpr)));
	auto result = QImage(QSize(s, s), QImage::Format_ARGB32_Premultiplied);
	result.setDevicePixelRatio(dpr);
	result.fill(Qt::transparent);
	{
		auto p = QPainter(&result);
		auto hq = PainterHighQualityEnabler(p);
		p.setPen(Qt::NoPen);
		p.setBrush(std::move(brush));
		const auto side = style::ConvertScaleExact(kDotSize);
		p.drawEllipse(QRectF(0.5, 0.5, side - 1., side - 1.));
	}
	return result;
}

} // namespace

Snowflakes::Snowflakes(Fn<void(const QRect &r)> updateCallback)
: _lifeLength({ 380, 220 })
, _deathTime({ 9000, 1200 })
, _scale({ 55, 95 })
, _velocity({ 135, 35 })
, _angle({ 70, 40 })
, _relativeX({ 0, 100 })
, _relativeY({ -10, 80 })
, _appearProgressTill(200. / _deathTime.from)
, _disappearProgressAfter(_appearProgressTill)
, _renderMargins(2, 2, 2, 2)
, _rngState(uint64(crl::now()) ^ 0x9E3779B97F4A7C15ULL)
, _animation([=](crl::time now) {
	if (_paused.at) {
		return;
	}
	if (now - _lastUpdateTime < 33) { // ~30 FPS throttle
		return;
	}
	_lastUpdateTime = now;
	if (now > _nextBirthTime) {
		createParticle(now);
	}
	if (_rectToUpdate.isValid()) {
		updateCallback(base::take(_rectToUpdate));
	} else if (_lastPaintRect.isValid()) {
		updateCallback(_lastPaintRect);
	}
}) {
	_particles.reserve(_maxParticles);
	const auto now = crl::now();
	const auto span = _deathTime.from / std::max(1, _maxParticles);
	for (auto i = 0; i < _maxParticles / 2; ++i) {
		createParticle(now - i * span);
	}
	if (!anim::Disabled()) {
		_animation.start();
	}
}

uint32 Snowflakes::nextRand() {
	auto x = _rngState;
	x ^= x >> 12;
	x ^= x << 25;
	x ^= x >> 27;
	_rngState = x;
	return uint32((x * 0x2545F4914F6CDD1DULL) >> 32);
}

int Snowflakes::randomInterval(const Interval &interval) {
	return interval.length > 0
		? (interval.from + int(nextRand() % uint32(interval.length)))
		: interval.from;
}

crl::time Snowflakes::timeNow() const {
	return _paused.at ? _paused.at : (crl::now() - _paused.diff);
}

void Snowflakes::setIntensity(int level) {
	const auto clamped = std::clamp(level, 1, 3);
	_maxParticles = (clamped == 1) ? 18 : (clamped == 2) ? 36 : 56;
	_lifeLength = (clamped == 1)
		? Interval{ 600, 300 }
		: (clamped == 2)
		? Interval{ 360, 220 }
		: Interval{ 200, 140 };
	if (int(_particles.size()) > _maxParticles) {
		_particles.resize(_maxParticles);
	}
}

void Snowflakes::paint(QPainter &p, const QRectF &rect) {
	if (rect.isEmpty()) {
		return;
	}
	_lastPaintRect = rect.toAlignedRect();
	const auto opacity = p.opacity();
	const auto now = timeNow();
	const auto dpr = style::DevicePixelRatio();
	const auto flakeSize = _sprite.size() / dpr;
	const auto dotBase = _dotSprite.size() / dpr;
	QRect dirty;

	for (const auto &particle : _particles) {
		if (particle.deathTime <= particle.birthTime) {
			continue;
		}
		const auto progress = (now - particle.birthTime)
			/ float64(particle.deathTime - particle.birthTime);
		if (progress < 0. || progress > 1.) {
			continue;
		}
		const auto appearProgress = std::clamp(
			progress / _appearProgressTill,
			0.,
			1.);
		const auto disappearProgress = 1.
			- (std::clamp(progress - _disappearProgressAfter, 0., 1.)
				/ (1. - _disappearProgressAfter));

		p.setOpacity(appearProgress * disappearProgress * opacity);

		const auto startX = rect.x() + rect.width() * particle.relativeX;
		const auto startY = rect.y() + rect.height() * particle.relativeY;
		const auto x = startX + particle.velocityX * progress;
		const auto y = startY + particle.velocityY * progress;

		if (particle.type == Type::Dot) {
			const auto w = dotBase.width() * particle.scale;
			const auto h = dotBase.height() * particle.scale;
			const auto target = QRectF(x - w / 2., y - h / 2., w, h);
			p.drawImage(target, _dotSprite);
			dirty |= target.toAlignedRect();
		} else {
			const auto h = flakeSize.height() / 2.;
			const auto pos = QPointF(x - h, y - h);
			p.drawImage(pos, _sprite);
			dirty |= QRectF(pos, flakeSize).toAlignedRect();
		}
	}
	p.setOpacity(opacity);
	if (dirty.isValid()) {
		_rectToUpdate |= dirty + _renderMargins;
	}
}

void Snowflakes::setPaused(bool paused) {
	if (paused) {
		if (!_paused.at) {
			_paused.diff = 0;
			_paused.at = crl::now();
		}
	} else {
		if (_paused.at) {
			_paused.diff = crl::now() - _paused.at;
			_paused.at = 0;
		}
		if (!_animation.animating()) {
			_animation.start();
		}
	}
}

void Snowflakes::setBrush(QBrush brush) {
	_brush = std::move(brush);
	_sprite = PrepareSnowflake(_brush);
	_dotSprite = PrepareDot(_brush);
}

void Snowflakes::createParticle(crl::time now) {
	_nextBirthTime = now + randomInterval(_lifeLength);

	const auto angle = randomInterval(_angle);
	const auto velocity = randomInterval(_velocity);
	auto particle = Particle{
		.birthTime = now,
		.deathTime = now + randomInterval(_deathTime),
		.scale = float64(randomInterval(_scale)) / 100.,
		.relativeX = float64(randomInterval(_relativeX)) / 100.,
		.relativeY = float64(randomInterval(_relativeY)) / 100.,
		.velocityX = std::cos(qDegreesToRadians(float64(angle))) * velocity,
		.velocityY = std::sin(qDegreesToRadians(float64(angle))) * velocity,
		.type = ((nextRand() & 3) == 0) ? Type::Snowflake : Type::Dot,
	};

	for (auto &existing : _particles) {
		if (existing.deathTime < now) {
			existing = particle;
			return;
		}
	}
	if (int(_particles.size()) < _maxParticles) {
		_particles.push_back(particle);
	}
}

} // namespace Ui
