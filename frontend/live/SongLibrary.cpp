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

#include "SongLibrary.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>
#include <QXmlStreamReader>

#include <algorithm>

namespace Live {

static QString TidyLines(const QString &text)
{
	QStringList lines;
	for (const QString &line : text.split('\n')) {
		lines << line.simplified();
	}
	while (!lines.isEmpty() && lines.first().isEmpty()) {
		lines.removeFirst();
	}
	while (!lines.isEmpty() && lines.last().isEmpty()) {
		lines.removeLast();
	}
	return lines.join('\n');
}

static QJsonObject ToJson(const Song &song)
{
	QJsonArray sections;
	for (const SongSection &section : song.sections) {
		sections.append(QJsonObject{{"name", section.name}, {"text", section.text}});
	}
	return {{"id", song.id},
		{"title", song.title},
		{"author", song.author},
		{"copyright", song.copyright},
		{"language", song.language},
		{"sections", sections}};
}

static Song FromJson(const QJsonObject &object)
{
	Song song;
	song.id = object["id"].toString();
	song.title = object["title"].toString();
	song.author = object["author"].toString();
	song.copyright = object["copyright"].toString();
	song.language = object["language"].toString();
	for (const QJsonValue &value : object["sections"].toArray()) {
		const QJsonObject section = value.toObject();
		const QString text = TidyLines(section["text"].toString());
		if (!text.isEmpty()) {
			song.sections.push_back({section["name"].toString(), text});
		}
	}
	return song;
}

QString Song::Text() const
{
	QStringList parts;
	for (const SongSection &section : sections) {
		parts << '[' + section.name + "]\n" + section.text;
	}
	return parts.join("\n\n");
}

std::vector<SongSection> Song::ParseText(const QString &source)
{
	/* "[Chorus]", "Chorus:", "(Verse 2)", "Bridge x2" on a line of their own.
	 * Everything else is split at blank lines. */
	static const QRegularExpression bracket("^\\[(.+)\\]$");
	static const QRegularExpression word("^((?:pre-?\\s?|post-?\\s?)?(?:verse|chorus|bridge|refrain|intro|outro|"
					     "ending|tag|interlude|vamp|call|response|stanza|ẹsẹ|ese|egbe|ègbè|amsa|baiti)"
					     "(?:\\s*\\d+[a-z]?|\\s+[a-z]|\\s+(?:one|two|three|four|five|six|seven|eight))?)"
					     "\\s*:?\\s*(?:\\(?(?:x\\s*\\d+|\\d+\\s*x|repeat)\\)?)?\\s*:?$",
					     QRegularExpression::CaseInsensitiveOption |
						     QRegularExpression::UseUnicodePropertiesOption);
	std::vector<SongSection> result;
	QString name, body;
	int verses = 0;
	auto flush = [&] {
		const QString text = TidyLines(body);
		body.clear();
		if (text.isEmpty()) {
			return;
		}
		if (name.isEmpty()) {
			name = QString("Verse %1").arg(++verses);
		} else if (name.startsWith("verse", Qt::CaseInsensitive)) {
			verses++;
		}
		result.push_back({name, text});
		name.clear();
	};
	QString plain = source;
	plain.replace("\r\n", "\n").replace('\r', '\n').replace(QChar(0x2028), '\n').replace(QChar(0x2029), "\n\n");
	plain.remove(QChar(0x200B)).remove(QChar(0xFEFF));
	QStringList lines = plain.split('\n');
	for (QString &line : lines) {
		line = line.simplified();
	}
	/* Some pages put a blank line after every line, and two or more between
	 * the verses. */
	int words = 0, pairs = 0, wide = 0;
	for (int i = 0; i < lines.size(); i++) {
		const bool here = !lines[i].isEmpty(), next = i + 1 < lines.size() && !lines[i + 1].isEmpty();
		words += here;
		pairs += here && next;
		wide += !here && i > 0 && lines[i - 1].isEmpty() && words && next;
	}
	if (words >= 4 && !pairs && wide) {
		for (int i = int(lines.size()) - 2; i > 0; i--) {
			if (lines[i].isEmpty() && !lines[i - 1].isEmpty()) {
				lines.removeAt(i);
			}
		}
	}
	for (const QString &line : lines) {
		auto heading = bracket.match(line);
		if (!heading.hasMatch()) {
			const bool inside = line.startsWith('(') && line.endsWith(')');
			heading = word.match(inside ? line.mid(1, line.size() - 2) : line);
		}
		if (heading.hasMatch()) {
			flush();
			name = heading.captured(1).trimmed();
			name[0] = name[0].toUpper();
		} else if (line.isEmpty()) {
			flush();
		} else {
			body += line + '\n';
		}
	}
	flush();
	return result;
}

/* ------------------------------------------------------------------------- */

void SongLibrary::Load(const QString &bundledFile, const QString &folder_)
{
	folder = folder_;
	songs.clear();

	QHash<QString, int> positions;
	QFile bundled(bundledFile);
	if (bundled.open(QIODevice::ReadOnly)) {
		for (const QJsonValue &value : QJsonDocument::fromJson(bundled.readAll()).array()) {
			Song song = FromJson(value.toObject());
			song.builtIn = true;
			if (!song.title.isEmpty() && !positions.contains(song.id)) {
				positions.insert(song.id, int(songs.size()));
				songs.push_back(song);
			}
		}
	}
	for (const QFileInfo &info : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
		QFile file(info.absoluteFilePath());
		if (!file.open(QIODevice::ReadOnly)) {
			continue;
		}
		Song song = FromJson(QJsonDocument::fromJson(file.readAll()).object());
		song.id = info.completeBaseName();
		if (song.title.isEmpty()) {
			continue;
		}
		if (positions.contains(song.id)) {
			songs[positions[song.id]] = song;
		} else {
			positions.insert(song.id, int(songs.size()));
			songs.push_back(song);
		}
	}
	Index();
}

void SongLibrary::Index()
{
	std::sort(songs.begin(), songs.end(), [](const Song &a, const Song &b) {
		const int order = QString::localeAwareCompare(a.title, b.title);
		return order ? order < 0 : a.id < b.id;
	});
	entries.clear();
	index.Clear();
	for (int i = 0; i < int(songs.size()); i++) {
		for (int s = 0; s < int(songs[i].sections.size()); s++) {
			index.Add(songs[i].sections[s].text);
			entries.push_back({i, s});
		}
	}
	index.Build();
}

const Song *SongLibrary::Find(const QString &id) const
{
	for (const Song &song : songs) {
		if (song.id == id) {
			return &song;
		}
	}
	return nullptr;
}

bool SongLibrary::Save(Song &song, QString *error)
{
	if (song.id.isEmpty()) {
		song.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	}
	QDir().mkpath(folder);
	QSaveFile file(QDir(folder).filePath(song.id + ".json"));
	const QByteArray data = QJsonDocument(ToJson(song)).toJson();
	if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
		if (error) {
			*error = file.errorString();
		}
		return false;
	}
	song.builtIn = false;
	auto found = std::find_if(songs.begin(), songs.end(), [&](const Song &other) { return other.id == song.id; });
	if (found == songs.end()) {
		songs.push_back(song);
	} else {
		*found = song;
	}
	Index();
	return true;
}

