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

#include "PhraseSplitter.hpp"

#include <algorithm>
#include <cmath>

namespace Live {

/* All in 20 ms frames. */
static constexpr size_t kLead = 15;        /* kept before speech starts */
static constexpr size_t kPause = 25;       /* 0.5 s of quiet ends a phrase */
static constexpr size_t kShortest = 12;    /* less speech than this is a click */
static constexpr size_t kPreferred = 200;  /* after 4 s a short breath is enough */
static constexpr size_t kBreath = 11;
static constexpr size_t kLongest = 450;    /* 9 s */
static constexpr size_t kCutSearch = 125;  /* look for a quiet spot in the last 2.5 s */
static constexpr size_t kMaxWaiting = 12;
/* Digital silence and hiss of a muted input stay below this. */
static constexpr float kFaintest = 0.0004f;
static constexpr float kTargetLevel = 0.08f;
static constexpr float kMaxGain = 60.0f;

void PhraseSplitter::Push(const float *values, size_t count)
{
	for (size_t i = 0; i < count; i++) {
		frame.push_back(values[i]);
		if (frame.size() == kFrame) {
			AddFrame();
			frame.clear();
		}
	}
}

void PhraseSplitter::AddFrame()
{
	/* Measured without rumble and any constant offset. */
	double sum = 0.0;
	float mean = 0.0f;
	for (float value : frame) {
		mean += value;
	}
	mean /= float(frame.size());
	for (float value : frame) {
		sum += double(value - mean) * (value - mean);
	}
	const float level = float(std::sqrt(sum / double(frame.size())));

	/* The room level falls quickly and rises slowly, so speech does not
	 * raise it but a fan being switched on does, within some seconds. */
	if (frames++ == 0) {
		floor = std::min(level, 0.01f);
	} else if (level < floor) {
		floor += (level - floor) * 0.25f;
	} else {
		floor += (level - floor) * (inSpeech ? 0.0008f : 0.01f);
	}
	const float start = std::max(kFaintest, floor * 2.6f);
	const float keep = std::max(kFaintest * 0.8f, floor * 1.8f);
	const bool speech = level > (inSpeech ? keep : start);

	current.insert(current.end(), frame.begin(), frame.end());
	levels.push_back(level);

	if (speech) {
		speechFrames++;
		quietFrames = 0;
		inSpeech = true;
	} else {
		quietFrames++;
	}

	if (!inSpeech) {
		if (levels.size() > kLead) {
			const size_t extra = levels.size() - kLead;
			levels.erase(levels.begin(), levels.begin() + extra);
			current.erase(current.begin(), current.begin() + extra * kFrame);
		}
		return;
	}

	const size_t pause = levels.size() >= kPreferred ? kBreath : kPause;
	if (quietFrames >= pause) {
		inSpeech = false;
		if (speechFrames < kShortest) {
			speechFrames = 0;
			return;
		}
		Finish(current.size());
	} else if (levels.size() >= kLongest) {
		/* No pause: cut between words instead of through one. */
		size_t best = levels.size() - 1;
		float quietest = INFINITY;
		for (size_t i = levels.size() - kCutSearch; i + 2 < levels.size(); i++) {
			const float around = levels[i - 1] + levels[i] + levels[i + 1];
			if (around < quietest) {
				quietest = around;
				best = i;
			}
		}
		Finish(best * kFrame);
	}
}

void PhraseSplitter::Finish(size_t samples)
{
	std::vector<float> phrase(current.begin(), current.begin() + samples);
	current.erase(current.begin(), current.begin() + samples);
	levels.erase(levels.begin(), levels.begin() + samples / kFrame);
	speechFrames = inSpeech ? levels.size() : 0;
	quietFrames = 0;

	/* Level from the louder half, so pauses do not count. */
	std::vector<float> loud;
	double mean = 0.0;
	for (float value : phrase) {
		mean += value;
	}
	mean /= double(std::max<size_t>(phrase.size(), 1));
	for (size_t i = 0; i + kFrame <= phrase.size(); i += kFrame) {
		double sum = 0.0;
		for (size_t k = i; k < i + kFrame; k++) {
			sum += (phrase[k] - mean) * (phrase[k] - mean);
		}
		loud.push_back(float(std::sqrt(sum / kFrame)));
	}
	if (loud.empty()) {
		return;
	}
	std::nth_element(loud.begin(), loud.begin() + loud.size() * 3 / 4, loud.end());
	const float level = std::max(loud[loud.size() * 3 / 4], 1e-6f);
	const float gain = std::clamp(kTargetLevel / level, 0.2f, kMaxGain);
	for (float &value : phrase) {
		/* Rounds off peaks instead of clipping them. */
		value = std::tanh(float(value - mean) * gain);
	}

	ready.push_back(std::move(phrase));
	/* Recognition fell behind: drop the oldest, stay live. */
	if (ready.size() > kMaxWaiting) {
		ready.erase(ready.begin());
	}
}

bool PhraseSplitter::Take(std::vector<float> &phrase)
{
	if (ready.empty()) {
		return false;
	}
	phrase = std::move(ready.front());
	ready.erase(ready.begin());
	/* Hearing several short ones at once takes hardly longer than one, so
	 * recognition catches up without losing a word. */
	while (!ready.empty() && phrase.size() + ready.front().size() <= kLongestTogether) {
		phrase.insert(phrase.end(), ready.front().begin(), ready.front().end());
		ready.erase(ready.begin());
	}
	return true;
}

double PhraseSplitter::Backlog() const
{
	size_t samples = 0;
	for (const auto &phrase : ready) {
		samples += phrase.size();
	}
	return double(samples) / double(kRate);
}

} // namespace Live
