/*
This file is part of MakuGram Unified (MakuGram + AyuGram + Plugins).
*/
#include "plugins/clawd_overlay.h"

#include "plugins/plugins_manager.h"
#include "plugins/plugins_ui.h"
#include "window/main_window.h"
#include "window/window_controller.h"
#include "window/window_session_controller.h"

#include <QtCore/QDateTime>
#include <QtCore/QFile>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QPointer>
#include <QtCore/QRandomGenerator>
#include <QtCore/QTimer>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtWidgets/QMenu>
#include <QtWidgets/QWidget>
#include <algorithm>
#include <array>
#include <cmath>

namespace Plugins {
namespace {

constexpr int kGridW = 18;
constexpr int kGridH = 13;

struct ClawdPalette {
	QColor body;
	QColor eye;
};

constexpr std::array<std::pair<quint32, quint32>, 6> kPalettes = {{
	{ 0xFFD97757, 0xFF1A1A1A }, // Claude
	{ 0xFF4FBF98, 0xFF12241D }, // Mint
	{ 0xFF9B8AEE, 0xFF1B1631 }, // Lavender
	{ 0xFF4FA8E8, 0xFF0E1C29 }, // Sky
	{ 0xFFEE85AE, 0xFF2A1220 }, // Pink
	{ 0xFF5E6670, 0xFFF2F2F2 }, // Graphite
}};

ClawdPalette PaletteAt(int idx) {
	const auto clamped = std::clamp(idx, 0, int(kPalettes.size()) - 1);
	return { QColor(kPalettes[clamped].first), QColor(kPalettes[clamped].second) };
}

int PixelSizeFor(int sizeIdx) {
	switch (std::clamp(sizeIdx, 0, 2)) {
	case 0: return 3; // small
	case 2: return 5; // large
	default: return 4; // medium
	}
}

QString Pick(const std::initializer_list<const char*> &items) {
	const auto n = int(items.size());
	const auto idx = QRandomGenerator::global()->bounded(std::max(1, n));
	auto it = items.begin();
	std::advance(it, idx);
	return QString::fromUtf8(*it);
}

struct Particle {
	QString kind; // "heart", "spark", "zzz"
	double x = 0;
	double y = 0;
	double vx = 0;
	double vy = 0;
	double life = 0;
	double maxLife = 1.0;
};

class ClawdBubbleWidget final : public QWidget {
public:
	explicit ClawdBubbleWidget(QWidget *parent)
	: QWidget(parent) {
		setAttribute(Qt::WA_TransparentForMouseEvents, true);
		setAttribute(Qt::WA_TranslucentBackground, true);
		hide();
	}

