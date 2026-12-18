/*
 * MobileVirtualMouseOverlay.h - on-screen cursor and button bar of the virtual mouse mode
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef LMMS_GUI_MOBILE_VIRTUAL_MOUSE_OVERLAY_H
#define LMMS_GUI_MOBILE_VIRTUAL_MOUSE_OVERLAY_H

#include "lmmsconfig.h"

#ifdef LMMS_BUILD_ANDROID

#include <QHash>
#include <QObject>
#include <QPointF>
#include <QPointer>

class QWidget;

namespace lmms::gui::mobile
{

class CursorLayer;

/**
 * Draws the virtual mouse cursor on top of every top-level window (the main window,
 * dialogs, menus) and a small bar with toggles on the main window.
 */
class VirtualMouseOverlay : public QObject
{
	Q_OBJECT
public:
	enum class Button { None, DragLock, RightClick, MiddleClick, Ctrl, Shift, Alt };

	explicit VirtualMouseOverlay(QObject* parent = nullptr);
	~VirtualMouseOverlay() override;

	void setActive(bool active);
	bool isActive() const { return m_active; }

	void setBarVisible(bool visible);

	QPointF cursor() const { return m_cursor; }
	void setCursor(const QPointF& globalPos);

	//! Which bar button is under the given global position (None if none)
	Button buttonAt(const QPointF& globalPos) const;
	bool isOn(Button button) const;
	void setOn(Button button, bool on);
	void toggle(Button button);

	Qt::KeyboardModifiers stickyModifiers() const;

	bool eventFilter(QObject* watched, QEvent* event) override;

private:
	friend class CursorLayer;

	void attach(QWidget* window);
	void detachAll();
	void updateAll();

	bool m_active = false;
	bool m_barVisible = true;
	QPointF m_cursor;
	unsigned m_toggles = 0; //!< bit mask indexed by Button
	QHash<QWidget*, CursorLayer*> m_layers;
	CursorLayer* m_barOwner = nullptr;
};

} // namespace lmms::gui::mobile

#endif // LMMS_BUILD_ANDROID

#endif // LMMS_GUI_MOBILE_VIRTUAL_MOUSE_OVERLAY_H