bool SongLibrary::Delete(const QString &id)
{
	const Song *song = Find(id);
	if (!song || song->builtIn || !QFile::remove(QDir(folder).filePath(id + ".json"))) {
		return false;
	}
	songs.erase(std::remove_if(songs.begin(), songs.end(), [&](const Song &other) { return other.id == id; }),
		    songs.end());
	Index();
	return true;
}

QStringList SongLibrary::Search(const QString &text, const QString &language, int limit) const
{
	const QStringList wanted = SearchWords(text);
	auto allowed = [&](const Song &song) {
		return language.isEmpty() || song.language.contains(language, Qt::CaseInsensitive);
	};
	/* Titles that start with the words, titles and writers that contain
	 * them, then songs with those words in them. */
	QStringList first, second, third;
	for (const Song &song : songs) {
		if (!allowed(song)) {
			continue;
		}
		const QStringList title = SearchWords(song.title);
		const QString joined = ' ' + title.join(' ');
		const QString all = joined + ' ' + SearchWords(song.author).join(' ');
		bool everyWord = true;
		for (const QString &word : wanted) {
			everyWord = everyWord && all.contains(' ' + word);
		}
		if (wanted.isEmpty() || joined.startsWith(' ' + wanted.join(' '))) {
			first << song.id;
		} else if (everyWord) {
			second << song.id;
		}
	}
	if (!wanted.isEmpty()) {
		for (const PhraseIndex::Match &match : index.Search(text, 40)) {
			const Song &song = songs[entries[match.id].song];
			if (allowed(song)) {
				third << song.id;
			}
		}
	}
	QStringList result = first + second + third;
	result.removeDuplicates();
	return limit > 0 ? result.mid(0, limit) : result;
}

