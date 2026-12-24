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

#include <QDateTime>
#include <QString>

#include <vector>

namespace Live {

/* What was said, line by line. */
class Transcript {
public:
	struct Line {
		QDateTime time;
		QString text;
	};

	/* `revises`: a better reading of the last line. */
	void Add(const QString &text, bool revises, const QDateTime &time = QDateTime::currentDateTime());
	void Clear() { lines.clear(); }
	bool Empty() const { return lines.empty(); }
	const std::vector<Line> &Lines() const { return lines; }

	/* With the time in front of every line. */
	QString Timed() const;
	/* To read, print or publish: no times, in paragraphs. */
	QString Plain() const;

private:
	std::vector<Line> lines;
};

} // namespace Live