	void showText(const QString &text, const QPoint &anchorCenterTop) {
		_text = text;
		auto f = font();
		f.setPointSize(9);
		f.setBold(true);
		setFont(f);
		QFontMetrics fm(f);
		const auto tw = std::min(220, fm.horizontalAdvance(text) + 20);
		const auto th = fm.height() + 14;
		resize(tw, th + 6);
		if (auto *p = parentWidget()) {
			const auto x = std::clamp(anchorCenterTop.x() - width() / 2, 8, std::max(8, p->width() - width() - 8));
			const auto y = std::max(8, anchorCenterTop.y() - height() - 4);
			move(x, y);
		}
		raise();
		show();
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override {
		if (_text.isEmpty()) return;
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, true);
		const auto body = QRectF(1, 1, width() - 2, height() - 8);
		p.setPen(QPen(QColor(0, 0, 0, 45), 1.0));
		p.setBrush(QColor(255, 255, 255, 245));
		p.drawRoundedRect(body, 10, 10);

		QPainterPath tail;
		const auto cx = width() / 2.0;
		tail.moveTo(cx - 5, body.bottom() - 1);
		tail.lineTo(cx, height() - 1);
		tail.lineTo(cx + 5, body.bottom() - 1);
		p.drawPath(tail);

		p.setPen(QColor(26, 26, 26));
		p.drawText(body, Qt::AlignCenter, _text);
	}

private:
	QString _text;
};

class ClawdPetWidget final : public QWidget {
public:
	explicit ClawdPetWidget(not_null<Window::MainWindow*> window)
	: QWidget(window.get())
	, _window(window)
	, _bubble(new ClawdBubbleWidget(window.get())) {
		setAttribute(Qt::WA_TranslucentBackground, true);
		setMouseTracking(true);
		setCursor(Qt::OpenHandCursor);
		hide();

		_tick.setTimerType(Qt::CoarseTimer);
		_tick.setInterval(33); // ~30 FPS
		connect(&_tick, &QTimer::timeout, this, [=] { step(); });
		_window->installEventFilter(this);

		_holdTimer.setSingleShot(true);
		_holdTimer.setTimerType(Qt::CoarseTimer);
		_holdTimer.setInterval(420);
		connect(&_holdTimer, &QTimer::timeout, this, [=] {
			if (_dragging && !_dragMoved) {
				_petting = true;
				_expr = "happy";
				_exprTimer = 1.6;
				say(Pick({ "Мрр…", "Ещё!", "Приятно ♥", "Хи-хи", "Лучший день!" }));
				spawnParticle("heart");
				spawnParticle("heart");
			}
		});

		Manager::instance().changes() | rpl::on_next([=] {
			reloadConfig();
		}, _lifetime);
		Manager::instance().userSentMessage() | rpl::on_next([=](const QString &text) {
			if (!_enabled || !_tgEvents) return;
			const auto lower = text.toLower();
			if (lower.contains(QString::fromUtf8("привет")) || lower.contains(u"hi"_q) || lower.contains(u"hello"_q)) {
				_expr = "happy";
				_exprTimer = 2.0;
				hop(-240);
				say(Pick({ "Привет-привет!", "И тебе привет!", "*машет*" }));
				spawnParticle("heart");
			} else if (lower.contains(QString::fromUtf8("люблю")) || lower.contains(u"love"_q) || text.contains(QString::fromUtf8("♥"))) {
				_expr = "happy";
				_exprTimer = 2.2;
				say(Pick({ "Ааа, мило ♥", "♥♥♥", "Любовь!" }));
				spawnParticle("heart");
				spawnParticle("heart");
			} else if (lower.contains(QString::fromUtf8("ахах")) || lower.contains(QString::fromUtf8("хаха")) || lower.contains(u"lol"_q)) {
				_expr = "happy";
				_exprTimer = 1.8;
				hop(-200);
				say(Pick({ "Ахаха!", "Хи-хи-хи", "Смешно!" }));
				spawnParticle("spark");
			} else if (text.size() > 140) {
				_expr = "surprised";
				_exprTimer = 2.0;
				say(Pick({ "Ого, целое эссе", "Много букв!" }));
			} else {
				_expr = "happy";
				_exprTimer = 1.2;
				if (QRandomGenerator::global()->bounded(3) == 0) {
					say(Pick({ "Отправлено!", "Улетело!", "Пиу!" }));
				}
			}
			wakeUp();
		}, _lifetime);

		reloadConfig();
		QTimer::singleShot(1200, this, [=] {
			reloadConfig();
			ensureOnTop();
		});
	}

	~ClawdPetWidget() override {
		if (_window) {
			_window->removeEventFilter(this);
		}
		delete _bubble;
	}

	void ensureOnTop() {
		if (!_enabled) {
			return;
		}
		auto *parent = parentWidget();
		if (!parent) {
			return;
		}
		if (parent->width() > width() && parent->height() > height()) {
			const auto maxX = double(std::max(0, parent->width() - width()));
			const auto maxY = double(std::max(0, parent->height() - height() - 4));
			_x = std::clamp(_x, 0.0, maxX);
			_y = std::clamp(_y, 24.0, maxY);
			move(int(_x), int(_y));
		}
		if (!isVisible()) {
			show();
		}
		const auto &kids = parent->children();
		if (!kids.isEmpty() && kids.last() != this && kids.last() != _bubble) {
			raise();
			if (_bubble && _bubble->isVisible()) {
				_bubble->raise();
			}
		}
	}