/* ------------------------------------------------------------------------- */

static QString WithoutChords(const QString &line)
{
	static const QRegularExpression chord("\\[[A-G][^\\]]*\\]");
	return QString(line).remove(chord);
}

static QString LongSectionName(const QString &code)
{
	static const QRegularExpression pattern("^([a-z]+)\\s*(\\d*)([a-z]?)$", QRegularExpression::CaseInsensitiveOption);
	auto match = pattern.match(code.trimmed());
	if (!match.hasMatch()) {
		return code.trimmed();
	}
	static const QHash<QString, QString> names{{"v", "Verse"},      {"c", "Chorus"}, {"b", "Bridge"},
						   {"p", "Pre-chorus"}, {"t", "Tag"},    {"e", "Ending"},
						   {"i", "Intro"},      {"o", "Other"}};
	const QString name = names.value(match.captured(1).toLower());
	return name.isEmpty() ? code.trimmed()
			      : (name + ' ' + match.captured(2) + match.captured(3)).trimmed();
}

static bool ImportXml(const QByteArray &data, Song &song, QString *error)
{
	QXmlStreamReader xml(data);
	QString section, body;
	bool openLyrics = false;
	int skip = 0;
	while (!xml.atEnd()) {
		xml.readNext();
		const QString tag = xml.name().toString().toLower();
		if (xml.isStartElement()) {
			if (skip || tag == "chord" || tag == "comment") {
				/* OpenLyrics 0.9 puts words inside <chord>. */
				if (tag != "chord") {
					skip++;
				}
			} else if (tag == "title" && song.title.isEmpty()) {
				song.title = xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
			} else if (tag == "author") {
				const QString author =
					xml.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
				song.author += (song.author.isEmpty() || author.isEmpty() ? "" : ", ") + author;
			} else if (tag == "copyright") {
				song.copyright = xml.readElementText().simplified();
			} else if (tag == "verse" && xml.attributes().hasAttribute("name")) {
				openLyrics = true;
				section = LongSectionName(xml.attributes().value("name").toString());
				body.clear();
			} else if (tag == "br" && openLyrics) {
				body += '\n';
			} else if (tag == "lines" && openLyrics && !body.isEmpty()) {
				body += '\n';
			} else if (tag == "lyrics" && !openLyrics) {
				/* OpenSong: one text block with [V1] headings, or
				 * OpenLyrics, which has <verse> elements inside. */
				QString text;
				while (!xml.atEnd()) {
					xml.readNext();
					if (xml.isCharacters()) {
						text += xml.text().toString();
					} else {
						break;
					}
				}
				if (xml.isEndElement()) {
					QStringList lines;
					for (QString line : text.split('\n')) {
						line.remove('\r');
						/* Chord and comment lines. */
						if (line.startsWith('.') || line.startsWith(';')) {
							continue;
						}
						if (line.startsWith('[')) {
							const QString code = line.section('[', 1).section(']', 0, 0);
							lines << "" << '[' + LongSectionName(code) + ']';
						} else {
							lines << line.remove('_').remove('|');
						}
					}
					song.sections = Song::ParseText(lines.join('\n'));
				} else if (xml.isStartElement() && xml.attributes().hasAttribute("name")) {
					openLyrics = true;
					section = LongSectionName(xml.attributes().value("name").toString());
					body.clear();
				}
			}
		} else if (xml.isEndElement()) {
			if (skip) {
				skip--;
			} else if (tag == "verse" && openLyrics) {
				const QString text = TidyLines(body);
				if (!text.isEmpty()) {
					song.sections.push_back({section, text});
				}
				body.clear();
			}
		} else if (xml.isCharacters() && openLyrics && !skip) {
			/* Line breaks are <br/>, white space is only layout. */
			body += xml.text().toString().replace('\n', ' ');
		}
	}
	if (xml.hasError()) {
		*error = xml.errorString();
		return false;
	}
	return true;
}

