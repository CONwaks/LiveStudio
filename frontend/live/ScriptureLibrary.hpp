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

#include "PhraseIndex.hpp"

#include <QHash>
#include <QString>
#include <QStringList>

#include <memory>
#include <vector>

/* Bible text, reference parsing and phrase search. Depends on Qt Core only. */
namespace Live {

struct Reference {
	int book = 0; /* 1-66 */
	int chapter = 0;
	int verse = 0; /* 0: whole chapter / not given */
	int lastVerse = 0;

	bool Valid() const { return book > 0 && chapter > 0; }
	bool operator==(const Reference &other) const
	{
		return book == other.book && chapter == other.chapter && verse == other.verse &&
		       lastVerse == other.lastVerse;
	}
	QString Text() const;
};

struct Detection {
	Reference reference;
	/* 0-1 */
	float confidence = 0.0f;
	bool direct = false;
};

QString BookName(int book);
int FindBook(const QString &name);

/* Finds references in typed or spoken text ("John 3:16", "first John chapter
 * three verse sixteen"). `context` resolves "verse 5" on its own and is
 * updated with the last match. */
std::vector<Detection> ParseReferences(const QString &text, Reference *context = nullptr);

class Translation {
public:
	struct Verse {
		int book, chapter, verse;
		QString text;
	};

	/* Accepts JSON, CSV/TSV, OSIS or Zefania XML and "Book 1:1 text" files. */
	static std::shared_ptr<Translation> Import(const QString &path, QString *error);
	static std::shared_ptr<Translation> LoadStored(const QString &path, bool searchable = true);
	bool Store(const QString &path) const;

	QString name;

	int VerseCount() const { return int(verses.size()); }
	int LastVerse(int book, int chapter) const { return lastVerses.value(book * 1000 + chapter); }
	/* Empty when the passage does not exist in this translation. */
	QString Passage(const Reference &reference) const;
	bool Step(Reference &reference, int direction) const;
	/* Best matches for quoted or half-remembered words. */
	std::vector<Detection> Search(const QString &text, int limit) const;

private:
	std::vector<Verse> verses;
	QHash<int, int> positions;
	QHash<int, int> lastVerses;
	PhraseIndex phrases;

	void Add(int book, int chapter, int verse, const QString &text);
	void Index(bool searchable = true);
};

} // namespace Live
