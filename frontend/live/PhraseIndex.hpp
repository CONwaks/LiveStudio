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

#include <QHash>
#include <QString>
#include <QStringList>

#include <vector>

namespace Live {

/* Words reduced to comparable forms: lower case, no accents or tone marks,
 * common English endings folded. */
QStringList SearchWords(const QString &text);

/* Removes sound descriptions ("[Music]"), stuck repetitions and the stock
 * phrases that recognition invents for noise. Empty if nothing is left. */
QString TidyTranscript(const QString &text);

/* Finds which of many short texts best matches heard or typed words. */
class PhraseIndex {
public:
	struct Match {
		int id = -1;
		float score = 0.0f; /* 0-1 */
		int shared = 0;     /* different words in common */
	};

	void Clear();
	/* Ids are given in order, starting at 0. */
	int Add(const QString &text);
	/* Call after the last Add(). */
	void Build();
	int Count() const { return int(texts.size()); }
	std::vector<Match> Search(const QString &text, int limit) const;

private:
	std::vector<QStringList> texts;
	QHash<QString, std::vector<int>> words;
	std::vector<float> weights;

	float WordWeight(const QString &word) const;
};

} // namespace Live