static void ImportChordPro(const QString &text, Song &song)
{
	static const QRegularExpression directive("^\\{\\s*([a-z_]+)\\s*:?\\s*(.*?)\\s*\\}$",
						  QRegularExpression::CaseInsensitiveOption);
	QStringList lines;
	for (const QString &raw : text.split('\n')) {
		const QString line = raw.trimmed();
		if (line.startsWith('#')) {
			continue;
		}
		auto match = directive.match(line);
		if (!match.hasMatch()) {
			lines << WithoutChords(line);
			continue;
		}
		const QString key = match.captured(1).toLower(), value = match.captured(2);
		if (key == "title" || key == "t") {
			song.title = value;
		} else if (key == "artist" || key == "composer" || key == "lyricist") {
			song.author = value;
		} else if (key == "copyright") {
			song.copyright = value;
		} else if (key == "start_of_chorus" || key == "soc") {
			lines << "" << "[Chorus]";
		} else if (key == "start_of_bridge" || key == "sob") {
			lines << "" << "[Bridge]";
		} else if (key == "start_of_verse" || key == "sov") {
			lines << "";
		} else if (key.startsWith("end_of") || key == "eoc" || key == "eov" || key == "eob") {
			lines << "";
		}
	}
	song.sections = Song::ParseText(lines.join('\n'));
}

std::vector<Song> SongLibrary::Import(const QString &path, QString *error)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		*error = file.errorString();
		return {};
	}
	const QByteArray data = file.readAll();
	QString text = QString::fromUtf8(data);
	if (text.contains(QChar(0xFFFD))) {
		text = QString::fromLatin1(data);
	}
	if (text.startsWith(QChar(0xFEFF))) {
		text.remove(0, 1);
	}
	text.replace("\r\n", "\n").replace('\r', '\n');

	std::vector<Song> result;
	const QString start = text.left(200).trimmed();
	if (start.startsWith('<')) {
		Song song;
		if (!ImportXml(data, song, error)) {
			return {};
		}
		result.push_back(song);
	} else if (start.startsWith('[') && !QJsonDocument::fromJson(data).array().isEmpty()) {
		for (const QJsonValue &value : QJsonDocument::fromJson(data).array()) {
			result.push_back(FromJson(value.toObject()));
			result.back().id.clear();
		}
	} else if (text.contains(QRegularExpression("^\\s*\\{\\s*(t|title)\\s*:",
						    QRegularExpression::MultilineOption |
							    QRegularExpression::CaseInsensitiveOption))) {
		Song song;
		ImportChordPro(text, song);
		result.push_back(song);
	} else {
		Song song;
		/* A short first line followed by a blank line is a title. */
		static const QRegularExpression titled("^\\s*([^\\n\\[]{2,80})\\n\\s*\\n(.+)$",
						       QRegularExpression::DotMatchesEverythingOption);
		auto match = titled.match(text);
		if (match.hasMatch() && Song::ParseText(match.captured(1)).size() == 1) {
			song.title = match.captured(1).simplified();
			song.sections = Song::ParseText(match.captured(2));
		} else {
			song.sections = Song::ParseText(text);
		}
		result.push_back(song);
	}
	for (Song &song : result) {
		if (song.title.isEmpty()) {
			song.title = QFileInfo(path).completeBaseName();
		}
	}
	result.erase(std::remove_if(result.begin(), result.end(), [](const Song &song) { return !song.HasWords(); }),
		     result.end());
	if (result.empty() && error->isEmpty()) {
		*error = "No words were found in this file.";
	}
	return result;
}

