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

#include <QString>

#include <atomic>
#include <string>
#include <vector>

struct whisper_context;

namespace Live {

/* Turns phrases of 16 kHz mono audio into text with whisper.cpp. Used from one
 * thread; knows nothing about where the audio comes from. */
class SpeechRecognizer {
public:
	SpeechRecognizer() = default;
	~SpeechRecognizer();
	SpeechRecognizer(const SpeechRecognizer &) = delete;
	SpeechRecognizer &operator=(const SpeechRecognizer &) = delete;

	/* `language` is a whisper code, or "auto" to find it out. Recognition
	 * ends early when `cancel` becomes true. */
	bool Load(const std::string &model, const std::string &language, int threads,
		  const std::atomic<bool> *cancel = nullptr);
	/* For services in several languages: a second model that takes over
	 * the lines it is surer of. Without it everything still works. */
	bool LoadEnglish(const std::string &model);

	struct Line {
		QString text; /* empty when nothing was said */
		/* The line before this one, corrected and continued. */
		bool revises = false;
	};
	/* A short phrase is heard again together with the ones before it: with
	 * the sentence around them, words are recognised far better. `hurry`
	 * skips that when more speech is already waiting. */
	Line Recognize(const std::vector<float> &phrase, bool hurry = false);

private:
	whisper_context *context = nullptr;
	whisper_context *english = nullptr;
	bool lineEnglish = false;
	std::string language;
	int threads = 4;
	int last = -1;
	const std::atomic<bool> *cancel = nullptr;
	/* The sound and the words of the current line. */
	std::vector<float> heard;
	QString line;

	QString Read(const std::vector<float> &audio, bool inEnglish, float *sure = nullptr);
	QString Begin(const std::vector<float> &audio);
};

} // namespace Live