	void reloadConfig() {
		bool foundEnabled = false;
		if (!Manager::instance().safeMode()) {
			for (const auto &p : Manager::instance().plugins()) {
				if (p.id == u"clawd_pet"_q && p.enabled) {
					foundEnabled = true;
					break;
				}
			}
		}
		bool showFlag = true;
		int sizeIdx = 1;
		int colorIdx = 0;
		bool gravity = true;
		bool wander = true;
		bool phrases = true;
		bool tgEvents = true;
		int sleepIdx = 1;
		if (foundEnabled) {
			const auto settings = Manager::instance().pluginSettings(u"clawd_pet"_q);
			if (!settings.empty()) {
				for (const auto &s : settings) {
					if (s.key == u"show"_q) showFlag = s.boolValue;
					else if (s.key == u"size"_q) sizeIdx = s.intValue;
					else if (s.key == u"color"_q) colorIdx = s.intValue;
					else if (s.key == u"gravity"_q) gravity = s.boolValue;
					else if (s.key == u"wander"_q) wander = s.boolValue;
					else if (s.key == u"phrases"_q) phrases = s.boolValue;
					else if (s.key == u"tg_events"_q) tgEvents = s.boolValue;
					else if (s.key == u"sleep"_q) sleepIdx = s.intValue;
				}
			} else {
				QFile f(Manager::instance().pluginsDir() + u"/.settings/clawd_pet.json"_q);
				if (f.open(QIODevice::ReadOnly)) {
					const auto o = QJsonDocument::fromJson(f.readAll()).object();
					if (o.contains(u"show"_q)) showFlag = o.value(u"show"_q).toBool(true);
					if (o.contains(u"size"_q)) sizeIdx = o.value(u"size"_q).toInt(1);
					if (o.contains(u"color"_q)) colorIdx = o.value(u"color"_q).toInt(0);
					if (o.contains(u"gravity"_q)) gravity = o.value(u"gravity"_q).toBool(true);
					if (o.contains(u"wander"_q)) wander = o.value(u"wander"_q).toBool(true);
					if (o.contains(u"phrases"_q)) phrases = o.value(u"phrases"_q).toBool(true);
					if (o.contains(u"tg_events"_q)) tgEvents = o.value(u"tg_events"_q).toBool(true);
					if (o.contains(u"sleep"_q)) sleepIdx = o.value(u"sleep"_q).toInt(1);
				}
			}
		}

		const auto wasEnabled = _enabled;
		_enabled = foundEnabled && showFlag;
		_unit = PixelSizeFor(sizeIdx);
		_palette = PaletteAt(colorIdx);
		_gravity = gravity;
		_wander = wander;
		_phrases = phrases;
		_tgEvents = tgEvents;
		constexpr int kSleepSec[] = { 60, 180, 600, 0 };
		_sleepSec = kSleepSec[std::clamp(sleepIdx, 0, 3)];

		const auto pw = kGridW * _unit + 24;
		const auto ph = kGridH * _unit + 28;
		resize(pw, ph);

		if (_enabled) {
			if (!wasEnabled || (_x == 120.0 && _y == 120.0 && parentWidget() && parentWidget()->width() > 300)) {
				if (auto *p = parentWidget(); p && p->width() > width() && p->height() > height()) {
					_x = std::max(20.0, p->width() - width() - 60.0);
					_y = std::max(40.0, p->height() - height() - 80.0);
				}
				move(int(_x), int(_y));
				if (!wasEnabled) {
					_lastInteract = nowSec();
					say(Pick({ "Привет!", "Я Clawd!", "О, это ты!" }));
				}
			}
			ensureOnTop();
			if (!_tick.isActive()) _tick.start();
		} else {
			_tick.stop();
			_bubble->hide();
			hide();
		}
		update();
	}

protected:
	bool eventFilter(QObject *watched, QEvent *e) override {
		if (watched == _window.get() && _enabled) {
			const auto t = e->type();
			if (t == QEvent::ChildAdded
				|| t == QEvent::ChildPolished
				|| t == QEvent::Resize
				|| t == QEvent::Show) {
				QTimer::singleShot(0, this, [=] { ensureOnTop(); });
			}
		}
		return QWidget::eventFilter(watched, e);
	}
	void mousePressEvent(QMouseEvent *e) override {
		if (e->button() == Qt::RightButton) {
			showContextMenu(e->globalPosition().toPoint());
			return;
		}
		if (e->button() != Qt::LeftButton) return;
		wakeUp();
		_dragging = true;
		_dragMoved = false;
		_petting = false;
		_pressPos = e->globalPosition().toPoint();
		_dragOffset = _pressPos - pos();
		_lastDragPos = _pressPos;
		_lastDragMs = QDateTime::currentMSecsSinceEpoch();
		_vx = 0;
		_vy = 0;
		_holdTimer.start();
		setCursor(Qt::ClosedHandCursor);
	}

