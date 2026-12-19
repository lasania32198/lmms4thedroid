/*
 * AndroidSettings.cpp - settings of the Android port (input modes, UI scale)
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#include "MobileSettings.h"

#ifdef LMMS_BUILD_ANDROID

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QGroupBox>
#include <QLabel>
#include <QSlider>
#include <QVBoxLayout>
#include <algorithm>

#include "ConfigManager.h"
#include "MobileInputManager.h"

namespace lmms::gui::mobile
{

namespace
{
constexpr auto Section = "android";

QString get(const char* key, const QString& def = QString())
{
	return ConfigManager::inst()->value(Section, key, def);
}

void put(const char* key, const QString& value)
{
	ConfigManager::inst()->setValue(Section, key, value);
}
} // namespace

namespace Settings
{

InputMode inputMode()
{
	const int v = get("inputmode", "0").toInt();
	return v == 1 ? InputMode::VirtualMouse : v == 2 ? InputMode::KeyboardMouse : InputMode::Touch;
}
void setInputMode(InputMode mode) { put("inputmode", QString::number(static_cast<int>(mode))); }

bool ignoreTouchInKeyboardMouse() { return get("ignoretouchkbm", "0").toInt() != 0; }
void setIgnoreTouchInKeyboardMouse(bool ignore) { put("ignoretouchkbm", QString::number(ignore ? 1 : 0)); }

bool longPressRightClick() { return get("longpressrightclick", "1").toInt() != 0; }
void setLongPressRightClick(bool enabled) { put("longpressrightclick", QString::number(enabled ? 1 : 0)); }

double pointerSpeed() { return std::clamp(get("pointerspeed", "1.2").toDouble(), 0.5, 3.0); }
void setPointerSpeed(double speed) { put("pointerspeed", QString::number(std::clamp(speed, 0.5, 3.0))); }

bool showVirtualButtons() { return get("showvirtualbuttons", "1").toInt() != 0; }
void setShowVirtualButtons(bool show) { put("showvirtualbuttons", QString::number(show ? 1 : 0)); }
bool fullRepaint() { return get("fullrepaint", "1").toInt() != 0; }
void setFullRepaint(bool enabled) { put("fullrepaint", QString::number(enabled ? 1 : 0)); }

int uiScalePercent() { return get("uiscale", "0").toInt(); }

void setUiScalePercent(int percent)
{
	put("uiscale", QString::number(percent));

	// LmmsActivity reads this file before Qt (and therefore the config) is available
	const QString dir = qEnvironmentVariable("LMMS_ANDROID_FILES_DIR");
	if (dir.isEmpty()) { return; }
	QFile file(QDir(dir).filePath("ui_scale.txt"));
	if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
	{
		file.write(QByteArray::number(percent));
	}
}

} // namespace Settings


AndroidSettingsWidget::AndroidSettingsWidget(QWidget* parent)
	: QWidget(parent)
{
	auto layout = new QVBoxLayout(this);

	// --- input -------------------------------------------------------------
	auto inputBox = new QGroupBox(tr("Input"), this);
	auto inputLayout = new QVBoxLayout(inputBox);

	inputLayout->addWidget(new QLabel(tr("Input mode"), inputBox));
	m_modeBox = new QComboBox(inputBox);
	m_modeBox->addItem(tr("Touch"));
	m_modeBox->addItem(tr("Virtual mouse"));
	m_modeBox->addItem(tr("Keyboard and mouse only"));
	m_modeBox->setCurrentIndex(static_cast<int>(Settings::inputMode()));
	inputLayout->addWidget(m_modeBox);

	m_modeHelp = new QLabel(inputBox);
	m_modeHelp->setWordWrap(true);
	inputLayout->addWidget(m_modeHelp);

	m_longPress = new QCheckBox(tr("Long-press acts as right click (Touch mode)"), inputBox);
	m_longPress->setChecked(Settings::longPressRightClick());
	inputLayout->addWidget(m_longPress);

	m_speedLabel = new QLabel(inputBox);
	m_speedSlider = new QSlider(Qt::Horizontal, inputBox);
	m_speedSlider->setRange(5, 30);
	m_speedSlider->setValue(static_cast<int>(Settings::pointerSpeed() * 10 + 0.5));
	inputLayout->addWidget(m_speedLabel);
	inputLayout->addWidget(m_speedSlider);

	m_showButtons = new QCheckBox(tr("Show the virtual mouse button bar (drag lock, right/middle click, Ctrl/Shift/Alt)"), inputBox);
	m_showButtons->setChecked(Settings::showVirtualButtons());
	inputLayout->addWidget(m_showButtons);

	m_ignoreTouch = new QCheckBox(tr("Ignore the touchscreen in Keyboard and mouse mode"), inputBox);
	m_ignoreTouch->setChecked(Settings::ignoreTouchInKeyboardMouse());
	inputLayout->addWidget(m_ignoreTouch);

	auto escape = new QLabel(tr("Safety net: tapping the screen with four fingers at once always switches back to Touch mode."), inputBox);
	escape->setWordWrap(true);
	inputLayout->addWidget(escape);

	layout->addWidget(inputBox);

	// --- display -----------------------------------------------------------
	auto displayBox = new QGroupBox(tr("Display"), this);
	auto displayLayout = new QVBoxLayout(displayBox);

	m_fullRepaint = new QCheckBox(tr("Redraw whole windows every frame (fixes trails and garbled graphics; uses more CPU)"), displayBox);
	m_fullRepaint->setChecked(Settings::fullRepaint());
	displayLayout->addWidget(m_fullRepaint);

	displayLayout->addWidget(new QLabel(tr("Interface size"), displayBox));
	m_scaleModeBox = new QComboBox(displayBox);
	m_scaleModeBox->addItem(tr("Automatic (fit this screen)"));
	m_scaleModeBox->addItem(tr("Custom"));
	displayLayout->addWidget(m_scaleModeBox);

	m_scaleLabel = new QLabel(displayBox);
	m_scaleSlider = new QSlider(Qt::Horizontal, displayBox);
	m_scaleSlider->setRange(30, 250);
	const int scale = Settings::uiScalePercent();
	m_scaleModeBox->setCurrentIndex(scale > 0 ? 1 : 0);
	m_scaleSlider->setValue(scale > 0 ? scale : 100);
	displayLayout->addWidget(m_scaleLabel);
	displayLayout->addWidget(m_scaleSlider);
	displayLayout->addWidget(new QLabel(tr("The interface size is applied the next time LMMS starts."), displayBox));

	layout->addWidget(displayBox);
	layout->addStretch();

	connect(m_modeBox, &QComboBox::currentIndexChanged, this, [this] { updateEnabledStates(); });
	connect(m_scaleModeBox, &QComboBox::currentIndexChanged, this, [this] { updateEnabledStates(); });
	connect(m_speedSlider, &QSlider::valueChanged, this, [this] { updateEnabledStates(); });
	connect(m_scaleSlider, &QSlider::valueChanged, this, [this] { updateEnabledStates(); });
	updateEnabledStates();
}

void AndroidSettingsWidget::updateEnabledStates()
{
	const auto mode = static_cast<InputMode>(m_modeBox->currentIndex());
	switch (mode)
	{
	case InputMode::Touch:
		m_modeHelp->setText(tr("Tap to click, hold to right click, drag to drag. Two fingers scroll, pinching zooms."));
		break;
	case InputMode::VirtualMouse:
		m_modeHelp->setText(tr("A cursor is shown on screen. Slide one finger anywhere to move it, tap to click, "
			"double-tap and hold to drag, tap with two fingers to right click and with three for middle click. "
			"Two fingers scroll, pinching zooms."));
		break;
	case InputMode::KeyboardMouse:
		m_modeHelp->setText(tr("Use a connected keyboard and mouse. Shortcuts and the mouse wheel work as on the desktop."));
		break;
	}
	m_longPress->setEnabled(mode == InputMode::Touch || (mode == InputMode::KeyboardMouse && !m_ignoreTouch->isChecked()));
	m_speedSlider->setEnabled(mode == InputMode::VirtualMouse);
	m_speedLabel->setEnabled(mode == InputMode::VirtualMouse);
	m_showButtons->setEnabled(mode == InputMode::VirtualMouse);
	m_ignoreTouch->setEnabled(mode == InputMode::KeyboardMouse);

	m_speedLabel->setText(tr("Cursor speed: %1x").arg(m_speedSlider->value() / 10.0, 0, 'f', 1));

	const bool custom = m_scaleModeBox->currentIndex() == 1;
	m_scaleSlider->setEnabled(custom);
	m_scaleLabel->setEnabled(custom);
	m_scaleLabel->setText(custom ? tr("Size: %1 %").arg(m_scaleSlider->value()) : tr("Size: automatic"));
}

bool AndroidSettingsWidget::apply()
{
	const int oldScale = Settings::uiScalePercent();

	Settings::setLongPressRightClick(m_longPress->isChecked());
	Settings::setPointerSpeed(m_speedSlider->value() / 10.0);
	Settings::setShowVirtualButtons(m_showButtons->isChecked());
	Settings::setFullRepaint(m_fullRepaint->isChecked());
	Settings::setIgnoreTouchInKeyboardMouse(m_ignoreTouch->isChecked());

	const int newScale = m_scaleModeBox->currentIndex() == 1 ? m_scaleSlider->value() : 0;
	Settings::setUiScalePercent(newScale);

	const auto mode = static_cast<InputMode>(m_modeBox->currentIndex());
	Settings::setInputMode(mode);
	if (auto manager = InputManager::instance())
	{
		manager->reloadSettings();
		manager->setMode(mode);
	}

	return newScale != oldScale;
}

} // namespace lmms::gui::mobile

#endif // LMMS_BUILD_ANDROID
