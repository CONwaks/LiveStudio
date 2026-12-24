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

/* Uses made-up sentences, not Bible text. */
#include <live/ScriptureLibrary.hpp>
#include <live/SpokenReferences.hpp>

#include <QFile>
#include <QDir>
#include <QTemporaryDir>

#include <cstdio>

using namespace Live;

static int failures = 0;
static void Check(bool ok, const char *what)
{
	if (!ok) {
		failures++;
	}
	std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
}

static void Parses(const char *text, const char *expected)
{
	QStringList found;
	for (const Detection &detection : ParseReferences(text)) {
		found << detection.reference.Text();
	}
	bool ok = found.join("; ") == expected;
	Check(ok, text);
	if (!ok) {
		std::printf("        got \"%s\", expected \"%s\"\n", qPrintable(found.join("; ")), expected);
	}
}

static void Says(const char *language, const char *text, const char *expected)
{
	QStringList found;
	for (const Detection &detection : ParseSpoken(QString::fromUtf8(text), language)) {
		found << detection.reference.Text();
	}
	const bool ok = found.join("; ") == expected;
	Check(ok, qPrintable(QString(language) + ": " + QString::fromUtf8(text)));
	if (!ok) {
		std::printf("        got \"%s\", expected \"%s\"\n", qPrintable(found.join("; ")), expected);
	}
}

static std::shared_ptr<Translation> ImportText(const QTemporaryDir &dir, const char *name, const QByteArray &data)
{
	QFile file(dir.filePath(name));
	(void)file.open(QIODevice::WriteOnly);
	file.write(data);
	file.close();
	QString error;
	return Translation::Import(file.fileName(), &error);
}

