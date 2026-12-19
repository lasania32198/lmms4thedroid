/*
 * MobileSettings.h - settings of the Android port (input modes, UI scale)
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef LMMS_GUI_MOBILE_SETTINGS_H
#define LMMS_GUI_MOBILE_SETTINGS_H

#include "lmmsconfig.h"

#ifdef LMMS_BUILD_ANDROID

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QSlider;

namespace lmms::gui::mobile
{

enum class InputMode
{
	Touch = 0,         //!< Direct touch: tap = click, long-press = right click, two fingers = scroll/zoom
	VirtualMouse = 1,  //!< Touchpad style: the screen shows a cursor that is steered with a finger
	KeyboardMouse = 2  //!< Physical keyboard and mouse
};

//! Persistent settings. Stored in the normal LMMS config file, section "android".
namespace Settings
{
	InputMode inputMode();
	void setInputMode(InputMode mode);

	bool ignoreTouchInKeyboardMouse();
	void setIgnoreTouchInKeyboardMouse(bool ignore);

	bool longPressRightClick();
	void setLongPressRightClick(bool enabled);

	//! Cursor speed of the virtual mouse, 0.5 - 3.0
	double pointerSpeed();
	void setPointerSpeed(double speed);

	bool showVirtualButtons();
	void setShowVirtualButtons(bool show);

	//! Repaint whole windows on every update. Works around drivers that do not
	//! preserve the previous frame, which otherwise leaves trails and garbage.
	bool fullRepaint();
	void setFullRepaint(bool enabled);

	//! 0 means "fit this screen automatically", otherwise a percentage (25 - 400).
	//! Read by LmmsActivity at start-up, so changes need a restart.
	int uiScalePercent();
	void setUiScalePercent(int percent);
}

//! The "Android" tab of the settings dialog
class AndroidSettingsWidget : public QWidget
{
	Q_OBJECT
public:
	explicit AndroidSettingsWidget(QWidget* parent = nullptr);

	//! Writes the values to the config and applies the input mode immediately.
	//! @return true if a restart is needed for the changes to take effect
	bool apply();

private:
	void updateEnabledStates();

	QComboBox* m_modeBox;
	QLabel* m_modeHelp;
	QCheckBox* m_ignoreTouch;
	QCheckBox* m_longPress;
	QCheckBox* m_showButtons;
	QCheckBox* m_fullRepaint;
	QSlider* m_speedSlider;
	QLabel* m_speedLabel;
	QComboBox* m_scaleModeBox;
	QSlider* m_scaleSlider;
	QLabel* m_scaleLabel;
};

} // namespace lmms::gui::mobile

#endif // LMMS_BUILD_ANDROID

#endif // LMMS_GUI_MOBILE_SETTINGS_H
