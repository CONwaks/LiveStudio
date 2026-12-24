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

#include <live/PhraseIndex.hpp>
#include <live/PhraseSplitter.hpp>
#include <live/ServiceTimer.hpp>
#include <live/SongLibrary.hpp>
#include <live/Transcript.hpp>

#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>

#include <cmath>
#include <cstdio>
#include <random>

using namespace Live;

static int failures = 0;

static void Check(bool ok, const char *name)
{
	std::printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
	failures += !ok;
}

static QString Write(const QTemporaryDir &dir, const char *name, const QByteArray &data)
{
	QFile file(dir.filePath(name));
	if (file.open(QIODevice::WriteOnly)) {
		file.write(data);
	}
	return file.fileName();
}

static void TestTimer()
{
	ServiceTimer timer;
	qint64 now = 0;
	int day = 9 * 3600;
	timer.clock = [&] { return now; };
	timer.secondOfDay = [&] { return day; };
	auto pass = [&](int seconds) {
		now += seconds * 1000;
		day += seconds;
		timer.Tick();
	};

	TimerPart sermon{"Sermon", 120, 60}, choir{"Choir", 30, 10, TimerPart::End::NextPart},
		notice{"Notices", 20, 5, TimerPart::End::TimeUp}, up{"Open", 0};
	up.countUp = true;
	timer.SetParts({choir, sermon, notice, up});
	timer.Start(1);
	Check(timer.Running() && timer.Text() == "2:00", "timer starts at its full length");
	pass(30);
	Check(timer.Seconds() == 90 && timer.State() == ServiceTimer::Phase::Normal, "timer counts down");
	pass(31);
	Check(timer.State() == ServiceTimer::Phase::Warning, "warning colour near the end");
	timer.Pause();
	pass(300);
	Check(timer.Seconds() == 59, "pause holds the time");
	timer.Resume();
	timer.AddSeconds(60);
	Check(timer.Seconds() == 119, "a minute can be added while running");
	timer.AddSeconds(-60);
	pass(70);
	Check(timer.State() == ServiceTimer::Phase::Over && timer.Seconds() == -11, "counts over after zero");
	Check(timer.Text().contains("0:11"), "time over is shown");
	timer.Reset();
	Check(!timer.Running() && timer.Seconds() == 120, "reset goes back to the full length");

	timer.Start(0);
	pass(31);
	Check(timer.Current() == 1 && timer.Running(), "next part starts by itself");
	timer.Start(2);
	pass(25);
	Check(timer.State() == ServiceTimer::Phase::Over && !timer.Text().contains("0:05"), "shows time up, not a count");
	timer.Start(3);
	pass(75);
	Check(timer.Seconds() == 75 && timer.State() == ServiceTimer::Phase::Normal, "counts up");
	timer.Previous();
	Check(timer.Current() == 2, "previous part");

	day = 9 * 3600;
	TimerPart until{"Start of service"};
	until.until = "09:10";
	timer.SetParts({until});
	timer.Start(0);
	Check(timer.Seconds() == 600, "counts down to a time of day");
	timer.SetParts({});
	timer.Next();
	timer.Resume();
	timer.Tick();
	Check(true, "an empty list is harmless");

	const auto parts = ServiceTimer::ParseList(
		"Worship 20\nSermon - 45 min\n9:30 Announcements (5 minutes)\n\nChoir 1h 10m\n2. Prayer: 7 mins");
	Check(parts.size() == 5, "pasted list has every line");
	if (parts.size() == 5) {
		Check(parts[0].name == "Worship" && parts[0].seconds == 1200, "plain number is minutes");
		Check(parts[1].name == "Sermon" && parts[1].seconds == 2700, "dash before the length");
		Check(parts[2].name == "Announcements" && parts[2].seconds == 300, "clock time is not the length");
		Check(parts[3].name == "Choir" && parts[3].seconds == 4200, "hours and minutes");
		Check(parts[4].name == "Prayer" && parts[4].seconds == 420, "numbered line");
	}
}

