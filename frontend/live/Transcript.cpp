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

#include "Transcript.hpp"

namespace Live {

/* A longer silence than this starts a new paragraph. The time of a line is
 * when it was first heard, so this includes saying the line. */
static constexpr qint64 kSilence = 25;
/* Paragraphs end with the first full sentence after so many letters. */
static constexpr qsizetype kParagraph = 600;

void Transcript::Add(const QString &text, bool revises, const QDateTime &time)
{
	if (revises && !lines.empty()) {
		lines.back().text = text;
	} else {
		lines.push_back({time, text});
	}
}

QString Transcript::Timed() const
{
	QString result;
	for (const Line &line : lines) {
		result += line.time.toString("[HH:mm:ss] ") + line.text + '\n';
	}
	return result;
}

QString Transcript::Plain() const
{
	QString result, paragraph;
	const QDateTime *before = nullptr;
	auto finish = [&] {
		if (!paragraph.isEmpty()) {
			result += (result.isEmpty() ? "" : "\n") + paragraph + '\n';
			paragraph.clear();
		}
	};
	for (const Line &line : lines) {
		const bool sentence = paragraph.endsWith('.') || paragraph.endsWith('!') || paragraph.endsWith('?');
		if ((before && before->secsTo(line.time) > kSilence) || (sentence && paragraph.size() >= kParagraph)) {
			finish();
		}
		if (!paragraph.isEmpty()) {
			paragraph += ' ';
		}
		paragraph += line.text;
		before = &line.time;
	}
	finish();
	return result;
}

} // namespace Live