std::vector<SongSlide> SongLibrary::Slides(const Song &song, int lines)
{
	lines = std::max(1, lines);
	std::vector<SongSlide> slides;
	for (int s = 0; s < int(song.sections.size()); s++) {
		const QStringList all = song.sections[s].text.split('\n', Qt::SkipEmptyParts);
		const int count = int(all.size());
		const int parts = std::max(1, (count + lines - 1) / lines);
		/* Spread evenly: 5 lines at 4 per slide are 3 and 2, not 4 and 1. */
		int position = 0;
		for (int part = 0; part < parts; part++) {
			const int take = (count - position + parts - part - 1) / (parts - part);
			slides.push_back({song.sections[s].name, all.mid(position, take).join('\n'), s});
			position += take;
		}
	}
	return slides;
}

SongLibrary::Detection SongLibrary::Detect(const QString &heard) const
{
	Detection result;
	const std::vector<PhraseIndex::Match> matches = index.Search(heard, 12);
	/* Common phrases ("praise the Lord") are in many songs. */
	if (matches.empty() || matches[0].shared < 4) {
		return result;
	}
	const Entry &best = entries[matches[0].id];
	result = {songs[best.song].id, best.section, matches[0].score};
	for (const PhraseIndex::Match &match : matches) {
		const Song &other = songs[entries[match.id].song];
		if (entries[match.id].song != best.song && other.title != songs[best.song].title) {
			/* Another song fits almost as well: not sure yet. */
			if (match.score > matches[0].score * 0.88f) {
				result.confidence *= 0.7f;
			}
			break;
		}
	}
	return result;
}

int SongLibrary::Follow(const std::vector<SongSlide> &slides, const QString &heard, int current)
{
	PhraseIndex local;
	for (const SongSlide &slide : slides) {
		local.Add(slide.text);
	}
	local.Build();

	int best = -1;
	float bestScore = 0.0f;
	for (const PhraseIndex::Match &match : local.Search(heard, int(slides.size()))) {
		if (match.shared < 3 && match.score < 0.45f) {
			continue;
		}
		/* The next slide is the likeliest, then the current one. */
		const float score = match.score + (match.id == current + 1 ? 0.06f : match.id == current ? 0.04f : 0.0f);
		if (score > bestScore) {
			bestScore = score;
			best = match.id;
		}
	}
	return bestScore >= 0.42f ? best : -1;
}

bool SongLibrary::AtEnd(const SongSlide &slide, const QString &heard)
{
	const QStringList words = SearchWords(slide.text), said = SearchWords(heard);
	const QStringList ending = words.mid(std::max(qsizetype(0), words.size() - 4));
	const QStringList recent = said.mid(std::max(qsizetype(0), said.size() - 6));
	int found = 0;
	for (const QString &word : ending) {
		found += recent.contains(word);
	}
	return ending.size() >= 2 && found >= int(ending.size()) - (ending.size() > 3 ? 1 : 0);
}

} // namespace Live
