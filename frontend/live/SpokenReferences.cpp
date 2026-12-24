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

#include "SpokenReferences.hpp"

#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <algorithm>

namespace Live {

/* The words are turned into plain English ones ("john chapter 3 verse 16"),
 * which ParseReferences understands. */

namespace {

/* Lower case, without tone marks, under-dots, hooks and apostrophes. */
QString Fold(const QString &text)
{
	QString plain;
	for (QChar c : text.toLower().normalized(QString::NormalizationForm_D)) {
		switch (c.unicode()) {
		case 0x0199: /* k with hook */
			plain += 'k';
			break;
		case 0x0257: /* d with hook */
			plain += 'd';
			break;
		case 0x0253: /* b with hook */
			plain += 'b';
			break;
		case 0x01B4: /* y with hook */
			plain += 'y';
			break;
		case 0x0131: /* dotless i */
			plain += 'i';
			break;
		case '\'':
		case 0x2018:
		case 0x2019:
		case 0x02BC:
			break;
		default:
			if (c.category() != QChar::Mark_NonSpacing) {
				plain += c;
			}
		}
	}
	return plain;
}

/* Long vowels are written in different ways: "meedogun", "medogun". */
QString Squeeze(const QString &word)
{
	QString result;
	for (QChar c : word) {
		if (result.isEmpty() || result.back() != c || c.isDigit()) {
			result += c;
		}
	}
	return result;
}

struct Number {
	int value = 0;
	/* "The third", and not "three". */
	bool ordinal = false;
	int used = 0;
};

struct Tongue {
	QHash<QString, int> books;
	int longestBook = 1;
	QSet<QString> chapter, verse, to, from;
	/* Little words between a book, its chapter and the numbers. Those that
	 * make an ordinal ("nke", "ta") are listed in `the` as well. */
	QSet<QString> filler, the;
	QHash<QString, Number> numbers;
	enum { Yoruba, Igbo, Hausa } kind;