static void TestImport()
{
	QTemporaryDir dir;
	QString error;
	auto one = [&](const char *name, const QByteArray &data) {
		auto songs = SongLibrary::Import(Write(dir, name, data), &error);
		return songs.empty() ? Song() : songs[0];
	};
	const Song lyrics = one("a.xml", R"(<?xml version="1.0"?><song xmlns="http://openlyrics.info/namespace/2009/song">
<properties><titles><title>Sample Song</title></titles><authors><author>A Writer</author></authors></properties>
<lyrics><verse name="v1"><lines>First line here<br/>Second line here</lines></verse>
<verse name="c"><lines>Chorus line</lines></verse></lyrics></song>)");
	Check(lyrics.title == "Sample Song" && lyrics.author == "A Writer" && lyrics.sections.size() == 2 &&
		      lyrics.sections[0].text == "First line here\nSecond line here",
	      "OpenLyrics import");
	const Song open = one("b", "<song><title>Open One</title><author>B</author><lyrics>[V1]\n.G  C\n Words of one\n[C]\n"
				   " The chorus</lyrics></song>");
	Check(open.title == "Open One" && open.sections.size() == 2 && open.sections[0].text == "Words of one",
	      "OpenSong import leaves out chords");
	const Song chord = one("c.cho", "{title: Chord One}\n{artist: C}\n[G]Words with [C]chords\n\n{soc}\nSing it\n{eoc}\n");
	Check(chord.title == "Chord One" && chord.sections.size() == 2 && chord.sections[0].text == "Words with chords",
	      "ChordPro import leaves out chords");
	const Song plain = one("Plain Song.txt", "Verse 1\nLine a\nLine b\n\nChorus\nLine c\n");
	Check(plain.sections.size() == 2 && plain.sections[1].name.startsWith("Chorus"), "text import");
	Check(SongLibrary::Import(dir.filePath("missing.xml"), &error).empty() && !error.isEmpty(),
	      "a missing file gives an error");
	const auto again = Song::ParseText(lyrics.Text());
	Check(again.size() == 2 && again[0].text == lyrics.sections[0].text, "editing keeps the words");
}

/* Words as they come from the clipboard. The lines are made up. */
static void TestPaste()
{
	auto names = [](const char *text) {
		QStringList list;
		for (const SongSection &section : Song::ParseText(QString::fromUtf8(text))) {
			list << section.name + "=" + QString(section.text).replace('\n', '/');
		}
		return list.join('|');
	};
	auto is = [&](const char *text, const char *expected) {
		const QString got = names(text);
		Check(got == QString::fromUtf8(expected), QString("pasted: %1").arg(got).toUtf8().constData());
	};
	is("(Verse 1)\r\nRed door\r\nBlue door\r\n\r\n(Chorus)\r\nOpen wide", "Verse 1=Red door/Blue door|Chorus=Open wide");
	is("Verse One:\nRed\nChorus (2x)\nBlue\nBRIDGE x3\nGreen", "Verse One=Red|Chorus=Blue|BRIDGE=Green");
	is("Chorus: x2\nBlue\n[Verse 2]\nRed", "Chorus=Blue|Verse 2=Red");
	is("Red\n\nBlue\n\n\nGreen\n\nGrey\n", "Verse 1=Red/Blue|Verse 2=Green/Grey");
	is("Red\n\nBlue\n\nGreen\n\nGrey", "Verse 1=Red|Verse 2=Blue|Verse 3=Green|Verse 4=Grey");
	is("Red\xC2\xA0" "door\n\xE2\x80\x8B\nBlue", "Verse 1=Red door|Verse 2=Blue");
	is("Call me home\nEnding my sorrow\nChorus of angels", "Verse 1=Call me home/Ending my sorrow/Chorus of angels");
}

