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

#include "SpeechListener.hpp"
#include "SpeechRecognizer.hpp"

#include <utility/platform.hpp>
#include <util/platform.h>
#include <util/threading.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <sys/resource.h>
#endif

#include "moc_SpeechListener.cpp"

namespace Live {

static constexpr size_t kRate = PhraseSplitter::kRate;
/* Above this share of the time, sentences are no longer heard twice. */
static constexpr double kBusy = 0.85;

static const SpeechLanguage kLanguages[] = {
	{"en", QT_TRANSLATE_NOOP("Live::SpeechListener", "English"), "ggml-small.en-q5_1.bin", "en"},
	{"en-fast", QT_TRANSLATE_NOOP("Live::SpeechListener", "English, faster"), "ggml-base.en-q5_1.bin", "en"},
	{"yo", QT_TRANSLATE_NOOP("Live::SpeechListener", "Yoruba"), "ggml-nigeria-small-q5_1.bin", "yo"},
	{"ig", QT_TRANSLATE_NOOP("Live::SpeechListener", "Igbo"), "ggml-nigeria-small-q5_1.bin", "auto"},
	{"ha", QT_TRANSLATE_NOOP("Live::SpeechListener", "Hausa"), "ggml-nigeria-small-q5_1.bin", "ha"},
	{"mixed", QT_TRANSLATE_NOOP("Live::SpeechListener", "Mixed: English, Yoruba, Igbo, Hausa"),
	 "ggml-nigeria-small-q5_1.bin", "auto"},
};

std::vector<SpeechLanguage> SpeechListener::Languages()
{
	std::vector<SpeechLanguage> result;
	for (const SpeechLanguage &language : kLanguages) {
		std::string path;
		if (GetDataFilePath((std::string("models/") + language.model).c_str(), path)) {
			result.push_back(language);
		}
	}
	return result;
}

QString SpeechListener::Label(const QString &id)
{
	for (const SpeechLanguage &language : kLanguages) {
		if (id == QLatin1String(language.id)) {
			return tr(language.label);
		}
	}
	return id;
}

SpeechListener::SpeechListener(QObject *parent) : QObject(parent) {}

SpeechListener::~SpeechListener()
{
	Stop();
}

bool SpeechListener::Start(obs_source_t *source_, const QString &wanted, QString *error)
{
#ifdef _WIN32
	// The speech engine is built with AVX2 instructions and would crash without them.
	if (!IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE)) {
		*error = tr("Live listening needs a processor with AVX2.");
		return false;
	}
#elif defined(__x86_64__)
	if (!__builtin_cpu_supports("avx2") || !__builtin_cpu_supports("fma")) {
		*error = tr("Live listening needs a processor with AVX2.");
		return false;
	}
#endif
	Stop();

	const std::vector<SpeechLanguage> installed = Languages();
	if (installed.empty()) {
		*error = tr("The speech model file is missing.");
		return false;
	}
	SpeechLanguage language = installed.front();
	for (const SpeechLanguage &candidate : installed) {
		if (wanted == QLatin1String(candidate.id)) {
			language = candidate;
		}
	}
	std::string model;
	GetDataFilePath((std::string("models/") + language.model).c_str(), model);
	std::string english;
	if (strcmp(language.id, "mixed") == 0) {
		GetDataFilePath("models/ggml-small.en-q5_1.bin", english);
	}
	obs_audio_info info;
	if (!source_ || !obs_get_audio_info(&info)) {
		*error = tr("Choose a microphone or other audio source first.");
		return false;
	}
	resample_info from{info.samples_per_sec, AUDIO_FORMAT_FLOAT_PLANAR, info.speakers};
	resample_info to{uint32_t(kRate), AUDIO_FORMAT_FLOAT, SPEAKERS_MONO};
	resampler = audio_resampler_create(&to, &from);
	if (!resampler) {
		*error = tr("The audio format is not supported.");
		return false;
	}

	splitter.Reset();
	stopping = false;
	source = OBSGetWeakRef(source_);
	worker = std::thread(&SpeechListener::Work, this, model, std::string(language.code), english);
	obs_source_add_audio_capture_callback(source_, OnAudio, this);
	return true;
}

void SpeechListener::Stop()
{
	OBSSource current = OBSGetStrongRef(source);
	if (current) {
		/* Waits for a callback in progress. */
		obs_source_remove_audio_capture_callback(current, OnAudio, this);
	}
	source = nullptr;
	if (worker.joinable()) {
		{
			std::lock_guard<std::mutex> lock(mutex);
			stopping = true;
		}
		wake.notify_all();
		worker.join();
	}
	audio_resampler_destroy(resampler);
	resampler = nullptr;
	level = 0.0f;
	speaking = false;
	muted = false;
}

void SpeechListener::OnAudio(void *data, obs_source_t *, const audio_data *audio, bool muted)
{
	auto *self = static_cast<SpeechListener *>(data);
	uint8_t *output[MAX_AV_PLANES] = {};
	uint32_t frames = 0;
	uint64_t offset = 0;
	if (!audio_resampler_resample(self->resampler, output, &frames, &offset, audio->data, audio->frames) ||
	    !frames) {
		return;
	}
	const float *values = reinterpret_cast<const float *>(output[0]);
	float peak = 0.0f;
	for (uint32_t i = 0; i < frames; i++) {
		peak = std::max(peak, std::fabs(values[i]));
	}
	self->muted = muted;
	if (!muted) {
		std::lock_guard<std::mutex> lock(self->mutex);
		self->splitter.Push(values, frames);
		self->speaking = self->splitter.Speaking();
	}
	if (!muted && peak > self->level) {
		self->level = peak;
	}
	self->wake.notify_one();
}

void SpeechListener::Work(std::string model, std::string language, std::string english)
{
	os_set_thread_name("live: speech");
#ifdef _WIN32
	/* Never compete with rendering and encoding. */
	SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#elif defined(__linux__)
	/* On Linux this is for the calling thread only. */
	setpriority(PRIO_PROCESS, 0, 5);
#endif
	SpeechRecognizer recognizer;
	/* Leaves most of the computer to the picture and the stream. */
	const int threads = std::clamp(int(std::thread::hardware_concurrency()) / 4, 2, 4);
	if (!recognizer.Load(model, language, threads, &stopping)) {
		emit Failed(tr("The speech model could not be loaded."));
		return;
	}
	const bool both = !english.empty() && recognizer.LoadEnglish(english);
	blog(LOG_INFO, "[Live] Speech recognition started: %s%s, language %s, %d threads",
	     model.substr(model.find_last_of("/\\") + 1).c_str(), both ? " and English" : "", language.c_str(), threads);
	emit Ready();

	std::vector<float> phrase;
	/* How long hearing takes for each second of speech, lately. */
	double load = 0.0;
	while (!stopping) {
		bool waiting = false;
		{
			std::unique_lock<std::mutex> lock(mutex);
			wake.wait(lock, [&] { return stopping || splitter.Take(phrase); });
			if (stopping) {
				break;
			}
			waiting = splitter.Backlog() > 0.0;
		}
		const uint64_t started = os_gettime_ns();
		const SpeechRecognizer::Line line = recognizer.Recognize(phrase, waiting || load > kBusy);
		const double took = double(os_gettime_ns() - started) / 1e9;
		load += (took / (double(phrase.size()) / kRate) - load) * 0.3;
		if (!stopping && !line.text.isEmpty()) {
			emit Heard(line.text, line.revises);
		}
	}
}

} // namespace Live