	void Books(std::initializer_list<const char *> names)
	{
		int book = 0;
		for (const char *line : names) {
			book++;
			for (const QString &name : QString(line).split(',', Qt::SkipEmptyParts)) {
				const QString key = Squeeze(name.trimmed());
				books.insert(key, book);
				longestBook = std::max(longestBook, int(key.count(' ')) + 1);
			}
		}
	}
	void Count(const QString &word, int value, bool ordinal)
	{
		const QString key = Squeeze(word);
		if (!numbers.contains(key)) {
			numbers.insert(key, {value, ordinal, 1});
		}
	}
	Number Read(const QStringList &words, int at) const;
};

/* Yoruba counts from the nearest ten: 16 is "four less than twenty", 21 is
 * "one more than twenty". The first letter tells "three" (meta) from "the
 * third" (keta). */
void YorubaNumbers(Tongue &tongue)
{
	static const char *units[] = {"okan", "eji", "eta", "erin", "arun", "efa", "eje", "ejo", "esan", "ewa"};
	static const struct {
		const char *name, *joined;
	} tens[] = {{"ogun", "logun"},     {"ogbon", "logbon"}, {"ogoji", "logoji"},   {"adota", "ladota"},
		    {"ogota", "logota"},   {"adorin", "ladorin"}, {"ogorin", "logorin"}, {"adorun", "ladorun"},
		    {"ogorun", "logorun"}, {"adofa", "ladofa"}, {"ogofa", "logofa"},   {"adoje", "ladoje"},
		    {"ogoje", "logoje"},   {"adojo", "ladojo"}, {"ogojo", "logojo"},   {"adosan", "ladosan"},
		    {"ogosan", "logosan"}};
	for (const char *prefix : {"", "k", "ek", "ik", "m"}) {
		const bool ordinal = *prefix != 'm';
		for (int unit = 1; unit <= 10; unit++) {
			const QString word = QString(prefix) + units[unit - 1];
			tongue.Count(word, unit, ordinal);
			if (unit <= 4) {
				tongue.Count(word + "la", 10 + unit, ordinal);
			}
			for (int i = 0; i < int(std::size(tens)); i++) {
				if (unit <= 5) {
					tongue.Count(word + "din" + tens[i].joined, 20 + i * 10 - unit, ordinal);
				}
				if (unit <= 4) {
					tongue.Count(word + "le" + tens[i].joined, 20 + i * 10 + unit, ordinal);
				}
			}
		}
		tongue.Count(QString(prefix) + "edogun", 15, ordinal);
		tongue.Count(QString(prefix) + "edogbon", 25, ordinal);
	}
	for (int i = 0; i < int(std::size(tens)); i++) {
		tongue.Count(tens[i].name, 20 + i * 10, true);
	}
	for (const char *first : {"kini", "ekini", "akoko"}) {
		tongue.Count(first, 1, true);
	}
	tongue.Count("kin", 1, true);
	tongue.Count("kan", 1, false);
}

const Tongue &Yoruba()
{
	static const Tongue tongue = [] {
		Tongue t;
		t.kind = Tongue::Yoruba;
		t.Books({"jenesisi, genesisi, genesis",
			 "eksodu, ekisodu",
			 "lefitiku, lefitikusi",
			 "numeri, nomba",
			 "deuteronomi, diutaronomi",
			 "josua, joshua, josuwa",
			 "onidajo, awon onidajo, adajo",
			 "rutu",
			 "samueli",
			 "",
			 "oba, awon oba",
			 "",
			 "kronika, kironika",
			 "",
			 "esra, esira",
			 "nehemiah, nehemaya",
			 "esteri, esita",
			 "jobu",
			 "psalmu, saamu, orin dafidi, iwe orin dafidi",
			 "owe, iwe owe",
			 "oniwasu, iwe oniwasu",
			 "orin solomoni, orin awon orin",
			 "isaiah, aisaya, isaya",
			 "jeremiah, jeremaya",
			 "ekun jeremiah, ekun jeremaya",
			 "esekieli, isikieli",
			 "danieli",
			 "hosea, hosia",
			 "joeli",
			 "amosi",
			 "obadiah, obadaya",
			 "jona, jonah",
			 "mika",
			 "nahumu, nahum",
			 "habakuku",
			 "sefaniah, sefanaya",
			 "hagai",
			 "sekariah, sakaraya",
			 "malaki",
			 "matiu, mateu, matteu",
			 "marku, maku",
			 "luku",
			 "johanu, johannu, jonu",
			 "ise awon aposteli, ise aposteli, ise awon apositeli",
			 "romu, romanu",
			 "korinti, korinto",
			 "",
			 "galatia, galatianu",
			 "efesu",
			 "filipi",
			 "kolose, kolosse",
			 "tesalonika",
			 "",
			 "timoti, timotiu",
			 "",
			 "titu",
			 "filemoni",
			 "heberu",
			 "jakobu",
			 "peteru",
			 "",
			 "",
			 "",
			 "",
			 "juda, jude",
			 "ifihan, ifihan johanu, iwe ifihan"});
		t.chapter = {"ori", "ipin", "ipini"};
		t.verse = {"ese"};
		t.to = {"de", "titi", "si"};
		t.from = {"lati"};
		t.filler = {"ni", "ti", "iwe", "ninu"};
		YorubaNumbers(t);
		return t;
	}();
	return tongue;
}

const Tongue &Igbo()
{
	static const Tongue tongue = [] {
		Tongue t;
		t.kind = Tongue::Igbo;
		t.Books({"jenesis",
			 "opupu",
			 "levitikos, levitikus",
			 "onuogugu, onu ogugu",
			 "deuteronomi, diuteronomi",
			 "joshua, joshuwa",
			 "ikpe, ndi ikpe, ndikpe",
			 "rut",
			 "samuel, samuwel",
			 "",
			 "eze, ndi eze",
			 "",
			 "ihe emere, ihe e mere, ihemere",
			 "",
			 "ezra",
			 "nehemaya, nehemia",
			 "esta",
			 "job",
			 "abu oma, abuoma",
			 "ilu",
			 "ekliziastis, eklisiastis",
			 "abu solomon, abu nke abu",
			 "aizaya, aisaya",
			 "jeremaya",
			 "abu akwa",
			 "izikiel, ezikiel",
			 "daniel",
			 "hosea, hozea",
			 "joel",
			 "emos, amos",
			 "obadaya",
			 "jona",
			 "maika",
			 "nahum",
			 "habakuk",
			 "zefanaya",
			 "hagai",
			 "zekaraya",
			 "malakai",
			 "matiu",
			 "mak",
			 "luk",
			 "jon",
			 "oru ndi ozi, oru ndi ozi kraist",
			 "rom, ndi rom",
			 "korint, ndi korint",
			 "",
			 "galeshia, ndi galeshia, galetia",
			 "efesos, ndi efesos, efesus",
			 "filipai, ndi filipai",
			 "kolosi, ndi kolosi",
			 "tesalonaika, ndi tesalonaika, tesalonika",
			 "",
			 "timoti",
			 "",
			 "taitos, taitus",
			 "filemon, failimon",
			 "hibru, ndi hibru",
			 "jemis, jemes",
			 "pita",
			 "",
			 "",
			 "",
			 "",
			 "jud",
			 "mkpughe, nkpughe"});
		t.chapter = {"isi", "isiakwukwo", "isiakwuko"};
		t.verse = {"amaokwu", "amokwu", "amaoku"};
		t.to = {"ruo", "rue", "ruo na"};
		t.from = {"site"};
		t.filler = {"nke", "na", "akwukwo"};
		t.the = {"nke"};
		for (const auto &[word, value] : std::initializer_list<std::pair<const char *, int>>{
			     {"otu", 1},   {"abuo", 2},   {"abua", 2},   {"ibuo", 2},    {"ato", 3},      {"ito", 3},
			     {"ano", 4},   {"ino", 4},    {"ise", 5},    {"asa", 7},     {"asato", 8},    {"itolu", 9},
			     {"tolu", 9},  {"itegete", 9}, {"iteghete", 9}, {"itenani", 9}}) {
			t.Count(word, value, false);
		}
		t.Count("mbu", 1, true);
		return t;
	}();
	return tongue;
}

const Tongue &Hausa()
{
	static const Tongue tongue = [] {
		Tongue t;
		t.kind = Tongue::Hausa;
		t.Books({"farawa",
			 "fitowa",
			 "firistoci, littafin firistoci, lewiyawa",
			 "kidaya, littafin kidaya, lisafi",
			 "maimaitawar sharia, kubawar sharia",
			 "joshuwa, yoshuwa, joshua",
			 "alkalawa, mahukunta, littafin mahukunta",
			 "rut, ruth",
			 "samaila",
			 "",
			 "sarakuna",
			 "",
			 "tarihi, labarbaru",
			 "",
			 "ezra",
			 "nehemiya",
			 "esta, esther",
			 "ayuba",
			 "zabura",
			 "karin magana, misalai",
			 "mai waazi, maiwaazi, mai hadishi",
			 "wakar wakoki, waka ta wakoki",
			 "ishaya",
			 "irmiya",
			 "makoki",
			 "ezekiyel, ezekiel",
			 "daniyel, daniel",
			 "hosiya, yusha",
			 "yowel, joel",
			 "amos",
			 "obadiya",
			 "yunana, yunusa",
			 "mika",
			 "nahum",
			 "habakkuk, habakuk",
			 "zafaniya, zefaniya",
			 "haggai",
			 "zakariya, zakariyya",
			 "malaki",
			 "matiyu, matta",
			 "markus",
			 "luka",
			 "yohanna, yahaya",
			 "ayyukan manzanni, ayukan manzanni, ayyukan, ayyuka",
			 "romawa",
			 "korintiyawa, korantiyawa",
			 "",
			 "galatiyawa",
			 "afisawa",
			 "filibiyawa, filippiyawa",
			 "kolosiyawa, kolossiyawa",
			 "tasalonikawa, tassalunikawa",
			 "",
			 "timoti, timotawus",
			 "",
			 "titus",
			 "filimon",
			 "ibraniyawa",
			 "yakub, yakubu",
			 "bitrus",
			 "",
			 "",
			 "",
			 "",
			 "yahuda, yahuza",
			 "wahayi, wahayin yahaya, ruya ta yohanna, ruya ta yahaya, ruya, wahayin yohanna"});
		t.chapter = {"sura", "surah", "babi"};
		t.verse = {"aya", "ayoyi", "ayar"};
		t.to = {"zuwa", "har"};
		t.from = {"daga"};
		t.filler = {"ta", "na", "da", "littafin", "cikin"};
		t.the = {"ta", "na"};
		int unit = 0, ten = 0;
		for (const char *word : {"daya", "biyu", "uku", "hudu", "biyar", "shida", "bakwai", "takwas", "tara"}) {
			t.Count(word, ++unit, false);
		}
		for (const char *word : {"goma", "ashirin", "talatin", "arbain", "hamsin", "sitin", "sabain", "tamanin",
					 "casain"}) {
			t.Count(word, 10 * ++ten, false);
		}
		t.Count("tasain", 90, false);
		t.Count("tisin", 90, false);
		t.Count("farko", 1, true);
		return t;
	}();
	return tongue;
}

Number Tongue::Read(const QStringList &words, int at) const
{
	auto word = [&](int i) { return i < words.size() ? words[i] : QString(); };
	if (at >= words.size()) {
		return {};
	}
	if (words[at][0].isDigit()) {
		return {words[at].toInt(), true, 1};
	}
	auto plain = [&](int i) {
		const auto found = numbers.constFind(Squeeze(word(i)));
		return found == numbers.constEnd() ? Number{} : *found;
	};
	if (kind == Yoruba) {
		/* Recognition often splits the long ones. */
		QString joined;
		Number best;
		for (int i = at; i < std::min(at + 4, int(words.size())); i++) {
			joined += words[i];
			const auto found = numbers.constFind(Squeeze(joined));
			if (found != numbers.constEnd()) {
				best = {found->value, found->ordinal, i - at + 1};
			}
		}
		return best;
	}
	Number total;
	int i = at;
	if (kind == Igbo) {
		auto unit = [&](int k) {
			/* "isii" is six, "isi" a chapter. Only a number can follow
			 * here, so both are six. */
			return word(k) == "isii" || word(k) == "isi" ? Number{6, false, 1} : plain(k);
		};
		bool more = true;
		if (word(i) == "nari" || (word(i) == "otu" && word(i + 1) == "nari")) {
			total.value = 100;
			i += word(i) == "nari" ? 1 : 2;
			more = word(i) == "na";
			i += more;
		}
		if (more && word(i) == "iri") {
			i++;
			const Number times = unit(i);
			if (times.value > 1) {
				i++;
			}
			total.value += 10 * std::max(1, times.value);
			more = word(i) == "na" && unit(i + 1).value;
			i += more;
		}
		if (more) {
			const Number rest = unit(i);
			total.value += rest.value;
			total.ordinal = rest.ordinal;
			i += rest.used;
		}
	} else {
		bool more = true;
		if (word(i) == "dari") {
			total.value = 100;
			i++;
			more = word(i) == "da" && (plain(i + 1).value || word(i + 1) == "sha");
			i += more;
		}
		Number part = plain(i);
		if (more && (part.value == 10 || word(i) == "sha")) {
			i += part.value == 10;
			total.value += 10;
			if (word(i) == "sha" && plain(i + 1).value) {
				total.value += plain(i + 1).value;
				i += 2;
			}
		} else if (more && part.value) {
			total.value += part.value;
			total.ordinal = part.ordinal;
			i++;
			const Number rest = plain(i + 1);
			if (part.value >= 20 && word(i) == "da" && rest.value > 0 && rest.value < 10) {
				total.value += rest.value;
				i += 2;
			}
		}
	}
	total.used = total.value ? i - at : 0;
	return total;
}

const QSet<QString> &EnglishWords()
{
	/* Short words are English book names in short ("re", "co"), which local
	 * words must not be taken for. These are kept. */
	static const QSet<QString> words = {"one", "two", "six", "ten", "job", "act", "to", "and", "of", "vs", "v", "ch"};
	return words;
}

/* English words for what was said, and how many of them came from the language. */
QString ToEnglish(const QString &text, const Tongue &tongue, int *hits)
{
	/* "mẹsàn-án", "márùn-ún", "kìn-ín-ní" */
	static const QRegularExpression lengthened("(san|run|kin)-(?:an|un|in)(?:-ni)?\\b");
	static const QRegularExpression pattern("[a-z]+|[0-9]+|[:\\-\\x{2013}]");
	QStringList words;
	static const QRegularExpression ordinal("\\b([1-3])(?:st|nd|rd)\\b");
	auto it = pattern.globalMatch(Fold(text).replace(lengthened, "\\1").replace(ordinal, "\\1"));
	while (it.hasNext()) {
		words << it.next().captured();
	}

	QStringList result;
	/* Words since a book was named: only then is "three" a chapter. */
	int sinceBook = 100;
	bool lastNumber = false, lastBook = false;
	*hits = 0;
	auto put = [&](const QString &word, bool number = false) {
		result << word;
		lastNumber = number;
		lastBook = false;
	};
	auto skip = [&](int i, bool *the) {
		while (i < words.size() && tongue.filler.contains(words[i])) {
			*the |= tongue.the.contains(words[i]);
			i++;
		}
		return i;
	};
	auto isChapter = [&](int i) { return i < words.size() && tongue.chapter.contains(words[i]); };
	auto isVerse = [&](int i) { return i < words.size() && tongue.verse.contains(words[i]); };

	int i = 0;
	while (i < words.size()) {
		const QString &word = words[i];
		sinceBook++;
		if (!word[0].isLetter()) {
			put(word, word[0].isDigit());
			i++;
			continue;
		}

		/* A book, by its longest name. */
		int book = 0, used = 0;
		QString joined;
		for (int k = i; k < std::min(i + tongue.longestBook, int(words.size())); k++) {
			joined += (k > i ? " " : "") + Squeeze(words[k]);
			const auto found = tongue.books.constFind(joined);
			if (found != tongue.books.constEnd()) {
				book = *found;
				used = k - i + 1;
			}
		}
		if (book) {
			i += used;
			(*hits)++;
			const bool numberBefore = lastNumber && !result.isEmpty() && result.back().toInt() >= 1 &&
						  result.back().toInt() <= 3;
			QString name = BookName(book).toLower();
			QString which;
			if (name[0].isDigit()) {
				name = name.mid(2);
			}
			const bool several = book == 43 || BookName(book)[0].isDigit();
			if (several && !numberBefore) {
				/* "Korinti kini", "Jon nke mbu", "Yohanna ta daya" */
				bool the = false;
				const int at = skip(i, &the);
				const Number number = tongue.Read(words, at);
				bool ignored = false;
				const int next = skip(at + number.used, &ignored);
				if (number.value >= 1 && number.value <= 3 &&
				    (isChapter(next) || (book != 43 && tongue.Read(words, next).value))) {
					which = QString::number(number.value) + ' ';
					i = at + number.used;
				}
			}
			put(which + name);
			lastBook = true;
			sinceBook = 0;
			bool ignored = false;
			i = skip(i, &ignored);
			continue;
		}

		if (isChapter(i) || isVerse(i)) {
			bool the = false;
			const int at = skip(i + 1, &the);
			const Number number = tongue.Read(words, at);
			/* "Two verses" is not verse 2. */
			if (number.value && (sinceBook <= 8 || the || number.ordinal)) {
				put(isChapter(i) ? "chapter" : "verse");
				put(QString::number(number.value), true);
				(*hits)++;
				i = at + number.used;
			} else {
				put("x");
				i++;
			}
			continue;
		}

		if (tongue.from.contains(word) && sinceBook <= 8) {
			i++;
			continue;
		}
		const bool also = (tongue.kind == Tongue::Igbo && word == "na") ||
				  (tongue.kind == Tongue::Hausa && word == "da") ||
				  (tongue.kind == Tongue::Yoruba && word == "ati");
		if (lastNumber && (also || tongue.to.contains(word))) {
			bool the = false;
			int at = skip(i + 1, &the);
			if (isVerse(at)) {
				at = skip(at + 1, &the);
			}
			const Number number = tongue.Read(words, at);
			if (number.value) {
				put(also ? "and" : "to");
				put(QString::number(number.value), true);
				i = at + number.used;
				continue;
			}
		}

		const Number number = tongue.Read(words, i);
		if (number.value) {
			/* "First Corinthians" can stand before the book too. */
			const bool ahead = number.value <= 3 && i + number.used < words.size() &&
					   tongue.books.contains(Squeeze(words[i + number.used]));
			/* "Three proverbs" is not Proverbs 3. */
			const bool marked = number.ordinal || isChapter(i + number.used) || isVerse(i + number.used);
			if ((lastBook && marked) || (lastNumber && sinceBook <= 3) || ahead) {
				put(QString::number(number.value), true);
			} else {
				put("x");
			}
			i += number.used;
			continue;
		}
		put(word.size() >= 4 || EnglishWords().contains(word) ? word : QString("x"));
		i++;
	}
	return result.join(' ');
}

int Distance(const QString &a, const QString &b)
{
	std::vector<int> row(b.size() + 1);
	for (int j = 0; j <= b.size(); j++) {
		row[j] = j;
	}
	for (int i = 1; i <= a.size(); i++) {
		int before = row[0];
		row[0] = i;
		for (int j = 1; j <= b.size(); j++) {
			const int above = row[j];
			row[j] = std::min({above + 1, row[j - 1] + 1, before + (a[i - 1] != b[j - 1])});
			before = above;
		}
	}
	return row[b.size()];
}

/* Recognition spells book names by ear: "1st karentheanschapter 13v4". They
 * are only mended where a chapter or a verse follows. */
QString Mend(const QString &text)
{
	static const QRegularExpression glued("([a-z]{4,})(chapter|verse)\\b");
	static const QRegularExpression pattern("[a-z]+|[0-9]+|[:\\-\\x{2013}]");
	static const QSet<QString> chapter{"chapter", "chapters", "chepter", "chapta", "chaptar", "chap", "ch"};
	static const QSet<QString> verse{"verse", "verses", "vers", "vas", "vass", "ves", "vs", "v"};
	static const QStringList names = [] {
		QStringList list;
		for (int i = 1; i <= 66; i++) {
			const QString name = BookName(i).toLower().section(' ', -1);
			if (name.size() >= 6 && !list.contains(name)) {
				list << name;
			}
		}
		return list;
	}();
	QStringList words;
	static const QRegularExpression ordinal("\\b([1-3])(?:st|nd|rd)\\b");
	auto it = pattern.globalMatch(text.toLower().replace(ordinal, "\\1").replace(glued, "\\1 \\2"));
	while (it.hasNext()) {
		words << it.next().captured();
	}
	for (int i = 0; i + 1 < words.size(); i++) {
		const QString next = words[i + 1];
		const QString after = i + 2 < words.size() ? words[i + 2] : QString();
		if (chapter.contains(words[i]) && next[0].isDigit()) {
			words[i] = "chapter";
			continue;
		}
		if (verse.contains(words[i]) && next[0].isDigit()) {
			words[i] = "verse";
			continue;
		}
		if (words[i].size() < 6 || names.contains(words[i]) || FindBook(words[i]) ||
		    !(chapter.contains(next) || (next[0].isDigit() && (after == ":" || verse.contains(after))))) {
			continue;
		}
		/* One more than the letters that may be wrong. */
		int least = words[i].size() >= 10 ? 5 : words[i].size() >= 8 ? 3 : 2;
		QString best;
		for (const QString &name : names) {
			const int distance = Distance(words[i], name);
			if (distance < least) {
				least = distance;
				best = name;
			}
		}
		if (!best.isEmpty()) {
			words[i] = best;
		}
	}
	return words.join(' ');
}

} // namespace

std::vector<Detection> ParseSpoken(const QString &text, const QString &language, Reference *context)
{
	const Tongue *tongue = language == "yo" ? &Yoruba() : language == "ig" ? &Igbo() : language == "ha" ? &Hausa() : nullptr;
	int hits = 0;
	if (tongue) {
		return ParseReferences(Mend(ToEnglish(text, *tongue, &hits)), context);
	}
	if (language == "mixed") {
		int most = 0;
		QString best = text;
		for (const Tongue *candidate : {&Yoruba(), &Igbo(), &Hausa()}) {
			const QString english = ToEnglish(text, *candidate, &hits);
			if (hits > most) {
				most = hits;
				best = english;
			}
		}
		return ParseReferences(Mend(best), context);
	}
	return ParseReferences(Mend(text), context);
}

int SpokenStep(const QString &text)
{
	static const QRegularExpression next(
		"\\b(next verse|ese to kan|ese to tele|ese ti o kan|ese ti o tele|amaokwu ozo|amaokwu na eso|amaokwu sotere|aya ta gaba|aya mai zuwa)\\b");
	static const QRegularExpression previous(
		"\\b(previous verse|ese to saju|ese to saaju|ese ti o saju|ese ti o saaju|amaokwu gara aga|aya ta baya|aya da ta wuce)\\b");
	const QString plain = Fold(text).simplified();
	return plain.contains(next) ? 1 : plain.contains(previous) ? -1 : 0;
}

} // namespace Live