static void TestLibrary()
{
	QTemporaryDir dir;
	SongLibrary library;
	library.Load(SONGS, dir.path());
	Check(library.Songs().size() > 300, "bundled library loads");
	auto top = [&](const char *text, const char *language = "") {
		const QStringList ids = library.Search(QString::fromUtf8(text), language, 5);
		const Song *song = ids.isEmpty() ? nullptr : library.Find(ids[0]);
		return song ? song->title : QString();
	};
	Check(top("amazing grace").startsWith("Amazing Grace"), "finds a title");
	Check(top("way maker") == "Way Maker", "finds a title-only song");
	Check(top("saved a wretch like me").startsWith("Amazing Grace"), "finds a line");
	Check(library.Search("", "Yoruba", 0).size() >= 15, "language filter");

	Song mine;
	mine.title = "Orin Tuntun";
	mine.language = "Yoruba";
	mine.sections = Song::ParseText(QString::fromUtf8("[Verse 1]\nIlé wa kún fún ayọ̀ lónìí\nÀwọn ọmọ ń ṣeré ní ìta"));
	QString error;
	Check(library.Save(mine, &error) && !mine.id.isEmpty(), "saves a song");
	auto detected = library.Detect("ile wa kun fun ayo loni awon omo n sere ni ita");
	Check(detected.id == mine.id, "Yoruba is recognised without tone marks");
	SongLibrary second;
	second.Load(SONGS, dir.path());
	Check(second.Find(mine.id) && second.Find(mine.id)->title == mine.title, "own songs are kept");
	Check(second.Delete(mine.id) && !second.Find(mine.id), "own songs can be deleted");

	/* Every bundled hymn should be recognised from two of its own lines. */
	int tried = 0, right = 0, wrongSong = 0;
	QElapsedTimer clock;
	clock.start();
	for (const Song &song : library.Songs()) {
		if (song.sections.empty() || song.id == mine.id) {
			continue;
		}
		const QString heard = song.sections[0].text.section('\n', 0, 2);
		const auto found = library.Detect(heard);
		tried++;
		if (found.id == song.id) {
			right++;
		} else if (found.confidence >= 0.68f && library.Find(found.id)->title != song.title) {
			wrongSong++;
			std::printf("      %s heard as %s (%.2f)\n", qPrintable(song.title),
				    qPrintable(library.Find(found.id)->title), found.confidence);
		}
	}
	std::printf("      %d of %d hymns recognised, %d shown wrongly, %.1f ms each\n", right, tried, wrongSong,
		    double(clock.elapsed()) / tried);
	Check(right >= tried * 95 / 100, "hymns are recognised from their first lines");
	Check(wrongSong <= tried / 100, "hardly any would be shown wrongly");
	for (const char *talk : {"good morning everyone and welcome to our service today please find a seat",
				 "we will have a meeting on thursday at six in the evening for all the workers",
				 "turn to your neighbour and say neighbour it is good to see you this morning"}) {
		Check(library.Detect(talk).confidence < 0.5f, "ordinary talk is not a song");
	}

	const QString id = library.Search("amazing grace", "", 1).value(0);
	const Song *grace = library.Find(id);
	const auto slides = SongLibrary::Slides(*grace, 2);
	bool fits = !slides.empty();
	for (const SongSlide &slide : slides) {
		fits &= slide.text.count('\n') < 2;
	}
	Check(fits, "slides keep to the number of lines");
	Check(slides.size() > 3 && SongLibrary::Follow(slides, slides[2].text, 1) == 2, "follows to the next slide");
	Check(SongLibrary::Follow(slides, "completely different words about lunch", 1) != 0, "does not jump on other words");
	Check(SongLibrary::AtEnd(slides[0], slides[0].text), "notices the end of a slide");
	Check(!SongLibrary::AtEnd(slides[0], slides[0].text.section(' ', 0, 3)), "waits before the end of a slide");
}

