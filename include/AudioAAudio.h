/*
 * AudioAAudio.h - audio output through Android's AAudio API
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#ifndef LMMS_AUDIO_AAUDIO_H
#define LMMS_AUDIO_AAUDIO_H

#include "lmmsconfig.h"

#ifdef LMMS_HAVE_AAUDIO

#include <aaudio/AAudio.h>

#include <atomic>
#include <mutex>

#include "AudioDevice.h"
#include "AudioDeviceSetupWidget.h"

class QComboBox;

namespace lmms
{

class AudioAAudio : public AudioDevice
{
public:
	AudioAAudio(bool& successful, AudioEngine* audioEngine);
	~AudioAAudio() override;

	inline static QString name()
	{
		return QT_TRANSLATE_NOOP("AudioDeviceSetupWidget", "AAudio (Android)");
	}

	class setupWidget : public gui::AudioDeviceSetupWidget
	{
	public:
		setupWidget(QWidget* parent);
		~setupWidget() override = default;

		void saveSettings() override;

	private:
		QComboBox* m_performanceMode = nullptr;
	};

private:
	void startProcessingImpl() override;
	void stopProcessingImpl() override;

	bool openStream();
	void closeStream();
	void restartStream();

	static aaudio_data_callback_result_t dataCallback(AAudioStream* stream, void* userData, void* audioData, int32_t numFrames);
	static void errorCallback(AAudioStream* stream, void* userData, aaudio_result_t error);

	std::mutex m_streamMutex;
	AAudioStream* m_stream = nullptr;
	std::atomic<bool> m_restarting{false};
};

} // namespace lmms

#endif // LMMS_HAVE_AAUDIO

#endif // LMMS_AUDIO_AAUDIO_H
