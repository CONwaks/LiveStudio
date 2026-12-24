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

#include "SpeechRecognizer.hpp"
#include "PhraseIndex.hpp"
#include "PhraseSplitter.hpp"

#include <whisper.h>

#include <algorithm>

namespace Live {

static constexpr size_t kRate = PhraseSplitter::kRate;
/* The encoder needs some room around short phrases. With less than this it
 * can get stuck repeating one word. */
static constexpr int kShortestContext = 512;
/* Phrases are joined to lines of up to this much sound. */
static constexpr size_t kLongestLine = PhraseSplitter::kLongestTogether;

static int WordCount(const QString &text)
{
	return int(SearchWords(text).size());
}

/* Nobody speaks faster. Above this the model is stuck repeating itself. */
static int MostWords(size_t samples)
{
	return 8 + int(samples * 7 / kRate);
}

SpeechRecognizer::~SpeechRecognizer()
{
	whisper_free(context);
	whisper_free(english);
}

bool SpeechRecognizer::Load(const std::string &model, const std::string &language_, int threads_,
			    const std::atomic<bool> *cancel_)
{
	whisper_log_set([](ggml_log_level, const char *, void *) {}, nullptr);
	whisper_free(context);
	language = language_;
	threads = threads_;
	cancel = cancel_;
	last = -1;
	heard.clear();
	line.clear();
	whisper_context_params params = whisper_context_default_params();
	params.use_gpu = false;
	context = whisper_init_from_file_with_params(model.c_str(), params);
	return context != nullptr;
}

bool SpeechRecognizer::LoadEnglish(const std::string &model)
{
	whisper_context_params params = whisper_context_default_params();
	params.use_gpu = false;
	whisper_free(english);
	english = whisper_init_from_file_with_params(model.c_str(), params);
	return english != nullptr;
}

SpeechRecognizer::Line SpeechRecognizer::Recognize(const std::vector<float> &phrase, bool hurry)
{
	if (!line.isEmpty() && heard.size() + phrase.size() <= kLongestLine) {
		heard.insert(heard.end(), phrase.begin(), phrase.end());
		if (!hurry) {
			const QString again = Read(heard, lineEnglish);
			/* Now and then a sentence is skipped in longer sound. Only
			 * believe a reading that has the words from before and some
			 * for what was said since. */
			const int expected = WordCount(line) + std::max(1, int(phrase.size() / kRate));
			const int words = WordCount(again);
			if (words >= expected && words <= MostWords(heard.size())) {
				line = again;
				return {line, true};
			}
		}
		const QString added = Read(phrase, lineEnglish);
		if (added.isEmpty() || WordCount(added) > MostWords(phrase.size())) {
			return {};
		}
		line += ' ' + added;
		return {line, true};
	}
	line = Begin(phrase);
	if (WordCount(line) > MostWords(phrase.size())) {
		line.clear();
	}
	heard = phrase;
	return {line, false};
}

/* Decides which model hears the line. */
QString SpeechRecognizer::Begin(const std::vector<float> &audio)
{
	lineEnglish = false;
	float sure = 0.0f;
	const QString text = Read(audio, false, &sure);
	/* Other languages can pass for English, but not with the model that
	 * knows nothing else: that one is then far from sure. */
	if (!english || whisper_lang_str(last) != std::string("en")) {
		return text;
	}
	float surer = 0.0f;
	const QString inEnglish = Read(audio, true, &surer);
	if (inEnglish.isEmpty() || surer < 0.6f || surer < sure - 0.1f) {
		return text;
	}
	lineEnglish = true;
	return inEnglish;
}

QString SpeechRecognizer::Read(const std::vector<float> &audio, bool inEnglish, float *sure)
{
	whisper_context *model = inEnglish ? english : context;
	const std::string spoken = inEnglish ? "en" : language;
	if (cancel && *cancel) {
		return {};
	}
	/* Weighing several readings costs about a tenth more time, and gets
	 * names and numbers right far more often. */
	whisper_full_params params =
		whisper_full_default_params(threads > 2 ? WHISPER_SAMPLING_BEAM_SEARCH : WHISPER_SAMPLING_GREEDY);
	params.beam_search.beam_size = 3;
	params.n_threads = threads;
	/* Finding out the language takes as long as the words do, and is a
	 * guess for a word or two: those keep the language before them. */
	const bool detect = spoken == "auto" && (last < 0 || audio.size() > kRate * 5 / 2);
	params.language = spoken != "auto" ? spoken.c_str() : detect ? "auto" : whisper_lang_str(last);
	params.no_context = true;
	/* Not used, but looking for them keeps it from skipping sentences. */
	params.no_timestamps = false;
	params.print_progress = false;
	params.print_realtime = false;
	params.print_timestamps = false;
	params.suppress_blank = true;
	params.suppress_nst = true;
	params.temperature_inc = 0.0f;
	/* Only encode as much audio as there is, instead of 30 seconds. */
	params.audio_ctx = std::clamp(int(audio.size() * 1500 / (30 * kRate)) + 128, kShortestContext, 1500);
	params.max_tokens = 24 + int(audio.size() / kRate) * 9;
	if (spoken == "en") {
		params.initial_prompt = "A sermon with Bible references such as John chapter 3 verse 16.";
	}
	params.abort_callback = [](void *data) {
		const auto *cancel = static_cast<const std::atomic<bool> *>(data);
		return cancel && cancel->load();
	};
	params.abort_callback_user_data = const_cast<std::atomic<bool> *>(cancel);

	if (whisper_full(model, params, audio.data(), int(audio.size())) != 0) {
		return {};
	}
	if (!inEnglish) {
		last = whisper_full_lang_id(model);
	}
	QString text;
	double certainty = 0;
	int tokens = 0;
	for (int i = 0; i < whisper_full_n_segments(model); i++) {
		if (whisper_full_get_segment_no_speech_prob(model, i) >= 0.6f) {
			continue;
		}
		text += QString::fromUtf8(whisper_full_get_segment_text(model, i));
		for (int k = 0; k < whisper_full_n_tokens(model, i); k++) {
			if (whisper_full_get_token_id(model, i, k) < whisper_token_eot(model)) {
				certainty += whisper_full_get_token_p(model, i, k);
				tokens++;
			}
		}
	}
	if (sure) {
		*sure = tokens ? float(certainty / tokens) : 0.0f;
	}
	return TidyTranscript(text);
}

} // namespace Live
