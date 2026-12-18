/*
 * AudioAAudio.cpp - audio output through Android's AAudio API
 *
 * This file is part of LMMS - https://lmms.io
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public
 * License as published by the Free Software Foundation; either
 * version 2 of the License, or (at your option) any later version.
 */

#include "AudioAAudio.h"

#ifdef LMMS_HAVE_AAUDIO

#include <QComboBox>
#include <QDebug>
#include <QFormLayout>
#include <QLabel>
#include <algorithm>
#include <cstring>
#include <thread>

#include "AudioEngine.h"
#include "ConfigManager.h"
#include "LmmsTypes.h"

namespace lmms
{

constexpr auto SectionAAudio = "audioaaudio";
constexpr auto PerformanceModeKey = "performancemode";

namespace
{
aaudio_performance_mode_t configuredPerformanceMode()
{
	switch (ConfigManager::inst()->value(SectionAAudio, PerformanceModeKey, "0").toInt())
	{
	case 1: return AAUDIO_PERFORMANCE_MODE_NONE;
	case 2: return AAUDIO_PERFORMANCE_MODE_POWER_SAVING;
	default: return AAUDIO_PERFORMANCE_MODE_LOW_LATENCY;
	}
}
} // namespace

AudioAAudio::AudioAAudio(bool& successful, AudioEngine* audioEngine)
	: AudioDevice(DEFAULT_CHANNELS, audioEngine)
{
	successful = openStream();
	m_supportsCapture = false;
}

AudioAAudio::~AudioAAudio()
{
	stopProcessing();
	closeStream();
}

bool AudioAAudio::openStream()
{
	std::lock_guard lock{m_streamMutex};

	AAudioStreamBuilder* builder = nullptr;
	if (AAudio_createStreamBuilder(&builder) != AAUDIO_OK || !builder)
	{
		qCritical("AAudio: cannot create stream builder");
		return false;
	}

	AAudioStreamBuilder_setDirection(builder, AAUDIO_DIRECTION_OUTPUT);
	AAudioStreamBuilder_setSharingMode(builder, AAUDIO_SHARING_MODE_SHARED);
	AAudioStreamBuilder_setFormat(builder, AAUDIO_FORMAT_PCM_FLOAT);
	AAudioStreamBuilder_setChannelCount(builder, channels());
	AAudioStreamBuilder_setSampleRate(builder, sampleRate());
	AAudioStreamBuilder_setPerformanceMode(builder, configuredPerformanceMode());
	AAudioStreamBuilder_setDataCallback(builder, &AudioAAudio::dataCallback, this);
	AAudioStreamBuilder_setErrorCallback(builder, &AudioAAudio::errorCallback, this);

	const auto result = AAudioStreamBuilder_openStream(builder, &m_stream);
	AAudioStreamBuilder_delete(builder);

	if (result != AAUDIO_OK || !m_stream)
	{
		qCritical("AAudio: cannot open stream: %s", AAudio_convertResultToText(result));
		m_stream = nullptr;
		return false;
	}

	const auto actualRate = AAudioStream_getSampleRate(m_stream);
	if (actualRate != static_cast<int32_t>(sampleRate()))
	{
		qWarning("AAudio: requested %u Hz but the device runs at %d Hz", sampleRate(), actualRate);
	}

	// Keep the buffer as small as the device and the user's buffer setting allow.
	const auto burst = AAudioStream_getFramesPerBurst(m_stream);
	const auto wanted = std::max<int32_t>(burst * 2, static_cast<int32_t>(audioEngine()->framesPerAudioBuffer()));
	AAudioStream_setBufferSizeInFrames(m_stream, wanted);
	return true;
}

void AudioAAudio::closeStream()
{
	std::lock_guard lock{m_streamMutex};
	if (m_stream)
	{
		AAudioStream_close(m_stream);
		m_stream = nullptr;
	}
}

void AudioAAudio::startProcessingImpl()
{
	std::lock_guard lock{m_streamMutex};
	if (m_stream) { AAudioStream_requestStart(m_stream); }
}

void AudioAAudio::stopProcessingImpl()
{
	std::lock_guard lock{m_streamMutex};
	if (m_stream) { AAudioStream_requestStop(m_stream); }
}

void AudioAAudio::restartStream()
{
	// Called when the device went away (e.g. headphones unplugged): reopen on the new route.
	if (m_restarting.exchange(true)) { return; }
	std::thread([this] {
		closeStream();
		if (openStream() && isRunning())
		{
			std::lock_guard lock{m_streamMutex};
			if (m_stream) { AAudioStream_requestStart(m_stream); }
		}
		m_restarting = false;
	}).detach();
}

aaudio_data_callback_result_t AudioAAudio::dataCallback(AAudioStream*, void* userData, void* audioData, int32_t numFrames)
{
	auto self = static_cast<AudioAAudio*>(userData);
	auto out = static_cast<float*>(audioData);

	if (!self->isRunning())
	{
		std::memset(out, 0, sizeof(float) * self->channels() * numFrames);
		return AAUDIO_CALLBACK_RESULT_CONTINUE;
	}

	self->audioEngine()->renderNextBuffer({out, self->channels(), static_cast<f_cnt_t>(numFrames)});
	return AAUDIO_CALLBACK_RESULT_CONTINUE;
}

void AudioAAudio::errorCallback(AAudioStream*, void* userData, aaudio_result_t error)
{
	if (error == AAUDIO_ERROR_DISCONNECTED)
	{
		static_cast<AudioAAudio*>(userData)->restartStream();
	}
}

AudioAAudio::setupWidget::setupWidget(QWidget* parent)
	: AudioDeviceSetupWidget(AudioAAudio::name(), parent)
{
	auto form = new QFormLayout(this);
	form->setRowWrapPolicy(QFormLayout::WrapLongRows);

	m_performanceMode = new QComboBox(this);
	m_performanceMode->addItem(tr("Low latency"));
	m_performanceMode->addItem(tr("Balanced"));
	m_performanceMode->addItem(tr("Power saving"));
	m_performanceMode->setCurrentIndex(
		std::clamp(ConfigManager::inst()->value(SectionAAudio, PerformanceModeKey, "0").toInt(), 0, 2));
	form->addRow(tr("Performance mode"), m_performanceMode);
}

void AudioAAudio::setupWidget::saveSettings()
{
	ConfigManager::inst()->setValue(SectionAAudio, PerformanceModeKey, QString::number(m_performanceMode->currentIndex()));
}

} // namespace lmms

#endif // LMMS_HAVE_AAUDIO
