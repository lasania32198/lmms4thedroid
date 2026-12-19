/*
 * InputManager.cpp - touch / virtual mouse / keyboard+mouse input handling for Android
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#include "MobileInputManager.h"

#ifdef LMMS_BUILD_ANDROID

#include <QApplication>
#include <QGuiApplication>
#include <QMouseEvent>
#include <QScreen>
#include <QStyleHints>
#include <QTouchEvent>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "MobileVirtualMouseOverlay.h"

namespace lmms::gui::mobile
{

namespace
{
constexpr int PressDelayMs = 40;      // lets a second finger arrive before a click is sent
constexpr int LongPressMs = 550;
constexpr int TapMaxMs = 250;
constexpr int DoubleClickMs = 400;
constexpr int DoubleTapMs = 300;
constexpr double ScrollUnitPx = 12.0; // finger travel per wheel step
constexpr double ZoomStep = 0.12;     // log2 of pinch ratio per zoom step
const QPointF OffScreen{-30000, -30000};

double length(const QPointF& p) { return std::hypot(p.x(), p.y()); }
} // namespace

InputManager* InputManager::s_instance = nullptr;

InputManager::InputManager(QObject* parent)
	: QObject(parent)
{
	s_instance = this;
	m_clock.start();

	m_overlay = new VirtualMouseOverlay(this);

	m_pressTimer.setSingleShot(true);
	m_longPressTimer.setSingleShot(true);

	connect(&m_pressTimer, &QTimer::timeout, this, [this] {
		if (m_state != State::Pending || !m_fingers.contains(m_primaryId)) { return; }
		pressButton(Qt::LeftButton, m_fingers[m_primaryId].pos, m_touchWindow);
		m_state = State::Pressed;
	});

	connect(&m_longPressTimer, &QTimer::timeout, this, [this] {
		if ((m_state != State::Pending && m_state != State::Pressed) || !m_fingers.contains(m_primaryId)) { return; }
		const QPointF at = m_fingers[m_primaryId].start;
		m_pressTimer.stop();
		cancelPress();
		click(Qt::RightButton, at, m_touchWindow);
		m_state = State::Consumed;
	});

	if (const auto screen = QGuiApplication::primaryScreen())
	{
		qInfo("LMMS: screen %dx%d logical, devicePixelRatio %.3f, logical DPI %.1f, QT_SCALE_FACTOR=%s",
			screen->size().width(), screen->size().height(), screen->devicePixelRatio(),
			screen->logicalDotsPerInch(), qgetenv("QT_SCALE_FACTOR").constData());
	}
	// Safety net for flush paths that bypass the UpdateRequest hook: a few full
	// repaints per second make any stale block disappear on its own.
	m_refreshTimer.setInterval(250);
	connect(&m_refreshTimer, &QTimer::timeout, this, [this] {
		if (!m_fullRepaint) { return; }
		for (QWidget* w : QApplication::topLevelWidgets())
		{
			if (w->isVisible()) { w->update(); }
		}
	});
	m_refreshTimer.start();

	reloadSettings();
	qApp->installEventFilter(this);
	setMode(Settings::inputMode());
}

InputManager::~InputManager()
{
	if (s_instance == this) { s_instance = nullptr; }
}

void InputManager::reloadSettings()
{
	m_longPressEnabled = Settings::longPressRightClick();
	m_ignoreTouchInKbm = Settings::ignoreTouchInKeyboardMouse();
	m_showBar = Settings::showVirtualButtons();
	m_fullRepaint = Settings::fullRepaint();
	m_pointerSpeed = Settings::pointerSpeed();
	m_overlay->setBarVisible(m_showBar);
}

void InputManager::setMode(InputMode mode)
{
	cancelAll();
	m_fingers.clear();
	m_state = State::Idle;

	m_mode = mode;
	m_overlay->setActive(mode == InputMode::VirtualMouse);
	if (mode == InputMode::VirtualMouse)
	{
		if (const auto screen = QGuiApplication::primaryScreen())
		{
			m_overlay->setCursor(screen->geometry().center());
		}
	}
	emit modeChanged(mode);
}

// ---------------------------------------------------------------------------
// event filter
// ---------------------------------------------------------------------------

bool InputManager::eventFilter(QObject* watched, QEvent* event)
{
	switch (event->type())
	{
	case QEvent::UpdateRequest:
	{
		// Qt's Android raster backend only writes the dirty rectangle into a
		// buffer the GPU driver may not have preserved, so partial updates leave
		// stale pieces of older frames on screen. Marking the whole window dirty
		// just before Qt processes this request makes every flush complete.
		// (update() does not post another request: one is already pending.)
		if (m_fullRepaint)
		{
			const auto widget = qobject_cast<QWidget*>(watched);
			if (widget && widget->isWindow() && widget->isVisible()) { widget->update(); }
		}
		return false;
	}
	case QEvent::TouchBegin:
	case QEvent::TouchUpdate:
	case QEvent::TouchEnd:
	case QEvent::TouchCancel:
	{
		const auto window = qobject_cast<QWindow*>(watched);
		if (!window) { return false; }
		return handleTouch(window, static_cast<QTouchEvent*>(event));
	}
	default:
		return false;
	}
}

bool InputManager::handleTouch(QWindow* window, QTouchEvent* event)
{
	if (event->type() == QEvent::TouchCancel)
	{
		cancelAll();
		m_fingers.clear();
		m_state = State::Idle;
		m_ignoreUntilAllUp = false;
		return true;
	}

	if (m_fingers.isEmpty()) { m_touchWindow = window; }

	bool moved = false;
	const auto now = m_clock.elapsed();

	for (const auto& point : event->points())
	{
		const int id = point.id();
		switch (point.state())
		{
		case QEventPoint::State::Pressed:
		{
			Finger finger;
			finger.start = finger.pos = finger.last = point.globalPosition();
			finger.downMs = now;
			m_fingers.insert(id, finger);

			if (m_fingers.size() >= 4 && !m_ignoreUntilAllUp)
			{
				// Escape hatch: four fingers always bring back plain touch input
				cancelAll();
				m_ignoreUntilAllUp = true;
				if (m_mode != InputMode::Touch)
				{
					Settings::setInputMode(InputMode::Touch);
					setMode(InputMode::Touch);
					m_ignoreUntilAllUp = true;
					// setMode cleared the finger list, so re-add the ones we know about
					m_fingers.insert(id, finger);
				}
			}
			else
			{
				fingerDown(id);
			}
			break;
		}
		case QEventPoint::State::Released:
			if (m_fingers.contains(id))
			{
				auto& finger = m_fingers[id];
				finger.last = finger.pos;
				finger.pos = point.globalPosition();
				fingerUp(id);
			}
			break;
		default:
		{
			const auto it = m_fingers.find(id);
			if (it != m_fingers.end() && it->pos != point.globalPosition())
			{
				it->last = it->pos;
				it->pos = point.globalPosition();
				moved = true;
			}
			break;
		}
		}
	}

	if (moved) { fingerMoved(); }
	return true; // touch is always consumed here; Qt must not synthesize anything else
}

void InputManager::fingerDown(int id)
{
	if (m_ignoreUntilAllUp) { return; }
	if (m_mode == InputMode::KeyboardMouse && m_ignoreTouchInKbm) { return; }
	m_maxFingers = std::max<int>(m_maxFingers, m_fingers.size());
	if (m_mode == InputMode::VirtualMouse) { vmDown(id); } else { touchDown(id); }
}

void InputManager::fingerMoved()
{
	if (m_ignoreUntilAllUp) { return; }
	if (m_mode == InputMode::KeyboardMouse && m_ignoreTouchInKbm) { return; }
	if (m_mode == InputMode::VirtualMouse) { vmMoved(); } else { touchMoved(); }
}

void InputManager::fingerUp(int id)
{
	const bool suppressed = m_ignoreUntilAllUp || (m_mode == InputMode::KeyboardMouse && m_ignoreTouchInKbm);
	if (!suppressed)
	{
		if (m_mode == InputMode::VirtualMouse) { vmUp(id); } else { touchUp(id); }
	}

	m_fingers.remove(id);
	if (m_fingers.isEmpty())
	{
		m_pressTimer.stop();
		m_longPressTimer.stop();
		m_state = State::Idle;
		m_maxFingers = 0;
		m_ignoreUntilAllUp = false;
	}
}

// ---------------------------------------------------------------------------
// Touch mode: direct manipulation
// ---------------------------------------------------------------------------

void InputManager::touchDown(int id)
{
	if (m_fingers.size() == 1)
	{
		m_primaryId = id;
		m_state = State::Pending;
		m_pressTimer.start(PressDelayMs);
		if (m_longPressEnabled) { m_longPressTimer.start(LongPressMs); }
		return;
	}

	switch (m_state)
	{
	case State::Pending:
		m_pressTimer.stop();
		m_longPressTimer.stop();
		m_state = State::Gesture;
		startGesture();
		break;
	case State::Pressed:
		m_longPressTimer.stop();
		cancelPress();
		m_state = State::Gesture;
		startGesture();
		break;
	case State::Gesture:
		startGesture();
		break;
	default: // dragging or already consumed: extra fingers are ignored
		break;
	}
}

void InputManager::touchMoved()
{
	if (m_state == State::Gesture)
	{
		if (m_fingers.size() >= 2) { gestureMoved(centroid()); }
		return;
	}
	if (!m_fingers.contains(m_primaryId)) { return; }
	const Finger& finger = m_fingers[m_primaryId];
	const bool beyondSlop = length(finger.pos - finger.start) > slop();

	switch (m_state)
	{
	case State::Pending:
		if (!beyondSlop) { return; }
		m_pressTimer.stop();
		m_longPressTimer.stop();
		pressButton(Qt::LeftButton, finger.start, m_touchWindow);
		m_state = State::Dragging;
		moveMouse(finger.pos, m_pressWindow);
		break;
	case State::Pressed:
		if (!beyondSlop) { return; }
		m_longPressTimer.stop();
		m_state = State::Dragging;
		moveMouse(finger.pos, m_pressWindow);
		break;
	case State::Dragging:
		moveMouse(finger.pos, m_pressWindow);
		break;
	default:
		break;
	}
}

void InputManager::touchUp(int id)
{
	const int remaining = m_fingers.size() - 1;

	switch (m_state)
	{
	case State::Pending:
		if (id == m_primaryId)
		{
			m_pressTimer.stop();
			m_longPressTimer.stop();
			const Finger& finger = m_fingers[id];
			pressButton(Qt::LeftButton, finger.start, m_touchWindow);
			releaseButton(Qt::LeftButton, finger.pos);
			m_state = remaining > 0 ? State::Consumed : State::Idle;
		}
		break;
	case State::Pressed:
	case State::Dragging:
		if (id == m_primaryId)
		{
			m_longPressTimer.stop();
			releaseButton(Qt::LeftButton, m_fingers[id].pos);
			m_state = remaining > 0 ? State::Consumed : State::Idle;
		}
		break;
	case State::Gesture:
		if (remaining < 2) { m_state = remaining > 0 ? State::Consumed : State::Idle; }
		else { startGesture(); }
		break;
	default:
		break;
	}
}

// ---------------------------------------------------------------------------
// Virtual mouse mode: the finger is a touchpad
// ---------------------------------------------------------------------------

void InputManager::vmDown(int id)
{
	const auto now = m_clock.elapsed();

	if (m_fingers.size() == 1)
	{
		m_primaryId = id;

		// A touch that starts on the button bar never moves the cursor
		const auto button = m_overlay->buttonAt(m_fingers[id].pos);
		if (button != VirtualMouseOverlay::Button::None)
		{
			m_barButton = static_cast<int>(button);
			m_state = State::BarPress;
			return;
		}

		m_state = State::VmMove;
		m_tapCandidate = true;
		m_vmMoved = 0;

		// Double-tap and hold: a double click that can turn into a drag
		if (now - m_lastTapMs < DoubleTapMs)
		{
			pressButton(Qt::LeftButton, m_overlay->cursor(), windowAt(m_overlay->cursor()));
			m_state = State::VmDrag;
			m_tapCandidate = false;
			m_lastTapMs = -10000;
		}
		return;
	}

	// More fingers: a scroll/zoom gesture, or a two/three finger tap
	if (m_state == State::VmMove || m_state == State::Gesture)
	{
		m_tapCandidate = false;
		m_state = State::Gesture;
		startGesture();
	}
}

void InputManager::vmMoved()
{
	if (m_state == State::Gesture)
	{
		if (m_fingers.size() >= 2) { gestureMoved(m_overlay->cursor()); }
		return;
	}
	if ((m_state != State::VmMove && m_state != State::VmDrag) || !m_fingers.contains(m_primaryId)) { return; }

	const Finger& finger = m_fingers[m_primaryId];
	const QPointF delta = finger.pos - finger.last;
	const double travel = length(delta);
	m_vmMoved += travel;
	if (m_vmMoved > slop()) { m_tapCandidate = false; }

	// a little pointer acceleration: fast swipes cover more distance
	const double accel = 1.0 + std::min(travel / 25.0, 1.0);
	QPointF cursor = m_overlay->cursor() + delta * (m_pointerSpeed * accel);
	if (const auto screen = QGuiApplication::primaryScreen())
	{
		const QRectF area = screen->geometry();
		cursor.setX(std::clamp(cursor.x(), area.left(), area.right() - 1));
		cursor.setY(std::clamp(cursor.y(), area.top(), area.bottom() - 1));
	}
	m_overlay->setCursor(cursor);

	const bool holding = m_held.toInt() != 0;
	moveMouse(cursor, holding ? m_pressWindow.data() : nullptr);
}

void InputManager::vmUp(int id)
{
	const auto now = m_clock.elapsed();
	const int remaining = m_fingers.size() - 1;

	switch (m_state)
	{
	case State::BarPress:
	{
		const auto button = m_overlay->buttonAt(m_fingers[id].pos);
		if (static_cast<int>(button) == m_barButton)
		{
			m_overlay->toggle(button);
			if (button == VirtualMouseOverlay::Button::DragLock && !m_overlay->isOn(button) && m_dragLockHeld)
			{
				releaseButton(Qt::LeftButton, m_overlay->cursor());
				m_dragLockHeld = false;
			}
		}
		m_state = remaining > 0 ? State::Consumed : State::Idle;
		break;
	}
	case State::VmMove:
		if (m_tapCandidate && now - m_fingers[id].downMs < TapMaxMs)
		{
			const QPointF cursor = m_overlay->cursor();
			using B = VirtualMouseOverlay::Button;

			if (m_overlay->isOn(B::DragLock))
			{
				// drag lock: tap once to grab, tap again to let go
				if (m_dragLockHeld)
				{
					releaseButton(Qt::LeftButton, cursor);
					m_dragLockHeld = false;
				}
				else
				{
					pressButton(Qt::LeftButton, cursor, windowAt(cursor));
					m_dragLockHeld = true;
				}
			}
			else
			{
				Qt::MouseButton button = Qt::LeftButton;
				if (m_overlay->isOn(B::RightClick)) { button = Qt::RightButton; m_overlay->setOn(B::RightClick, false); }
				else if (m_overlay->isOn(B::MiddleClick)) { button = Qt::MiddleButton; m_overlay->setOn(B::MiddleClick, false); }
				click(button, cursor, windowAt(cursor));
				if (button == Qt::LeftButton) { m_lastTapMs = now; }
			}
		}
		m_state = remaining > 0 ? State::Consumed : State::Idle;
		break;
	case State::VmDrag:
		releaseButton(Qt::LeftButton, m_overlay->cursor());
		m_state = remaining > 0 ? State::Consumed : State::Idle;
		break;
	case State::Gesture:
		if (remaining == 0)
		{
			// a short two- or three-finger tap that did not scroll or pinch
			const bool quick = now - m_gStartMs < TapMaxMs * 2 && m_gTravel < slop() * 2;
			if (quick)
			{
				const QPointF cursor = m_overlay->cursor();
				if (m_maxFingers == 2) { click(Qt::RightButton, cursor, windowAt(cursor)); }
				else if (m_maxFingers == 3) { click(Qt::MiddleButton, cursor, windowAt(cursor)); }
			}
			m_state = State::Idle;
		}
		else if (remaining >= 2)
		{
			startGesture();
		}
		// with exactly one finger left the state stays Gesture (no more scrolling, since
		// vmMoved() needs two fingers) so the final lift can still be recognised as a tap
		break;
	default:
		break;
	}
}

// ---------------------------------------------------------------------------
// gestures: scroll and pinch-zoom
// ---------------------------------------------------------------------------

QPointF InputManager::centroid() const
{
	QPointF sum;
	for (const auto& finger : m_fingers) { sum += finger.pos; }
	return m_fingers.isEmpty() ? QPointF{} : sum / m_fingers.size();
}

double InputManager::fingerDistance() const
{
	if (m_fingers.size() < 2) { return 0; }
	auto ids = m_fingers.keys();
	std::sort(ids.begin(), ids.end());
	return length(m_fingers[ids[0]].pos - m_fingers[ids[1]].pos);
}

void InputManager::startGesture()
{
	m_gCenter = centroid();
	m_gDist = fingerDistance();
	m_gScrollX = m_gScrollY = m_gZoom = 0;
	if (m_gStartMs == 0 || m_fingers.size() <= 2) { m_gTravel = 0; }
	m_gStartMs = m_clock.elapsed();
}

void InputManager::gestureMoved(const QPointF& at)
{
	const QPointF center = centroid();
	const double dist = fingerDistance();
	const QPointF delta = center - m_gCenter;
	m_gCenter = center;
	m_gTravel += length(delta);

	if (m_gDist > 1 && dist > 1)
	{
		m_gZoom += std::log2(dist / m_gDist);
		m_gTravel += std::abs(dist - m_gDist);
	}
	m_gDist = dist;

	QWindow* window = windowAt(at);
	if (!window) { return; }

	if (std::abs(m_gZoom) >= ZoomStep)
	{
		const int steps = static_cast<int>(m_gZoom / ZoomStep);
		m_gZoom -= steps * ZoomStep;
		m_gScrollX = m_gScrollY = 0;
		// pinching out zooms in, like Ctrl + wheel up on the desktop
		sendWheel(window, at, QPoint(0, steps * 120), Qt::ControlModifier);
		return;
	}

	m_gScrollX += delta.x();
	m_gScrollY += delta.y();

	while (std::abs(m_gScrollY) >= ScrollUnitPx)
	{
		const int sign = m_gScrollY > 0 ? 1 : -1;
		sendWheel(window, at, QPoint(0, sign * 40), Qt::NoModifier);
		m_gScrollY -= sign * ScrollUnitPx;
	}
	while (std::abs(m_gScrollX) >= ScrollUnitPx)
	{
		const int sign = m_gScrollX > 0 ? 1 : -1;
		sendWheel(window, at, QPoint(sign * 40, 0), Qt::NoModifier);
		m_gScrollX -= sign * ScrollUnitPx;
	}
}

// ---------------------------------------------------------------------------
// cancelling
// ---------------------------------------------------------------------------

void InputManager::cancelPress()
{
	// Releasing far outside every widget ends the press without triggering a click
	if (m_held.testFlag(Qt::LeftButton)) { releaseButton(Qt::LeftButton, OffScreen); }
}

void InputManager::cancelAll()
{
	m_pressTimer.stop();
	m_longPressTimer.stop();
	for (const auto button : {Qt::LeftButton, Qt::RightButton, Qt::MiddleButton})
	{
		if (m_held.testFlag(button)) { releaseButton(button, OffScreen); }
	}
	m_dragLockHeld = false;
	m_state = State::Idle;
}

// ---------------------------------------------------------------------------
// event injection
// ---------------------------------------------------------------------------

double InputManager::slop() const
{
	return std::max(6.0, static_cast<double>(QGuiApplication::styleHints()->startDragDistance()));
}

Qt::KeyboardModifiers InputManager::modifiers() const
{
	return QGuiApplication::keyboardModifiers() | m_overlay->stickyModifiers();
}

QWindow* InputManager::windowAt(const QPointF& global) const
{
	// An open menu or combo box popup owns the mouse
	if (const auto popup = QApplication::activePopupWidget())
	{
		if (const auto handle = popup->windowHandle()) { return handle; }
	}
	QWidget* widget = QApplication::widgetAt(global.toPoint());
	if (!widget) { widget = QApplication::activeModalWidget(); }
	if (!widget) { widget = QApplication::activeWindow(); }
	if (!widget)
	{
		const auto widgets = QApplication::topLevelWidgets();
		for (QWidget* candidate : widgets)
		{
			if (candidate->isVisible() && candidate->windowHandle()) { widget = candidate; break; }
		}
	}
	return widget && widget->window() ? widget->window()->windowHandle() : nullptr;
}

void InputManager::sendMouse(QWindow* window, QEvent::Type type, const QPointF& global, Qt::MouseButton button)
{
	if (!window) { return; }
	const QPointF local = QPointF(window->mapFromGlobal(global.toPoint()));
	QMouseEvent event(type, local, local, global, button, m_held, modifiers(), Qt::MouseEventSynthesizedByApplication);
	QCoreApplication::sendEvent(window, &event);
}

void InputManager::sendWheel(QWindow* window, const QPointF& global, QPoint angleDelta, Qt::KeyboardModifiers extra)
{
	if (!window) { return; }
	const QPointF local = QPointF(window->mapFromGlobal(global.toPoint()));
	QWheelEvent event(local, global, QPoint(), angleDelta, Qt::NoButton, modifiers() | extra,
		Qt::NoScrollPhase, false, Qt::MouseEventSynthesizedByApplication);
	QCoreApplication::sendEvent(window, &event);
}

void InputManager::pressButton(Qt::MouseButton button, const QPointF& global, QWindow* window)
{
	m_pressWindow = window ? window : windowAt(global);
	if (!m_pressWindow) { return; }

	const auto now = m_clock.elapsed();
	const bool doubleClick = button == m_lastPressButton
		&& now - m_lastPressMs < DoubleClickMs
		&& length(global - m_lastPressPos) < slop() * 2;

	m_held |= button;
	moveMouse(global, m_pressWindow); // make sure the widget under the pointer is current
	sendMouse(m_pressWindow, doubleClick ? QEvent::MouseButtonDblClick : QEvent::MouseButtonPress, global, button);

	if (doubleClick)
	{
		m_lastPressButton = Qt::NoButton;
	}
	else
	{
		m_lastPressButton = button;
		m_lastPressMs = now;
		m_lastPressPos = global;
	}
}

void InputManager::releaseButton(Qt::MouseButton button, const QPointF& global)
{
	if (!m_held.testFlag(button)) { return; }
	m_held &= ~Qt::MouseButtons(button);
	sendMouse(m_pressWindow, QEvent::MouseButtonRelease, global, button);
}

void InputManager::moveMouse(const QPointF& global, QWindow* window)
{
	sendMouse(window ? window : windowAt(global), QEvent::MouseMove, global, Qt::NoButton);
}

void InputManager::click(Qt::MouseButton button, const QPointF& global, QWindow* window)
{
	pressButton(button, global, window);
	releaseButton(button, global);
}

QPointF InputManager::primaryPos() const
{
	return m_fingers.value(m_primaryId).pos;
}

} // namespace lmms::gui::mobile

#endif // LMMS_BUILD_ANDROID
