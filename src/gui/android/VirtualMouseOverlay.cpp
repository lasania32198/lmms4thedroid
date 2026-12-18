/*
 * VirtualMouseOverlay.cpp - on-screen cursor and button bar of the virtual mouse mode
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#include "MobileVirtualMouseOverlay.h"

#ifdef LMMS_BUILD_ANDROID

#include <QApplication>
#include <QEvent>
#include <QMainWindow>
#include <QPainter>
#include <QPolygonF>
#include <QTimer>
#include <QWidget>
#include <array>
#include <utility>

namespace lmms::gui::mobile
{

namespace
{
using Button = VirtualMouseOverlay::Button;

struct BarEntry
{
	Button button;
	const char* label;
};

constexpr std::array<BarEntry, 6> BarEntries{{
	{Button::DragLock, "Drag"},
	{Button::RightClick, "R"},
	{Button::MiddleClick, "M"},
	{Button::Ctrl, "Ctrl"},
	{Button::Shift, "Shift"},
	{Button::Alt, "Alt"},
}};

constexpr int ButtonW = 54;
constexpr int ButtonH = 38;
constexpr int Spacing = 4;
constexpr int Margin = 10;
constexpr QSize CursorSize{18, 26};
} // namespace


//! Transparent child widget covering one top-level window
class CursorLayer : public QWidget
{
public:
	CursorLayer(QWidget* parent, VirtualMouseOverlay* overlay, bool hasBar)
		: QWidget(parent)
		, m_overlay(overlay)
		, m_hasBar(hasBar)
	{
		setAttribute(Qt::WA_TransparentForMouseEvents);
		setAttribute(Qt::WA_NoSystemBackground);
		setFocusPolicy(Qt::NoFocus);
		setGeometry(parent->rect());
		show();
		raise();
	}

	bool hasBar() const { return m_hasBar; }

	QRect barRect() const
	{
		const int n = static_cast<int>(BarEntries.size());
		const int w = n * ButtonW + (n + 1) * Spacing;
		const int h = ButtonH + 2 * Spacing;
		return QRect(width() - w - Margin, height() - h - Margin, w, h);
	}

	QRect buttonRect(int index) const
	{
		const QRect bar = barRect();
		return QRect(bar.left() + Spacing + index * (ButtonW + Spacing), bar.top() + Spacing, ButtonW, ButtonH);
	}

	Button buttonAtLocal(const QPoint& local) const
	{
		if (!m_hasBar || !m_overlay->m_barVisible || !isVisible()) { return Button::None; }
		for (int i = 0; i < static_cast<int>(BarEntries.size()); ++i)
		{
			if (buttonRect(i).contains(local)) { return BarEntries[i].button; }
		}
		return Button::None;
	}

	static QRect cursorRectAt(const QPoint& local)
	{
		return QRect(local - QPoint(3, 3), CursorSize + QSize(6, 6));
	}

	void updateCursor(const QPointF& oldGlobal, const QPointF& newGlobal)
	{
		update(cursorRectAt(mapFromGlobal(oldGlobal.toPoint())));
		update(cursorRectAt(mapFromGlobal(newGlobal.toPoint())));
	}

	void updateBar()
	{
		if (m_hasBar) { update(barRect().adjusted(-2, -2, 2, 2)); }
	}

protected:
	void paintEvent(QPaintEvent*) override
	{
		QPainter p(this);
		p.setRenderHint(QPainter::Antialiasing);

		if (m_hasBar && m_overlay->m_barVisible)
		{
			p.setPen(Qt::NoPen);
			p.setBrush(QColor(20, 20, 20, 170));
			p.drawRoundedRect(barRect(), 8, 8);

			QFont font = p.font();
			font.setBold(true);
			p.setFont(font);

			for (int i = 0; i < static_cast<int>(BarEntries.size()); ++i)
			{
				const bool on = m_overlay->isOn(BarEntries[i].button);
				const QRect r = buttonRect(i);
				p.setPen(QPen(QColor(255, 255, 255, 120), 1));
				p.setBrush(on ? QColor(30, 144, 255, 230) : QColor(70, 70, 70, 220));
				p.drawRoundedRect(r, 6, 6);
				p.setPen(Qt::white);
				p.drawText(r, Qt::AlignCenter, QString::fromLatin1(BarEntries[i].label));
			}
		}

		const QPoint local = mapFromGlobal(m_overlay->cursor().toPoint());
		if (rect().adjusted(-CursorSize.width(), -CursorSize.height(), 0, 0).contains(local))
		{
			// classic arrow, tip at the pointer position
			QPolygonF arrow;
			arrow << QPointF(0, 0) << QPointF(0, 21) << QPointF(5, 16.5) << QPointF(8.5, 25)
				<< QPointF(11.5, 23.7) << QPointF(8, 15.5) << QPointF(15, 15.5);
			p.translate(local);
			p.setPen(QPen(Qt::black, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			p.setBrush(Qt::white);
			p.drawPolygon(arrow);
		}
	}

private:
	VirtualMouseOverlay* m_overlay;
	bool m_hasBar;
};


VirtualMouseOverlay::VirtualMouseOverlay(QObject* parent)
	: QObject(parent)
{
}

VirtualMouseOverlay::~VirtualMouseOverlay()
{
	detachAll();
}

void VirtualMouseOverlay::setActive(bool active)
{
	if (active == m_active) { return; }
	m_active = active;

	if (active)
	{
		qApp->installEventFilter(this);
		const auto windows = QApplication::topLevelWidgets();
		for (QWidget* window : windows)
		{
			if (window->isVisible()) { attach(window); }
		}
	}
	else
	{
		qApp->removeEventFilter(this);
		detachAll();
		m_toggles = 0;
	}
}

void VirtualMouseOverlay::setBarVisible(bool visible)
{
	m_barVisible = visible;
	if (m_active) { updateAll(); }
}

void VirtualMouseOverlay::setCursor(const QPointF& globalPos)
{
	const QPointF old = m_cursor;
	m_cursor = globalPos;
	for (auto layer : std::as_const(m_layers)) { layer->updateCursor(old, globalPos); }
}

VirtualMouseOverlay::Button VirtualMouseOverlay::buttonAt(const QPointF& globalPos) const
{
	if (!m_active || !m_barOwner) { return Button::None; }
	return m_barOwner->buttonAtLocal(m_barOwner->mapFromGlobal(globalPos.toPoint()));
}

bool VirtualMouseOverlay::isOn(Button button) const
{
	return (m_toggles & (1u << static_cast<int>(button))) != 0;
}

void VirtualMouseOverlay::setOn(Button button, bool on)
{
	if (on) { m_toggles |= 1u << static_cast<int>(button); }
	else { m_toggles &= ~(1u << static_cast<int>(button)); }
	for (auto layer : std::as_const(m_layers)) { layer->updateBar(); }
}

void VirtualMouseOverlay::toggle(Button button)
{
	if (button == Button::None) { return; }
	const bool on = !isOn(button);
	setOn(button, on);

	// right and middle click are one-shot and exclusive
	if (on && button == Button::RightClick) { setOn(Button::MiddleClick, false); }
	if (on && button == Button::MiddleClick) { setOn(Button::RightClick, false); }
}

Qt::KeyboardModifiers VirtualMouseOverlay::stickyModifiers() const
{
	Qt::KeyboardModifiers mods;
	if (isOn(Button::Ctrl)) { mods |= Qt::ControlModifier; }
	if (isOn(Button::Shift)) { mods |= Qt::ShiftModifier; }
	if (isOn(Button::Alt)) { mods |= Qt::AltModifier; }
	return mods;
}

bool VirtualMouseOverlay::eventFilter(QObject* watched, QEvent* event)
{
	if (!watched->isWidgetType()) { return false; }

	switch (event->type())
	{
	case QEvent::Show:
	{
		const auto widget = static_cast<QWidget*>(watched);
		if (widget->isWindow()) { attach(widget); }
		break;
	}
	case QEvent::Resize:
	{
		const auto widget = static_cast<QWidget*>(watched);
		if (const auto layer = m_layers.value(widget)) { layer->setGeometry(widget->rect()); }
		break;
	}
	case QEvent::ChildAdded:
	{
		const auto widget = static_cast<QWidget*>(watched);
		if (const auto layer = m_layers.value(widget))
		{
			// keep the overlay above widgets that are added later
			QTimer::singleShot(0, layer, [layer] { layer->raise(); });
		}
		break;
	}
	default:
		break;
	}
	return false;
}

void VirtualMouseOverlay::attach(QWidget* window)
{
	if (!m_active || m_layers.contains(window) || dynamic_cast<CursorLayer*>(window)) { return; }
	if ((window->windowFlags() & Qt::WindowType_Mask) == Qt::ToolTip) { return; }

	const bool wantsBar = !m_barOwner && qobject_cast<QMainWindow*>(window);
	auto layer = new CursorLayer(window, this, wantsBar);
	m_layers.insert(window, layer);
	if (wantsBar) { m_barOwner = layer; }

	connect(window, &QObject::destroyed, this, [this, window, layer] {
		m_layers.remove(window);
		if (m_barOwner == layer) { m_barOwner = nullptr; }
	});
}

void VirtualMouseOverlay::detachAll()
{
	const auto layers = m_layers;
	m_layers.clear();
	for (auto layer : layers) { delete layer; }
	m_barOwner = nullptr;
}

void VirtualMouseOverlay::updateAll()
{
	for (auto layer : std::as_const(m_layers)) { layer->update(); }
}

} // namespace lmms::gui::mobile

#endif // LMMS_BUILD_ANDROID