static void TestSpeech()
{
	Check(TidyTranscript(", he called . Now turn !") == "he called. Now turn!", "loose marks join their words");
	Check(TidyTranscript("[Music] Thank you").trimmed() == "" || !TidyTranscript("[Music] hello all").contains('['),
	      "sound notes are removed");
	Check(TidyTranscript("S not S not S not S not S not S not S not S not").size() < 20, "stuck repeats are cut");
	Check(TidyTranscript("Holy, holy, holy, Lord God Almighty").contains("holy, holy", Qt::CaseInsensitive),
	      "real repeats stay");

	/* Bursts of sound with pauses, at several volumes and noise levels. */
	std::mt19937 random(1);
	for (auto [gain, noise] : {std::pair{0.5f, 0.0f}, {0.01f, 0.0003f}, {0.2f, 0.02f}}) {
		std::normal_distribution<float> hiss(0.0f, noise > 0 ? noise : 1e-6f);
		PhraseSplitter splitter;
		std::vector<float> audio;
		for (int second = 0; second < 16; second++) {
			for (int i = 0; i < 16000; i++) {
				const bool talking = second % 4 == 1 || second % 4 == 2;
				const float t = float(i) / 16000.0f;
				audio.push_back((talking ? gain * std::sin(1400.0f * t) * (0.6f + 0.4f * std::sin(25.0f * t))
							 : 0.0f) +
						hiss(random));
			}
		}
		int phrases = 0;
		std::vector<float> phrase;
		for (size_t i = 0; i < audio.size(); i += 480) {
			splitter.Push(&audio[i], std::min<size_t>(480, audio.size() - i));
			while (splitter.Take(phrase)) {
				phrases++;
			}
		}
		std::printf("      volume %.2f noise %.4f: %d phrases\n", gain, noise, phrases);
		Check(phrases == 4, "each sentence is one phrase");
	}
}

static void TestTranscript()
{
	const QDateTime start(QDate(2026, 1, 4), QTime(9, 0));
	Transcript transcript;
	Check(transcript.Empty() && transcript.Plain().isEmpty(), "an empty transcript has no text");
	transcript.Add("Good mourning.", false, start);
	transcript.Add("Good morning. Please sit.", true, start.addSecs(4));
	transcript.Add("We begin.", false, start.addSecs(10));
	Check(transcript.Lines().size() == 2 && transcript.Lines()[0].time == start, "a correction replaces its line");
	Check(transcript.Plain() == "Good morning. Please sit. We begin.\n", "copy without times");
	Check(transcript.Timed() == "[09:00:00] Good morning. Please sit.\n[09:00:10] We begin.\n", "copy with times");
	transcript.Add("After the song.", false, start.addSecs(200));
	Check(transcript.Plain().endsWith("We begin.\n\nAfter the song.\n"), "a silence starts a paragraph");
	Transcript lengthy;
	for (int i = 0; i < 60; i++) {
		lengthy.Add("This sentence has a number of words.", false, start.addSecs(i * 5));
	}
	const QStringList paragraphs = lengthy.Plain().split("\n\n");
	Check(paragraphs.size() > 2 && paragraphs[0].endsWith('.'), "long speech is cut into paragraphs at sentences");
	Check(!lengthy.Plain().contains(':'), "no times are left");
	Transcript late;
	late.Add("Joined late.", true, start);
	Check(late.Lines().size() == 1, "a correction with nothing before it is a line");
}

/* Recognition that is slower than speech must catch up without losing any. */
static void TestWaiting()
{
	PhraseSplitter splitter;
	std::vector<float> sound;
	auto add = [&](double seconds, float loud) {
		for (int i = 0; i < int(seconds * PhraseSplitter::kRate); i++) {
			sound.push_back(loud * std::sin(float(i) * 0.12f));
		}
	};
	add(1, 0);
	for (int i = 0; i < 9; i++) {
		add(2, 0.2f);
		add(0.7, 0);
	}
	splitter.Push(sound.data(), sound.size());
	double total = 0;
	int handed = 0;
	bool fits = true;
	std::vector<float> phrase;
	while (splitter.Take(phrase)) {
		handed++;
		total += double(phrase.size()) / PhraseSplitter::kRate;
		fits &= phrase.size() <= PhraseSplitter::kLongestTogether;
	}
	Check(total >= 18.0, "nothing is lost while recognition is behind");
	Check(handed <= 3 && fits, "waiting phrases are handed out together");
}

int main()
{
	TestTranscript();
	TestWaiting();
	TestTimer();
	TestImport();
	TestPaste();
	TestLibrary();
	TestSpeech();
	std::printf("\n%d failure(s)\n", failures);
	return failures ? 1 : 0;
}
