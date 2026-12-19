/*
 * MobileInputManager.h - touch / virtual mouse / keyboard+mouse input handling for Android
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef LMMS_GUI_MOBILE_INPUT_MANAGER_H
#define LMMS_GUI_MOBILE_INPUT_MANAGER_H

#include "lmmsconfig.h"

#ifdef LMMS_BUILD_ANDROID

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QTimer>
#include <QWindow>

#include "MobileSettings.h"

class QTouchEvent;

namespace lmms::gui::mobile
{

class VirtualMouseOverlay;

/**
 * Turns touchscreen input into the mouse and wheel events the desktop widgets expect.
 *
 * Qt's own touch-to-mouse synthesis is switched off (see main.cpp); every touch event is
 * consumed here and re-injected according to the current InputMode. Real mouse and keyboard
 * events are never touched.
 */
class InputManager : public QObject
{
	Q_OBJECT
public:
	explicit InputManager(QObject* parent = nullptr);
	~InputManager() override;

	static InputManager* instance() { return s_instance; }

	InputMode mode() const { return m_mode; }
	void setMode(InputMode mode);
	void reloadSettings();

	bool eventFilter(QObject* watched, QEvent* event) override;

signals:
	void modeChanged(InputMode mode);

private:
	struct Finger
	{
		QPointF start;
		QPointF pos;
		QPointF last;
		qint64 downMs = 0;
	};

	enum class State { Idle, Pending, Pressed, Dragging, VmMove, VmDrag, BarPress, Gesture, Consumed };

	bool handleTouch(QWindow* window, QTouchEvent* event);

	// per-finger callbacks; the finger is already in / still in m_fingers
	void fingerDown(int id);
	void fingerMoved();
	void fingerUp(int id);

	void touchDown(int id);
	void touchMoved();
	void touchUp(int id);
	void vmDown(int id);
	void vmMoved();
	void vmUp(int id);

	void startGesture();
	void gestureMoved(const QPointF& at);

	void cancelAll();
	void cancelPress();

	// event injection
	QWindow* windowAt(const QPointF& global) const;
	Qt::KeyboardModifiers modifiers() const;
	void sendMouse(QWindow* window, QEvent::Type type, const QPointF& global, Qt::MouseButton button);
	void sendWheel(QWindow* window, const QPointF& global, QPoint angleDelta, Qt::KeyboardModifiers extra);
	void pressButton(Qt::MouseButton button, const QPointF& global, QWindow* window);
	void releaseButton(Qt::MouseButton button, const QPointF& global);
	void moveMouse(const QPointF& global, QWindow* window);
	void click(Qt::MouseButton button, const QPointF& global, QWindow* window);

	QPointF primaryPos() const;
	QPointF centroid() const;
	double fingerDistance() const;
	double slop() const;

	static InputManager* s_instance;

	InputMode m_mode = InputMode::Touch;
	VirtualMouseOverlay* m_overlay = nullptr;

	// cached settings
	bool m_longPressEnabled = true;
	bool m_ignoreTouchInKbm = false;
	bool m_showBar = true;
	bool m_fullRepaint = true;
	double m_pointerSpeed = 1.2;

	// touch tracking
	QHash<int, Finger> m_fingers;
	QPointer<QWindow> m_touchWindow;     //!< window that receives the touch stream
	QPointer<QWindow> m_pressWindow;     //!< window that received the last button press
	State m_state = State::Idle;
	bool m_ignoreUntilAllUp = false;
	int m_maxFingers = 0;
	int m_primaryId = -1;
	QTimer m_pressTimer;
	QTimer m_longPressTimer;
	QTimer m_refreshTimer; //!< periodic full repaint, heals stale blocks
	QElapsedTimer m_clock;

	// mouse state
	Qt::MouseButtons m_held;
	Qt::MouseButton m_lastPressButton = Qt::NoButton;
	qint64 m_lastPressMs = 0;
	QPointF m_lastPressPos;

	// virtual mouse
	bool m_tapCandidate = false;
	double m_vmMoved = 0;
	qint64 m_lastTapMs = -10000;
	bool m_dragLockHeld = false;
	int m_barButton = 0;

	// gestures
	QPointF m_gCenter;
	double m_gDist = 0;
	double m_gScrollX = 0, m_gScrollY = 0, m_gZoom = 0;
	double m_gTravel = 0;
	qint64 m_gStartMs = 0;
};

} // namespace lmms::gui::mobile

#endif // LMMS_BUILD_ANDROID

#endif // LMMS_GUI_MOBILE_INPUT_MANAGER_H
