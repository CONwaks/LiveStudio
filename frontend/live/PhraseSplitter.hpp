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

#include <cstddef>
#include <vector>

namespace Live {

/* Cuts 16 kHz mono audio into phrases for speech recognition. The threshold
 * follows the room: quiet microphones and constant background noise both work.
 * Not thread safe. */
class PhraseSplitter {
public:
	static constexpr size_t kRate = 16000;
	/* Phrases that wait are handed out together up to this length. */
	static constexpr size_t kLongestTogether = kRate * 12;

	void Reset() { *this = PhraseSplitter(); }
	void Push(const float *values, size_t count);
	/* True when a phrase is ready, or several that had to wait; each is levelled to a normal loudness. */
	bool Take(std::vector<float> &phrase);
	/* Whether speech is being heard at the moment. */
	bool Speaking() const { return inSpeech; }
	/* Seconds of audio waiting to be recognised. */
	double Backlog() const;

private:
	static constexpr size_t kFrame = kRate / 50; /* 20 ms */

	std::vector<float> current;
	std::vector<float> frame;
	std::vector<float> levels; /* one per frame in `current` */
	std::vector<std::vector<float>> ready;
	float floor = 0.0f;
	size_t frames = 0;
	size_t speechFrames = 0;
	size_t quietFrames = 0;
	bool inSpeech = false;

	void AddFrame();
	void Finish(size_t samples);
};

} // namespace Live