	void mouseMoveEvent(QMouseEvent *e) override {
		if (!_dragging) return;
		const auto gp = e->globalPosition().toPoint();
		if ((gp - _pressPos).manhattanLength() > 6) {
			_dragMoved = true;
			_holdTimer.stop();
			if (!_petting) {
				_expr = "surprised";
				_exprTimer = 0.4;
			}
		}
		if (_petting) {
			if (QRandomGenerator::global()->bounded(5) == 0) {
				spawnParticle("heart");
			}
			return;
		}
		if (_dragMoved && parentWidget()) {
			const auto np = gp - _dragOffset;
			_x = std::clamp(double(np.x()), 0.0, double(std::max(0, parentWidget()->width() - width())));
			_y = std::clamp(double(np.y()), 0.0, double(std::max(0, parentWidget()->height() - height())));
			move(int(_x), int(_y));
			const auto nowMs = QDateTime::currentMSecsSinceEpoch();
			const auto dt = std::max(0.016, (nowMs - _lastDragMs) / 1000.0);
			_vx = (gp.x() - _lastDragPos.x()) / dt * 0.55;
			_vy = (gp.y() - _lastDragPos.y()) / dt * 0.55;
			_lastDragPos = gp;
			_lastDragMs = nowMs;
			updateBubblePos();
		}
	}

	void mouseReleaseEvent(QMouseEvent *e) override {
		if (e->button() != Qt::LeftButton) return;
		_holdTimer.stop();
		setCursor(Qt::OpenHandCursor);
		if (!_dragMoved && !_petting) {
			_expr = "surprised";
			_exprTimer = 0.8;
			hop(-260);
			say(Pick({ "Ой!", "Эй!", "Чего?", "Я тут!", "Хи!" }));
			spawnParticle("spark");
		} else if (_dragMoved && std::hypot(_vx, _vy) > 380.0) {
			say(Pick({ "Уиии!", "Я лечу!", "Ваааа!" }));
		}
		_dragging = false;
		_petting = false;
	}

	void mouseDoubleClickEvent(QMouseEvent *e) override {
		if (e->button() != Qt::LeftButton) return;
		wakeUp();
		_expr = "happy";
		_exprTimer = 1.4;
		hop(-420);
		say(Pick({ "Хоп!", "Йе!", "Ура!" }));
		spawnParticle("spark");
	}

	void paintEvent(QPaintEvent *) override {
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing, false);
		const auto u = _unit;
		const auto ox = (width() - kGridW * u) / 2;
		const auto oy = height() - kGridH * u - 4 + (_breathing ? int(std::round(std::sin(_time * 2.8) * 1.2)) : 0);

		// Ground shadow
		p.setRenderHint(QPainter::Antialiasing, true);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0, 0, 0, 48));
		p.drawEllipse(QRectF(ox + u * 2, height() - 7, kGridW * u - u * 4, 6));
		p.setRenderHint(QPainter::Antialiasing, false);

		// Draw 18x13 pixel-art Clawd!
		const auto fill = [&](int x, int y, int w, int h, const QColor &c) {
			p.fillRect(ox + x * u, oy + y * u, w * u, h * u, c);
		};

		const auto body = _palette.body;
		const auto eye = _palette.eye;
		const auto legShift = _walking ? (int(std::floor(_time * 8.0)) % 2) : 0;

		// Arms
		const auto armY = (_expr == "happy") ? 3 : 5;
		fill(0, armY, 2, 3, body);
		fill(16, armY, 2, 3, body);
		// Main torso/head block
		fill(2, 1, 14, 9, body);
		// Top subtle crown ears/pixels
		fill(3, 0, 12, 1, body);
		// 4 legs with walk stride
		fill(3, 10, 2, 3 - legShift, body);
		fill(6, 10, 2, 2 + legShift, body);
		fill(10, 10, 2, 3 - legShift, body);
		fill(13, 10, 2, 2 + legShift, body);

