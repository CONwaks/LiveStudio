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

#include "ScriptureLibrary.hpp"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextStream>
#include <QXmlStreamReader>

#include <algorithm>
#include <cmath>

namespace Live {

struct Book {
	const char *name;
	const char *aliases;
};

/* Numbered books are matched as "<number> <alias>". */
static const Book kBooks[] = {
	{"Genesis", "genesis gen ge"},
	{"Exodus", "exodus exod exo ex"},
	{"Leviticus", "leviticus lev lv"},
	{"Numbers", "numbers num nu"},
	{"Deuteronomy", "deuteronomy deut deu dt"},
	{"Joshua", "joshua josh jos"},
	{"Judges", "judges judg jdg"},
	{"Ruth", "ruth rut ru"},
	{"1 Samuel", "samuel sam sa"},
	{"2 Samuel", "samuel sam sa"},
	{"1 Kings", "kings kgs ki"},
	{"2 Kings", "kings kgs ki"},
	{"1 Chronicles", "chronicles chron chr ch"},
	{"2 Chronicles", "chronicles chron chr ch"},
	{"Ezra", "ezra ezr"},
	{"Nehemiah", "nehemiah neh"},
	{"Esther", "esther esth est"},
	{"Job", "job jb"},
	{"Psalms", "psalms psalm psa ps pss"},
	{"Proverbs", "proverbs proverb prov pro pr"},
	{"Ecclesiastes", "ecclesiastes eccl ecc qoheleth"},
	{"Song of Solomon", "canticles sos songs song"},
	{"Isaiah", "isaiah isa"},
	{"Jeremiah", "jeremiah jer"},
	{"Lamentations", "lamentations lam"},
	{"Ezekiel", "ezekiel ezek eze"},
	{"Daniel", "daniel dan dn"},
	{"Hosea", "hosea hos"},
	{"Joel", "joel joe"},
	{"Amos", "amos amo"},
	{"Obadiah", "obadiah obad oba"},
	{"Jonah", "jonah jon"},
	{"Micah", "micah mic"},
	{"Nahum", "nahum nah"},
	{"Habakkuk", "habakkuk hab"},
	{"Zephaniah", "zephaniah zeph zep"},
	{"Haggai", "haggai hag"},
	{"Zechariah", "zechariah zech zec"},
	{"Malachi", "malachi mal"},
	{"Matthew", "matthew matt mat mt"},
	{"Mark", "mark mrk mk"},
	{"Luke", "luke luk lk"},
	{"John", "john joh jhn jn"},
	{"Acts", "acts act"},
	{"Romans", "romans rom ro"},
	{"1 Corinthians", "corinthians cor co"},
	{"2 Corinthians", "corinthians cor co"},
	{"Galatians", "galatians gal"},
	{"Ephesians", "ephesians eph"},
	{"Philippians", "philippians phil php"},
	{"Colossians", "colossians col"},
	{"1 Thessalonians", "thessalonians thess thes th"},
	{"2 Thessalonians", "thessalonians thess thes th"},
	{"1 Timothy", "timothy tim ti"},
	{"2 Timothy", "timothy tim ti"},
	{"Titus", "titus tit"},
	{"Philemon", "philemon phlm phm"},
	{"Hebrews", "hebrews heb"},
	{"James", "james jas jam"},
	{"1 Peter", "peter pet pe"},
	{"2 Peter", "peter pet pe"},
	{"1 John", "john joh jhn jn"},
	{"2 John", "john joh jhn jn"},
	{"3 John", "john joh jhn jn"},
	{"Jude", "jude jud"},
	{"Revelation", "revelation revelations rev re apocalypse"},
};
static constexpr int kBookCount = int(std::size(kBooks));
static_assert(kBookCount == 66);

static const QHash<QString, int> &BookAliases()
{
	static const QHash<QString, int> aliases = [] {
		QHash<QString, int> map;
		for (int i = 0; i < kBookCount; i++) {
			QString name = QString(kBooks[i].name).toLower();
			QString prefix = name[0].isDigit() ? name.left(2) : QString();
			for (const QString &alias : QString(kBooks[i].aliases).split(' ')) {
				map.insert(prefix + alias, i + 1);
			}
		}
		return map;
	}();
	return aliases;
}

QString BookName(int book)
{
	return book >= 1 && book <= kBookCount ? QString(kBooks[book - 1].name) : QString();
}

QString Reference::Text() const
{
	QString text = QString("%1 %2").arg(BookName(book)).arg(chapter);
	if (verse > 0) {
		text += QString(":%1").arg(verse);
		if (lastVerse > verse) {
			text += QString("-%1").arg(lastVerse);
		}
	}
	return text;
}

/* ------------------------------------------------------------------------- */

struct Token {
	QString word;
	int number = -1;
	/* Ordinals only ever number a book, never a chapter. */
	bool ordinal = false;
};

static int SmallNumber(const QString &word)
{
	static const QStringList values = {"zero",    "one",     "two",       "three",    "four",
					   "five",    "six",     "seven",     "eight",    "nine",
					   "ten",     "eleven",  "twelve",    "thirteen", "fourteen",
					   "fifteen", "sixteen", "seventeen", "eighteen", "nineteen"};
	static const QStringList tens = {"twenty", "thirty", "forty", "fifty", "sixty", "seventy", "eighty", "ninety"};
	int index = int(values.indexOf(word));
	if (index >= 0) {
		return index;
	}
	index = int(tens.indexOf(word));
	return index >= 0 ? 20 + index * 10 : -1;
}

static std::vector<Token> Tokenize(const QString &text)
{
	static const QRegularExpression pattern("[a-z]+|[0-9]+|[:\\-\\x{2013}]");
	std::vector<QString> raw;
	auto it = pattern.globalMatch(text.toLower());
	while (it.hasNext()) {
		raw.push_back(it.next().captured());
	}

	std::vector<Token> tokens;
	for (size_t i = 0; i < raw.size(); i++) {
		const QString &word = raw[i];
		Token token{word};
		if (word[0].isDigit()) {
			token.number = word.toInt();
			/* "1st John" */
			if (i + 1 < raw.size() && (raw[i + 1] == "st" || raw[i + 1] == "nd" || raw[i + 1] == "rd")) {
				token.ordinal = true;
				i++;
			}
		} else if (word == "first" || word == "i") {
			token.number = 1;
			token.ordinal = true;
		} else if (word == "second" || word == "ii") {
			token.number = 2;
			token.ordinal = true;
		} else if (word == "third" || word == "iii") {
			token.number = 3;
			token.ordinal = true;
		} else if (int value = SmallNumber(word); value >= 0) {
			size_t next = i + 1;
			if (value >= 1 && value <= 9 && next < raw.size() && raw[next] == "hundred") {
				value *= 100;
				next++;
				if (next + 1 < raw.size() && raw[next] == "and" && SmallNumber(raw[next + 1]) > 0) {
					next++;
				}
				int rest = next < raw.size() ? SmallNumber(raw[next]) : -1;
				if (rest > 0) {
					value += rest;
					next++;
				}
			}
			/* "thirty nine" */
			if (value % 100 >= 20 && value % 10 == 0 && next < raw.size()) {
				int unit = SmallNumber(raw[next]);
				if (unit >= 1 && unit <= 9) {
					value += unit;
					next++;
				}
			}
			token.number = value;
			i = next - 1;
		}
		tokens.push_back(token);
	}
	return tokens;
}

/* Returns the number of tokens used by a book name at `start`. */
static size_t MatchBook(const std::vector<Token> &tokens, size_t start, int &book)
{
	const auto &aliases = BookAliases();
	if (tokens[start].number >= 1 && tokens[start].number <= 3 && start + 1 < tokens.size()) {
		auto found = aliases.constFind(QString("%1 %2").arg(tokens[start].number).arg(tokens[start + 1].word));
		if (found != aliases.constEnd()) {
			book = *found;
			return 2;
		}
	}
	if (tokens[start].number >= 0) {
		return 0;
	}
	if (tokens[start].word == "song" && start + 2 < tokens.size() && tokens[start + 1].word == "of") {
		book = 22;
		return 3;
	}
	auto found = aliases.constFind(tokens[start].word);
	if (found == aliases.constEnd()) {
		return 0;
	}
	book = *found;
	return 1;
}

int FindBook(const QString &name)
{
	std::vector<Token> tokens = Tokenize(name);
	int book = 0;
	/* Data files spell numbered books "1 John", "I John" or "1John". */
	if (tokens.empty() || MatchBook(tokens, 0, book) == 0) {
		return 0;
	}
	return book;
}

static bool IsWord(const std::vector<Token> &tokens, size_t i, std::initializer_list<const char *> words)
{
	if (i >= tokens.size()) {
		return false;
	}
	return std::any_of(words.begin(), words.end(), [&](const char *word) { return tokens[i].word == word; });
}

static bool IsNumber(const std::vector<Token> &tokens, size_t i)
{
	return i < tokens.size() && tokens[i].number > 0 && !tokens[i].ordinal;
}

/* Parses an optional "-18" / "to 18" / "through 18" after a verse. */
static size_t ParseRange(const std::vector<Token> &tokens, size_t i, Reference &reference)
{
	if (IsWord(tokens, i, {"-", "\u2013", "to", "through", "and"})) {
		size_t next = i + 1;
		if (IsWord(tokens, next, {"verse", "verses"})) {
			next++;
		}
		if (IsNumber(tokens, next) && tokens[next].number > reference.verse) {
			/* "verses 4 and 9" is two verses, not a range. */
			if (tokens[i].word != "and" || tokens[next].number == reference.verse + 1) {
				reference.lastVerse = tokens[next].number;
				return next + 1;
			}
		}
	}
	return i;
}

std::vector<Detection> ParseReferences(const QString &text, Reference *context)
{
	std::vector<Token> tokens = Tokenize(text);
	std::vector<Detection> found;
	Reference current = context ? *context : Reference{};

	size_t i = 0;
	while (i < tokens.size()) {
		int book = 0;
		size_t used = MatchBook(tokens, i, book);
		if (used) {
			size_t next = i + used;
			bool spelled = false;
			if (IsWord(tokens, next, {"chapter", "chapters", "ch"})) {
				spelled = true;
				next++;
			}
			if (IsNumber(tokens, next)) {
				Detection detection;
				detection.direct = true;
				detection.reference = {book, tokens[next].number, 0, 0};
				next++;
				bool separator = false;
				if (IsWord(tokens, next, {":", "verse", "verses", "vs", "v", "from"})) {
					separator = true;
					next++;
					if (IsWord(tokens, next, {"verse", "verses"})) {
						next++;
					}
				}
				if (IsNumber(tokens, next)) {
					detection.reference.verse = tokens[next].number;
					next = ParseRange(tokens, next + 1, detection.reference);
				}
				detection.confidence = detection.reference.verse == 0 ? (spelled ? 0.75f : 0.6f)
						       : separator                    ? 0.98f
										      : 0.9f;
				current = detection.reference;
				found.push_back(detection);
				i = next;
				continue;
			}
			i += 1;
			continue;
		}

		/* "verse 5", "chapter 4 verse 2" continue the last passage. */
		if (current.Valid() && IsWord(tokens, i, {"verse", "verses", "chapter"}) && IsNumber(tokens, i + 1)) {
			Detection detection;
			detection.direct = true;
			detection.confidence = 0.9f;
			detection.reference = current;
			detection.reference.lastVerse = 0;
			size_t next = i + 2;
			if (tokens[i].word == "chapter") {
				detection.reference.chapter = tokens[i + 1].number;
				detection.reference.verse = 0;
				detection.confidence = 0.6f;
				if (IsWord(tokens, next, {"verse", "verses"}) && IsNumber(tokens, next + 1)) {
					detection.reference.verse = tokens[next + 1].number;
					detection.confidence = 0.92f;
					next += 2;
				}
			} else {
				detection.reference.verse = tokens[i + 1].number;
			}
			if (detection.reference.verse) {
				next = ParseRange(tokens, next, detection.reference);
			}
			current = detection.reference;
			found.push_back(detection);
			i = next;
			continue;
		}
		i++;
	}
	if (context) {
		*context = current;
	}
	return found;
}

/* ------------------------------------------------------------------------- */

static int Key(int book, int chapter, int verse)
{
	return book * 1000000 + chapter * 1000 + verse;
}

void Translation::Add(int book, int chapter, int verse, const QString &text)
{
	QString clean = text.simplified();
	if (book < 1 || book > kBookCount || chapter < 1 || verse < 1 || chapter > 999 || verse > 999 ||
	    clean.isEmpty() || positions.contains(Key(book, chapter, verse))) {
		return;
	}
	positions.insert(Key(book, chapter, verse), int(verses.size()));
	verses.push_back({book, chapter, verse, clean});
	int &last = lastVerses[book * 1000 + chapter];
	last = std::max(last, verse);
}

void Translation::Index(bool searchable)
{
	std::sort(verses.begin(), verses.end(), [](const Verse &a, const Verse &b) {
		return Key(a.book, a.chapter, a.verse) < Key(b.book, b.chapter, b.verse);
	});
	positions.clear();
	phrases.Clear();
	for (int i = 0; i < int(verses.size()); i++) {
		positions.insert(Key(verses[i].book, verses[i].chapter, verses[i].verse), i);
		if (searchable) {
			phrases.Add(verses[i].text);
		}
	}
	phrases.Build();
}

QString Translation::Passage(const Reference &reference) const
{
	QStringList parts;
	int first = std::max(reference.verse, 1);
	int last = std::max(reference.lastVerse, first);
	for (int verse = first; verse <= last; verse++) {
		auto found = positions.constFind(Key(reference.book, reference.chapter, verse));
		if (found == positions.constEnd()) {
			break;
		}
		parts << verses[*found].text;
	}
	return parts.join(' ');
}

bool Translation::Step(Reference &reference, int direction) const
{
	int verse = std::max(direction > 0 ? std::max(reference.verse, reference.lastVerse) : reference.verse, 1);
	auto found = positions.constFind(Key(reference.book, reference.chapter, verse));
	if (found == positions.constEnd()) {
		return false;
	}
	int next = *found + (direction > 0 ? 1 : -1);
	if (next < 0 || next >= int(verses.size())) {
		return false;
	}
	reference = {verses[next].book, verses[next].chapter, verses[next].verse, 0};
	return true;
}

std::vector<Detection> Translation::Search(const QString &text, int limit) const
{
	std::vector<Detection> result;
	for (const PhraseIndex::Match &match : phrases.Search(text, limit)) {
		const Verse &verse = verses[match.id];
		result.push_back({{verse.book, verse.chapter, verse.verse, 0}, match.score, false});
	}
	return result;
}

/* ------------------------------------------------------------------------- */

static QStringList SplitCsv(const QString &line, QChar separator)
{
	QStringList fields;
	QString field;
	bool quoted = false;
	for (int i = 0; i < line.size(); i++) {
		QChar c = line[i];
		if (quoted) {
			if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') {
				field += '"';
				i++;
			} else if (c == '"') {
				quoted = false;
			} else {
				field += c;
			}
		} else if (c == '"') {
			quoted = true;
		} else if (c == separator) {
			fields << field;
			field.clear();
		} else {
			field += c;
		}
	}
	return fields << field;
}

