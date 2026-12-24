/******************************************************************************
    LiveStudio
    Copyright (C) 2026 ConsoftRix Ltd

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 2 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
******************************************************************************/

#pragma once

#include "PhraseSplitter.hpp"

#include <obs.hpp>
#include <media-io/audio-resampler.h>

#include <QObject>
#include <QString>

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Live {

struct SpeechLanguage {
	const char *id;    /* kept in the settings */
	const char *label; /* translated where it is shown */
	const char *model; /* file in data/models */
	const char *code;  /* language given to the model, "auto" to detect */
};

/* Transcribes one audio source on this computer with whisper.cpp. */
class SpeechListener : public QObject {
	Q_OBJECT

public:
	explicit SpeechListener(QObject *parent = nullptr);
	~SpeechListener() override;

	/* Only languages whose model is installed. */
	static std::vector<SpeechLanguage> Languages();
	static QString Label(const QString &id);

	bool Start(obs_source_t *source, const QString &language, QString *error);
	void Stop();
	bool Running() const { return worker.joinable(); }
	bool Speaking() const { return speaking; }
	/* The source is muted in the mixer, so nothing is recognised. */
	bool Muted() const { return muted; }
	/* Peak since the last call, 0-1. */
	float TakeLevel() { return level.exchange(0.0f); }

signals:
	/* The model is loaded and audio is being recognised. */
	void Ready();
	/* `revises`: replaces the text before, which it corrects and continues. */
	void Heard(QString text, bool revises);
	void Failed(QString error);

private:
	OBSWeakSource source;
	audio_resampler_t *resampler = nullptr;
	std::thread worker;
	std::mutex mutex;
	std::condition_variable wake;
	PhraseSplitter splitter;
	std::atomic<bool> stopping{false};
	std::atomic<bool> speaking{false};
	std::atomic<bool> muted{false};
	std::atomic<float> level{0.0f};

	static void OnAudio(void *data, obs_source_t *source, const audio_data *audio, bool muted);
	void Work(std::string model, std::string language, std::string english);
};

} // namespace Live