		// Eyes
		if (_sleeping) {
			fill(5, 5, 2, 1, eye);
			fill(11, 5, 2, 1, eye);
		} else if (_blink) {
			fill(5, 5, 2, 1, eye);
			fill(11, 5, 2, 1, eye);
		} else if (_expr == "happy") {
			fill(5, 4, 2, 1, eye);
			fill(4, 5, 1, 1, eye);
			fill(7, 5, 1, 1, eye);
			fill(11, 4, 2, 1, eye);
			fill(10, 5, 1, 1, eye);
			fill(13, 5, 1, 1, eye);
		} else {
			const auto look = _look;
			fill(5 + look, 4, 2, 2, eye);
			fill(11 + look, 4, 2, 2, eye);
		}
		if (_expr == "surprised") {
			fill(8, 7, 2, 2, eye);
		}

		// Particles
		for (const auto &pt : _particles) {
			const auto alpha = std::clamp(1.0 - pt.life / pt.maxLife, 0.0, 1.0);
			p.save();
			p.setOpacity(alpha);
			p.setFont(QFont(font().family(), 10, QFont::Bold));
			if (pt.kind == "heart") {
				p.setPen(QColor(0xFF, 0x5C, 0x7A));
				p.drawText(int(pt.x), int(pt.y), QString::fromUtf8("♥"));
			} else if (pt.kind == "zzz") {
				p.setPen(QColor(0x8F, 0xA3, 0xBF));
				p.drawText(int(pt.x), int(pt.y), u"z"_q);
			} else {
				p.setPen(QColor(0xFF, 0xC9, 0x4D));
				p.drawText(int(pt.x), int(pt.y), QString::fromUtf8("✦"));
			}
			p.restore();
		}
	}