int main()
{
	Parses("John 3:16", "John 3:16");
	Parses("matt 5:9-11", "Matthew 5:9-11");
	Parses("1 cor 13:4", "1 Corinthians 13:4");
	Parses("1st John 4:8", "1 John 4:8");
	Parses("first john chapter four verse eight", "1 John 4:8");
	Parses("turn to Romans chapter eight verse twenty eight", "Romans 8:28");
	Parses("Psalm one hundred and nineteen verse one hundred and five", "Psalms 119:105");
	Parses("Isaiah 40 verses 30 to 31", "Isaiah 40:30-31");
	Parses("Song of Solomon 2:4", "Song of Solomon 2:4");
	Parses("John 3:16 and Acts 2:38", "John 3:16; Acts 2:38");
	Parses("Genesis 1", "Genesis 1");
	/* Everyday speech must not be mistaken for a reference. */
	Parses("please mark the date and do your job", "");
	Parses("she acts like john would", "");
	Parses("there were numbers of people, about 30 of them", "");

	Says("yo", "Ẹ jẹ́ ká ṣí Bíbélì wa sí Jòhánù orí kẹta ẹsẹ kẹrìndínlógún", "John 3:16");
	Says("yo", "Johanu ori keta ese kerin din logun", "John 3:16");
	Says("yo", "Jòhánù orí kẹta, ẹsẹ ìkẹrìndínlógún", "John 3:16");
	Says("yo", "Orin Dáfídì orí kẹtàlélógún ẹsẹ kìíní", "Psalms 23:1");
	Says("yo", "Sáàmù mọ́kànlélọ́gọ́fà ẹsẹ kìn-ín-ní", "Psalms 121:1");
	Says("yo", "Kọ́ríńtì kìíní orí kẹtàlá ẹsẹ kẹrin dé ẹsẹ keje", "1 Corinthians 13:4-7");
	Says("yo", "1 Korinti 13:4", "1 Corinthians 13:4");
	Says("yo", "Romu ori kejo ese kejidinlogbon", "Romans 8:28");
	Says("yo", "Iṣe àwọn Aposteli orí kejì ẹsẹ kejìdínlógójì", "Acts 2:38");
	Says("yo", "Aisaya ori ogoji ese okanlelogbon", "Isaiah 40:31");
	Says("yo", "Filipi ori kerin ese ketala", "Philippians 4:13");
	Says("yo", "John chapter three verse sixteen", "John 3:16");
	Says("yo", "o ni ese meji ati oju meji", "");
	Says("yo", "eje Jesu ni o gba wa la", "");
	Says("yo", "owe kan so pe", "");
	Says("ig", "Jọn isi nke atọ amaokwu nke iri na isii", "John 3:16");
	Says("ig", "Abụ Ọma isi iri abụọ na atọ amaokwu mbụ", "Psalms 23:1");
	Says("ig", "Ndị Rom isi asatọ amaokwu iri abụọ na asatọ", "Romans 8:28");
	Says("ig", "Kọrint nke mbụ isi iri na atọ amaokwu anọ ruo asaa", "1 Corinthians 13:4-7");
	Says("ig", "Matiu isi isii amaokwu itoolu", "Matthew 6:9");
	Says("ig", "Abụ Ọma otu narị na iri na itoolu amaokwu otu narị na ise", "Psalms 119:105");
	Says("ig", "Ọrụ Ndị Ozi isi abụọ amaokwu iri atọ na asatọ", "Acts 2:38");
	Says("ig", "ilu ato", "");
	Says("ig", "mmadu ato biara na ulo", "");
	Says("ha", "Yohanna sura ta uku aya ta goma sha shida", "John 3:16");
	Says("ha", "Yohanna uku aya sha shida", "John 3:16");
	Says("ha", "Zabura sura ashirin da uku aya ta ɗaya", "Psalms 23:1");
	Says("ha", "Romawa sura ta takwas aya ta ashirin da takwas", "Romans 8:28");
	Says("ha", "Korintiyawa ta farko sura goma sha uku aya huɗu zuwa bakwai", "1 Corinthians 13:4-7");
	Says("ha", "Zabura ɗari da sha tara aya ɗari da biyar", "Psalms 119:105");
	Says("ha", "Ishaya sura arba'in aya talatin da ɗaya", "Isaiah 40:31");
	Says("ha", "Ru'ya ta Yohanna sura ta uku aya ta ashirin", "Revelation 3:20");
	Says("ha", "yara biyu suka zo gida", "");
	Says("mixed", "Johanu ori keta ese kerindinlogun", "John 3:16");
	Says("mixed", "Yohanna sura ta uku aya ta goma sha shida", "John 3:16");
	Says("mixed", "Jọn isi nke atọ amaokwu nke iri na isii", "John 3:16");
	Says("mixed", "turn to Romans chapter eight verse twenty eight", "Romans 8:28");
	Says("mixed", "please mark the date and do your job", "");
	Says("en", "now turn with me to 1st karentheanschapter 13v4", "1 Corinthians 13:4");
	Says("mixed", "now turn with me to 1st carentheans 13.v4", "1 Corinthians 13:4");
	Says("yo", "now turn with me to 1st corinthians chepter 13v4", "1 Corinthians 13:4");
	Says("en", "please open your bables to the book of romans, ch. 8", "Romans 8");
	Says("en", "members 30 of them came, verse by verse", "");
	Says("en", "Turn to Philippines chapter four verse thirteen", "Philippians 4:13");
	Says("en", "John 3:16", "John 3:16");
	Reference local;
	ParseSpoken("Luku ori keji", "yo", &local);
	auto after = ParseSpoken(QString::fromUtf8("ẹ wo ẹsẹ kọkànlá"), "yo", &local);
	Check(after.size() == 1 && after[0].reference.Text() == "Luke 2:11", "a Yoruba verse continues the last passage");
	Check(ParseSpoken("ese meji lo ku", "yo", &local).empty(), "two verses are not verse 2");
	Check(SpokenStep(QString::fromUtf8("ẹsẹ tó kàn")) == 1 && SpokenStep("aya ta baya") == -1 &&
		      SpokenStep("next verse please") == 1 && SpokenStep("hello") == 0,
	      "next and previous verse");

	Reference context;
	ParseReferences("Luke chapter 2", &context);
	auto next = ParseReferences("look at verse 11", &context);
	Check(next.size() == 1 && next[0].reference.Text() == "Luke 2:11", "a verse alone continues the last passage");
	Check(ParseReferences("the next verse 5").empty(), "a verse alone means nothing without a passage");
	Check(FindBook("II Kings") == 12 && FindBook("Revelation") == 66 && !FindBook("Nonsense"), "book names");

	QTemporaryDir dir;
	auto json = ImportText(dir, "a.json",
			       R"({"books":[{"name":"Genesis","chapters":[{"chapter":1,"verses":[
			       {"verse":1,"text":"The orange tractor waited beside the quiet harbour."},
			       {"verse":2,"text":"Seven lanterns guided every sailor towards the market."}]},
			       {"chapter":2,"verses":[{"verse":1,"text":"A baker carried warm bread across the bridge."}]}]}]})");
	auto csv = ImportText(dir, "b.csv", "Book,Chapter,Verse,Text\nI John,1,1,\"Sample, with a comma\"\n");
	auto plain = ImportText(dir, "c.txt", "2 Samuel 3:4 Plain sample line\n");
	auto osis = ImportText(dir, "d.xml",
			       "<osis><verse osisID=\"1John.1.2\">Sample <note>skip</note>words</verse></osis>");
	auto milestone = ImportText(dir, "e.xml",
				    "<osis><verse sID=\"x\" osisID=\"Gen.1.1\"/>Mile text<verse eID=\"x\"/></osis>");
	auto zefania = ImportText(dir, "f.xml",
				  "<XMLBIBLE><BIBLEBOOK bnumber=\"66\"><CHAPTER cnumber=\"1\"><VERS vnumber=\"3\">"
				  "Zef sample</VERS></CHAPTER></BIBLEBOOK></XMLBIBLE>");
	Check(json && json->VerseCount() == 3, "JSON import");
	Check(csv && csv->Passage({62, 1, 1, 0}) == "Sample, with a comma", "CSV import");
	Check(plain && plain->Passage({10, 3, 4, 0}) == "Plain sample line", "text import");
	Check(osis && osis->Passage({62, 1, 2, 0}) == "Sample words", "OSIS import skips notes");
	Check(milestone && milestone->Passage({1, 1, 1, 0}) == "Mile text", "OSIS milestone import");
	Check(zefania && zefania->Passage({66, 1, 3, 0}) == "Zef sample", "Zefania import");
	Check(!ImportText(dir, "g.txt", "not a bible"), "a file without verses is rejected");

	if (json) {
		Reference position{1, 1, 2, 0};
		Check(json->Step(position, 1) && position.Text() == "Genesis 2:1", "next verse crosses chapters");
		Check(!json->Step(position, 1), "next verse stops at the end");
		auto match = json->Search("seven lanterns guiding sailors to the market", 3);
		Check(!match.empty() && match[0].reference.Text() == "Genesis 1:2", "finds inexact wording");
		Check(json->Search("zebra", 3).empty(), "one word is not a quotation");
		QString path = dir.filePath("stored.tsv");
		Check(json->Store(path), "store");
		auto loaded = Translation::LoadStored(path);
		Check(loaded && loaded->VerseCount() == 3 && loaded->Passage({1, 1, 1, 0}) == json->Passage({1, 1, 1, 0}),
		      "stored copy is identical");
	}
	for (const QFileInfo &file : QDir(BIBLES).entryInfoList({"*.tsv"})) {
		auto bible = Translation::LoadStored(file.filePath(), false);
		const std::string label = file.fileName().toStdString();
		Check(bible && bible->VerseCount() > 7000 && !bible->Passage({43, 3, 16, 0}).isEmpty() &&
			      bible->LastVerse(66, 22) == 21 && bible->LastVerse(66, 23) == 0,
		      label.c_str());
	}
	std::printf("\n%d failure(s)\n", failures);
	return failures ? 1 : 0;
}
