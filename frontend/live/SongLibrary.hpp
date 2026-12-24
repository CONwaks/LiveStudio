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

#include <QString>
#include <QStringList>

#include <vector>

/* Songs, song files and recognising a song from its words. Qt Core only. */
namespace Live {

struct SongSection {
	QString name; /* "Verse 1", "Chorus" */
	QString text;
};

struct Song {
	QString id;
	QString title;
	QString author;
	QString copyright;
	QString language;
	std::vector<SongSection> sections;
	bool builtIn = false;

	/* Listed by title only: the words are still to be added. */
	bool HasWords() const { return !sections.empty(); }
	/* "[Verse 1]" headings with the words below, for editing. */
	QString Text() const;
	static std::vector<SongSection> ParseText(const QString &text);
};

struct SongSlide {
	QString section;
	QString text;
	int sectionIndex = 0;
};

class SongLibrary {
public:
	/* Bundled songs are read only; the user's own are kept in `folder`. */
	void Load(const QString &bundledFile, const QString &folder);
	const std::vector<Song> &Songs() const { return songs; }
	const Song *Find(const QString &id) const;
	/* Saves a new or changed song. A changed bundled song becomes the
	 * user's own copy, which replaces it in the list. */
	bool Save(Song &song, QString *error);
	bool Delete(const QString &id);

	/* Ids for a title, author or words, best first; all songs if empty. */
	QStringList Search(const QString &text, const QString &language, int limit) const;

	/* OpenLyrics, OpenSong, ChordPro and plain text, one or more songs. */
	static std::vector<Song> Import(const QString &path, QString *error);

	/* `lines` per slide, never splitting a line. */
	static std::vector<SongSlide> Slides(const Song &song, int lines);

	struct Detection {
		QString id;
		int section = -1;
		float confidence = 0.0f;
	};
	/* The song being sung, from the last words heard. */
	Detection Detect(const QString &heard) const;
	/* Slide of this song that was just sung, or -1. `current` breaks ties
	 * so that repeated choruses move forward, not back. */
	static int Follow(const std::vector<SongSlide> &slides, const QString &heard, int current);
	/* The last words of the slide were sung, so the next one is due. */
	static bool AtEnd(const SongSlide &slide, const QString &heard);

private:
	struct Entry {
		int song;
		int section;
	};
	std::vector<Song> songs;
	std::vector<Entry> entries;
	PhraseIndex index;
	QString folder;

	void Index();
};

} // namespace Live