static int BookFromField(const QString &field)
{
	bool number = false;
	int value = field.trimmed().toInt(&number);
	return number ? value : FindBook(field);
}

std::shared_ptr<Translation> Translation::Import(const QString &path, QString *error)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		*error = file.errorString();
		return nullptr;
	}
	auto result = std::make_shared<Translation>();
	result->name = QFileInfo(path).completeBaseName();
	QByteArray data = file.readAll();
	QByteArray start = data.left(512).trimmed();
	if (start.startsWith("\xEF\xBB\xBF")) {
		start = start.mid(3);
		data = data.mid(3);
	}

	if (start.startsWith('{') || start.startsWith('[')) {
		QJsonParseError parse;
		QJsonDocument document = QJsonDocument::fromJson(data, &parse);
		if (document.isNull()) {
			*error = parse.errorString();
			return nullptr;
		}
		auto addFlat = [&](const QJsonArray &array) {
			for (const QJsonValue &value : array) {
				QJsonObject o = value.toObject();
				QJsonValue book = o.contains("book_name") ? o["book_name"] : o["book"];
				result->Add(book.isDouble() ? book.toInt() : BookFromField(book.toString()),
					    o["chapter"].toVariant().toInt(), o["verse"].toVariant().toInt(),
					    o["text"].toString());
			}
		};
		if (document.isArray()) {
			addFlat(document.array());
		} else {
			QJsonObject root = document.object();
			if (root["verses"].isArray()) {
				addFlat(root["verses"].toArray());
			}
			for (const QJsonValue &bookValue : root["books"].toArray()) {
				QJsonObject book = bookValue.toObject();
				int number = FindBook(book["name"].toString());
				int chapterNumber = 0;
				for (const QJsonValue &chapterValue : book["chapters"].toArray()) {
					QJsonObject chapter = chapterValue.toObject();
					chapterNumber = chapter["chapter"].toInt(chapterNumber + 1);
					for (const QJsonValue &verseValue : chapter["verses"].toArray()) {
						QJsonObject verse = verseValue.toObject();
						result->Add(number, chapterNumber, verse["verse"].toInt(),
							    verse["text"].toString());
					}
				}
			}
		}
	} else if (start.startsWith('<')) {
		QXmlStreamReader xml(data);
		int book = 0, chapter = 0, verse = 0;
		QString text;
		auto flush = [&] {
			result->Add(book, chapter, verse, text);
			text.clear();
			verse = 0;
		};
		int noteDepth = 0;
		while (!xml.atEnd()) {
			xml.readNext();
			QString tag = xml.name().toString().toLower();
			if (xml.isStartElement()) {
				auto attributes = xml.attributes();
				if (noteDepth || tag == "note") {
					noteDepth++;
				} else if (tag == "biblebook") {
					book = attributes.value("bnumber").toInt();
				} else if (tag == "chapter" && attributes.hasAttribute("cnumber")) {
					chapter = attributes.value("cnumber").toInt();
				} else if (tag == "vers") {
					verse = attributes.value("vnumber").toInt();
				} else if (tag == "verse" && attributes.hasAttribute("osisID")) {
					/* "Gen.1.1", as a container or a milestone */
					flush();
					QStringList id =
						attributes.value("osisID").toString().split(' ').first().split('.');
					if (id.size() == 3) {
						QString name = id[0];
						if (name[0].isDigit()) {
							name.insert(1, ' ');
						}
						book = FindBook(name);
						chapter = id[1].toInt();
						verse = id[2].toInt();
					}
				} else if (tag == "verse" && attributes.hasAttribute("eID")) {
					flush();
				}
			} else if (xml.isEndElement()) {
				if (noteDepth) {
					noteDepth--;
				} else if (tag == "vers" || (tag == "verse" && !text.trimmed().isEmpty())) {
					flush();
				}
			} else if (xml.isCharacters() && verse && !noteDepth) {
				text += xml.text().toString();
			}
		}
		if (xml.hasError()) {
			*error = xml.errorString();
			return nullptr;
		}
	} else {
		static const QRegularExpression plain("^\\s*(.+?)\\s+(\\d+):(\\d+)\\s+(.+)$");
		QTextStream stream(&data);
		QStringList header;
		bool first = true;
		while (!stream.atEnd()) {
			QString line = stream.readLine();
			QChar separator = line.contains('\t') ? QChar('\t') : QChar(',');
			QStringList fields = SplitCsv(line, separator);
			if (first) {
				first = false;
				for (const QString &field : fields) {
					header << field.trimmed().toLower();
				}
				if (header.contains("text") || header.contains("t")) {
					continue;
				}
				header.clear();
			}
			auto column = [&](std::initializer_list<const char *> names, int fallback) {
				for (const char *name : names) {
					int index = int(header.indexOf(QLatin1String(name)));
					if (index >= 0) {
						return index;
					}
				}
				return fallback;
			};
			int b = column({"book", "book_name", "b"}, 0), c = column({"chapter", "c"}, 1);
			int v = column({"verse", "v"}, 2), t = column({"text", "t"}, 3);
			if (fields.size() > std::max({b, c, v, t}) && fields[c].trimmed().toInt() > 0) {
				result->Add(BookFromField(fields[b]), fields[c].trimmed().toInt(),
					    fields[v].trimmed().toInt(), fields[t]);
			} else if (auto match = plain.match(line); match.hasMatch()) {
				result->Add(FindBook(match.captured(1)), match.captured(2).toInt(),
					    match.captured(3).toInt(), match.captured(4));
			}
		}
	}

	if (result->verses.empty()) {
		*error = "No verses were found in this file.";
		return nullptr;
	}
	result->Index();
	return result;
}

bool Translation::Store(const QString &path) const
{
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly)) {
		return false;
	}
	QTextStream stream(&file);
	stream << name << '\n';
	for (const Verse &verse : verses) {
		stream << verse.book << '\t' << verse.chapter << '\t' << verse.verse << '\t' << verse.text << '\n';
	}
	stream.flush();
	return file.commit();
}

std::shared_ptr<Translation> Translation::LoadStored(const QString &path, bool searchable)
{
	QFile file(path);
	if (!file.open(QIODevice::ReadOnly)) {
		return nullptr;
	}
	auto result = std::make_shared<Translation>();
	QTextStream stream(&file);
	result->name = stream.readLine();
	while (!stream.atEnd()) {
		QStringList fields = stream.readLine().split('\t');
		if (fields.size() == 4) {
			result->Add(fields[0].toInt(), fields[1].toInt(), fields[2].toInt(), fields[3]);
		}
	}
	if (result->verses.empty()) {
		return nullptr;
	}
	result->Index(searchable);
	return result;
}

} // namespace Live