private:
	static double nowSec() {
		return QDateTime::currentMSecsSinceEpoch() / 1000.0;
	}

	void wakeUp() {
		_lastInteract = nowSec();
		if (_sleeping) {
			_sleeping = false;
			say(Pick({ "А? Что?", "Я не спал!", "*зевает*" }));
		}
	}

	void hop(double vy) {
		_vy = vy;
		_onGround = false;
	}

	void say(const QString &text) {
		if (!_phrases) return;
		_bubbleText = text;
		_bubbleTimer = 3.2;
		_bubble->showText(text, QPoint(int(_x) + width() / 2, int(_y)));
	}

	void updateBubblePos() {
		if (_bubbleTimer > 0 && _bubble->isVisible()) {
			_bubble->showText(_bubbleText, QPoint(int(_x) + width() / 2, int(_y)));
		}
	}

	void spawnParticle(const char *kind) {
		Particle pt;
		pt.kind = QString::fromLatin1(kind);
		pt.x = width() * 0.35 + QRandomGenerator::global()->bounded(std::max(1, int(width() * 0.3)));
		pt.y = 14.0;
		pt.vx = (QRandomGenerator::global()->bounded(40) - 20);
		pt.vy = -26.0 - QRandomGenerator::global()->bounded(18);
		pt.life = 0.0;
		pt.maxLife = 1.1;
		_particles.push_back(pt);
	}

	void showContextMenu(const QPoint &globalPos) {
		QMenu menu(this);
		menu.addAction(QString::fromUtf8("Погладить ♥"), this, [=] {
			wakeUp();
			_expr = "happy";
			_exprTimer = 1.8;
			say(Pick({ "Мрр…", "Ещё!", "Приятно ♥" }));
			spawnParticle("heart");
			spawnParticle("heart");
		});
		menu.addAction(QString::fromUtf8("Прыжок"), this, [=] {
			wakeUp();
			hop(-380);
			say(Pick({ "Хоп!", "Уиии!" }));
		});
		menu.addAction(QString::fromUtf8("Настройки Clawd"), this, [=] {
			if (const auto sc = _window->sessionController()) {
				ShowPluginSettingsBox(sc, u"clawd_pet"_q, u"Clawd"_q);
			}
		});
		menu.addSeparator();
		menu.addAction(QString::fromUtf8("Отключить Clawd"), this, [=] {
			Manager::instance().setPluginEnabled(u"clawd_pet"_q, false);
		});
		menu.exec(globalPos);
	}

	void step() {
		auto *parent = parentWidget();
		if (!parent || !_enabled) return;

		const auto dt = 0.033;
		_time += dt;

		if (_exprTimer > 0) {
			_exprTimer -= dt;
			if (_exprTimer <= 0) _expr.clear();
		}
		if (_bubbleTimer > 0) {
			_bubbleTimer -= dt;
			if (_bubbleTimer <= 0) _bubble->hide();
			else updateBubblePos();
		}

		// Blinking
		_blinkTimer -= dt;
		if (_blinkTimer <= 0) {
			_blink = !_blink;
			_blinkTimer = _blink ? 0.14 : (2.2 + QRandomGenerator::global()->bounded(30) / 10.0);
		}

		// Sleep check
		if (_sleepSec > 0 && !_sleeping && !_dragging && (nowSec() - _lastInteract > _sleepSec)) {
			_sleeping = true;
			_walking = false;
		}
		if (_sleeping && QRandomGenerator::global()->bounded(45) == 0) {
			spawnParticle("zzz");
		}

		// Physics
		if (!_dragging) {
			const auto maxX = double(std::max(0, parent->width() - width()));
			const auto maxY = double(std::max(0, parent->height() - height() - 4));
			if (_gravity) {
				_vy += 980.0 * dt;
			}
			_x += _vx * dt;
			_y += _vy * dt;
			if (_x < 0) { _x = 0; _vx = -_vx * 0.55; _look = 1; }
			if (_x > maxX) { _x = maxX; _vx = -_vx * 0.55; _look = -1; }
			if (_y < 24) { _y = 24; _vy = -_vy * 0.4; }
			if (_y >= maxY) {
				_y = maxY;
				if (std::abs(_vy) > 120.0) _vy = -_vy * 0.35;
				else _vy = 0;
				_vx *= 0.86;
				_onGround = true;
			} else {
				_onGround = false;
			}

			// Autonomous wandering
			if (_wander && !_sleeping && _onGround && std::abs(_vx) < 25.0) {
				_wanderTimer -= dt;
				if (_wanderTimer <= 0) {
					if (!_walking && QRandomGenerator::global()->bounded(2) == 0) {
						_walking = true;
						_walkTarget = QRandomGenerator::global()->bounded(std::max(1, int(maxX)));
						_wanderTimer = 2.0 + QRandomGenerator::global()->bounded(3);
					} else {
						_walking = false;
						_wanderTimer = 2.5 + QRandomGenerator::global()->bounded(4);
					}
				}
				if (_walking) {
					const auto diff = _walkTarget - _x;
					if (std::abs(diff) < 8.0) {
						_walking = false;
					} else {
						_look = (diff > 0) ? 1 : -1;
						_x += _look * 42.0 * dt;
					}
				}
			}
			move(int(_x), int(_y));
		}

		// Particles update
		for (auto it = _particles.begin(); it != _particles.end(); ) {
			it->life += dt;
			it->x += it->vx * dt;
			it->y += it->vy * dt;
			if (it->life >= it->maxLife) it = _particles.erase(it);
			else ++it;
		}

		ensureOnTop();
		update();
	}

	not_null<Window::MainWindow*> _window;
	ClawdBubbleWidget *_bubble = nullptr;
	QTimer _tick;
	QTimer _holdTimer;
	rpl::lifetime _lifetime;

	bool _enabled = false;
	int _unit = 4;
	ClawdPalette _palette = PaletteAt(0);
	bool _gravity = true;
	bool _wander = true;
	bool _phrases = true;
	bool _tgEvents = true;
	int _sleepSec = 180;

	double _x = 120.0;
	double _y = 120.0;
	double _vx = 0.0;
	double _vy = 0.0;
	bool _onGround = false;
	bool _dragging = false;
	bool _dragMoved = false;
	bool _petting = false;
	QPoint _pressPos;
	QPoint _dragOffset;
	QPoint _lastDragPos;
	qint64 _lastDragMs = 0;

	double _time = 0.0;
	double _lastInteract = 0.0;
	double _exprTimer = 0.0;
	double _bubbleTimer = 0.0;
	double _blinkTimer = 2.5;
	double _wanderTimer = 3.0;
	double _walkTarget = 120.0;
	bool _blink = false;
	bool _sleeping = false;
	bool _walking = false;
	bool _breathing = true;
	int _look = 0;
	QString _expr;
	QString _bubbleText;
	std::vector<Particle> _particles;
};

} // namespace

void AttachClawdOverlay(not_null<Window::MainWindow*> window) {
	new ClawdPetWidget(window);
}

} // namespace Plugins
