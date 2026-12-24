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

#include "ListenPage.hpp"
#include "SpokenReferences.hpp"
#include "Account.hpp"
#include "BiblePage.hpp"
#include "Options.hpp"
#include "SongsPage.hpp"
#include "SpeechListener.hpp"

#include <OBSApp.hpp>
#include <utility/platform.hpp>
#include <qt-wrappers.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollBar>
#include <QSplitter>
#include <QStandardPaths>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "moc_ListenPage.cpp"

namespace Live {

/* Weaker matches are not worth the operator's attention. */
static constexpr float kListed = 0.5f;
static constexpr float kSureReference = 0.9f;
/* Quotations and song lines run across pauses. */
static constexpr qint64 kRecentMs = 14000;

/* Where the copies without times are kept. */
static QString CopiesFolder()
{
	return QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation) + "/LiveStudio Transcripts";
}

static constexpr int kKeyRole = Qt::UserRole + 1;
static constexpr int kKindRole = Qt::UserRole + 2;
static constexpr int kDataRole = Qt::UserRole + 3;

ListenPage::ListenPage(Presenter *presenter_, BiblePage *bible_, SongsPage *songs_, QWidget *parent)
	: QWidget(parent),
	  presenter(presenter_),
	  bible(bible_),
	  songs(songs_)
{
	config_t *config = App()->GetUserConfig();

	speech = new SpeechListener(this);
	clock.start();

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	auto *form = new QGridLayout();
	form->setColumnStretch(1, 1);
	form->setColumnStretch(3, 1);
	auto shrink = [](QComboBox *box) {
		box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
		box->setMinimumContentsLength(8);
	};
	audio = new QComboBox();
	audio->setAccessibleName(tr("Microphone or audio source"));
	language = new QComboBox();
	language->setAccessibleName(tr("Spoken language"));
	for (const SpeechLanguage &entry : SpeechListener::Languages()) {
		language->addItem(SpeechListener::tr(entry.label), QString(entry.id));
	}
	language->setCurrentIndex(
		std::max(0, language->findData(QT_UTF8(config_get_string(config, "LiveStudio", "SpeechLanguage")))));
	shrink(audio);
	shrink(language);
	form->addWidget(new QLabel(tr("Listen to")), 0, 0);
	form->addWidget(audio, 0, 1, 1, 3);
	form->addWidget(new QLabel(tr("Spoken")), 1, 0);
	form->addWidget(language, 1, 1, 1, 3);

	auto modes = [&](const char *key, const QString &label, int column) {
		auto *box = new QComboBox();
		box->addItem(tr("Ignore"));
		box->addItem(tr("Suggest, I decide"));
		box->addItem(tr("Show when sure"));
		box->setCurrentIndex(std::clamp(Options::Get().Int(key), 0, 2));
		box->setAccessibleName(label);
		connect(box, &QComboBox::activated, this, [key](int index) { Options::Get().SetInt(key, index); });
		connect(&Options::Get(), &Options::Changed, box, [box, key](const QString &changed) {
			if (changed == key) {
				box->setCurrentIndex(std::clamp(Options::Get().Int(key), 0, 2));
			}
		});
		shrink(box);
		form->addWidget(new QLabel(label), 2, column);
		form->addWidget(box, 2, column + 1);
		return box;
	};
	verseMode = modes("VerseMode", tr("Verses"), 0);
	songMode = modes("SongMode", tr("Songs"), 2);
	layout->addLayout(form);

	listen = new QPushButton(tr("Start listening"));
	listen->setObjectName("livePrimary");
	layout->addWidget(listen);
	level = new QProgressBar();
	level->setRange(0, 100);
	level->setTextVisible(false);
	level->setFixedHeight(6);
	level->setAccessibleName(tr("Sound level"));
	layout->addWidget(level);
	status = new QLabel(tr("Speech is recognised on this computer. No audio is sent anywhere."));
	status->setWordWrap(true);
	status->setProperty("class", "text-muted");
	layout->addWidget(status);

	auto *splitter = new QSplitter(Qt::Vertical);
	splitter->setChildrenCollapsible(false);
	/* Gives way before the page has to scroll. */
	splitter->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
	splitter->setMinimumHeight(240);
	auto *found = new QWidget();
	auto *foundLayout = new QVBoxLayout(found);
	foundLayout->setContentsMargins(0, 0, 0, 0);
	auto *foundHeader = new QHBoxLayout();
	auto *foundTitle = new QLabel(tr("Found"));
	foundTitle->setProperty("class", "text-title");
	auto *foundHint = new QLabel(tr("Click: ready. Double-click: show."));
	foundHint->setProperty("class", "text-muted");
	foundHeader->addWidget(foundTitle, 1);
	foundHeader->addWidget(foundHint);
	foundLayout->addLayout(foundHeader);
	detections = new QListWidget();
	detections->setAccessibleName(tr("Found verses and songs"));
	detections->setWordWrap(true);
	detections->setResizeMode(QListView::Adjust);
	detections->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	detections->setSpacing(1);
	foundLayout->addWidget(detections);
	splitter->addWidget(found);
	auto *heard = new QWidget();
	auto *heardLayout = new QVBoxLayout(heard);
	heardLayout->setContentsMargins(0, 0, 0, 0);
	auto *heardHeader = new QHBoxLayout();
	auto *keep = new QPushButton(tr("Excerpt"));
	keep->setToolTip(tr("Keeps the selected words as an excerpt, or what was said last"));
	auto *save = new QPushButton(tr("Save"));
	auto *saveMenu = new QMenu(save);
	saveMenu->addAction(tr("Without times…"), this, [this] { SaveTranscript(false); });
	saveMenu->addAction(tr("With times…"), this, [this] { SaveTranscript(true); });
	saveMenu->addAction(tr("Copy without times"), this, [this] { QGuiApplication::clipboard()->setText(shown.Plain()); });
	saveMenu->addSeparator();
	QAction *always = saveMenu->addAction(tr("Keep a copy of every transcript, without times"));
	always->setCheckable(true);
	connect(saveMenu, &QMenu::aboutToShow, always,
		[always] { always->setChecked(Options::Get().Bool("KeepTranscripts")); });
	connect(always, &QAction::triggered, this, [](bool on) { Options::Get().SetBool("KeepTranscripts", on); });
	saveMenu->addAction(tr("Open the kept copies"), this, &ListenPage::OpenCopies);
	save->setMenu(saveMenu);
	auto *clear = new QPushButton(tr("Clear"));
	auto *times = new QCheckBox(tr("Times"));
	times->setToolTip(tr("Show when each line was said"));
	times->setChecked(Options::Get().Bool("TranscriptTimes"));
	connect(times, &QCheckBox::toggled, this, [this](bool on) {
		Options::Get().SetBool("TranscriptTimes", on);
		ShowTranscript();
	});
	auto *transcriptTitle = new QLabel(tr("Transcript"));
	transcriptTitle->setProperty("class", "text-title");
	heardHeader->addWidget(transcriptTitle, 1);
	heardHeader->addWidget(times);
	heardHeader->addWidget(keep);
	heardHeader->addWidget(save);
	heardHeader->addWidget(clear);
	heardLayout->addLayout(heardHeader);
	transcript = new QPlainTextEdit();
	transcript->setReadOnly(true);
	transcript->setAccessibleName(tr("Transcript"));
	transcript->setPlaceholderText(tr("What is said appears here."));
	transcript->setMaximumBlockCount(5000);
	heardLayout->addWidget(transcript);
	splitter->addWidget(heard);
	splitter->setStretchFactor(0, 3);
	splitter->setStretchFactor(1, 2);
	layout->addWidget(splitter, 1);

	connect(listen, &QPushButton::clicked, this, &ListenPage::Toggle);
	connect(keep, &QPushButton::clicked, this, [this] {
		QString text = transcript->textCursor().selectedText();
		if (text.trimmed().isEmpty()) {
			text = shown.Empty() ? QString() : shown.Lines().back().text;
		}
		/* Without the times at the start of each line. */
		static const QRegularExpression times("(^|\\x{2029})\\[\\d\\d:\\d\\d:\\d\\d\\] ");
		text.replace(times, " ");
		if (!text.simplified().isEmpty()) {
			emit Excerpt(text.simplified());
		}
	});
	connect(clear, &QPushButton::clicked, this, [this] {
		shown.Clear();
		ShowTranscript();
	});
	/* Not for every word: a service is long. */
	copyTimer = new QTimer(this);
	copyTimer->setSingleShot(true);
	copyTimer->setInterval(10000);
	connect(copyTimer, &QTimer::timeout, this, &ListenPage::KeepCopy);
	connect(audio, &QComboBox::activated, this, [this] {
		config_set_string(App()->GetUserConfig(), "LiveStudio", "SpeechSource",
				  QT_TO_UTF8(audio->currentText()));
	});
	connect(language, &QComboBox::activated, this, [this] {
		config_set_string(App()->GetUserConfig(), "LiveStudio", "SpeechLanguage",
				  QT_TO_UTF8(language->currentData().toString()));
		if (Listening()) {
			/* Load the other model without another click. */
			Stop();
			Toggle();
		}
	});
	connect(detections, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) { Activate(item, false); });
	connect(detections, &QListWidget::itemDoubleClicked, this,
		[this](QListWidgetItem *item) { Activate(item, true); });
	connect(speech, &SpeechListener::Ready, this, [this] {
		ready = true;
		lastVoice = clock.elapsed();
	});
	connect(speech, &SpeechListener::Heard, this, &ListenPage::OnHeard);
	connect(speech, &SpeechListener::Failed, this, [this](const QString &error) {
		Stop();
		status->setText(error);
	});
	connect(&Account::Get(), &Account::Changed, this, &ListenPage::ShowPlan);
	ShowPlan();
	levelTimer = new QTimer(this);
	connect(levelTimer, &QTimer::timeout, this, &ListenPage::UpdateLevel);
	RefreshAudioSources();
}

ListenPage::~ListenPage()
{
	speech->Stop();
	KeepCopy();
}

bool ListenPage::Listening() const
{
	return speech->Running();
}

QString ListenPage::Said() const
{
	return shown.Plain().trimmed();
}

void ListenPage::RefreshAudioSources()
{
	QString wanted = audio->currentText();
	if (wanted.isEmpty()) {
		wanted = QT_UTF8(config_get_string(App()->GetUserConfig(), "LiveStudio", "SpeechSource"));
	}
	audio->clear();
	auto add = [](void *data, obs_source_t *source) {
		if (obs_source_get_output_flags(source) & OBS_SOURCE_AUDIO) {
			auto *box = static_cast<QComboBox *>(data);
			/* Microphones first: the computer's own sound is
			 * rarely what should be listened to. */
			const char *id = obs_source_get_unversioned_id(source);
			const bool microphone = strstr(id, "input_capture") && strstr(id, "output") == nullptr;
			box->insertItem(microphone ? 0 : box->count(), QT_UTF8(obs_source_get_name(source)),
					QT_UTF8(obs_source_get_uuid(source)));
		}
		return true;
	};
	obs_enum_sources(add, audio);
	audio->setCurrentIndex(audio->count() ? std::max(0, audio->findText(wanted)) : -1);
	audio->setPlaceholderText(tr("Add a microphone under Settings, Audio"));
}

/* What the plan has is said before it is asked for. */
void ListenPage::ShowPlan()
{
	const Limits allowed = Account::Get().Allowed();
	for (int i = 0; i < language->count(); i++) {
		const QString id = language->itemData(i).toString();
		QString label = SpeechListener::Label(id);
		if (!id.startsWith("en") && !allowed.nigerian) {
			label = tr("%1 (Diamond)").arg(label);
		}
		language->setItemText(i, label);
	}
	if (!Listening()) {
		listen->setText(allowed.listen ? tr("Start listening") : tr("Unlock listening with Gold"));
	}
}

void ListenPage::Toggle()
{
	if (Listening()) {
		Stop();
		return;
	}
	const Limits allowed = Account::Get().Allowed();
	const bool english = language->currentData().toString().startsWith("en");
	if (!Account::Get().Check(allowed.listen, tr("Listening for verses and songs"), "Gold", this) ||
	    !Account::Get().Check(english || allowed.nigerian, tr("Listening in Nigerian languages"), "Diamond", this)) {
		return;
	}
	RefreshAudioSources();
	OBSSourceAutoRelease source = obs_get_source_by_uuid(QT_TO_UTF8(audio->currentData().toString()));
	QString error;
	ready = false;
	if (!speech->Start(source, language->currentData().toString(), &error)) {
		status->setText(error);
		return;
	}
	recent.clear();
	spoken = spokenBefore = {};
	lineFound.clear();
	session.Clear();
	sessionFile.clear();
	copyFailed = false;
	LoadHeardBibles();
	lastVoice = clock.elapsed();
	levelTimer->start(80);
	listen->setText(tr("Stop listening"));
	audio->setEnabled(false);
	emit ListeningChanged(true);
}

QString ListenPage::SpokenLanguage() const
{
	const QString chosen = language->currentData().toString();
	return chosen.startsWith("en") ? QString("en") : chosen;
}

/* Beside the first seconds of listening, not before them. */
void ListenPage::LoadHeardBibles()
{
	static const std::pair<const char *, const char *> bibles[] = {
		{"yo", "yor.tsv"}, {"ig", "ibo.tsv"}, {"ha", "hausa.tsv"}};
	const QString spokenNow = SpokenLanguage();
	if (spokenNow == heardLanguage) {
		return;
	}
	heardLanguage = spokenNow;
	heardBibles.clear();
	for (const auto &[code, file] : bibles) {
		std::string path;
		if ((spokenNow == code || spokenNow == "mixed") &&
		    GetDataFilePath((std::string("bibles/") + file).c_str(), path)) {
			heardBibles.push_back(std::async(std::launch::async, [path = QString::fromStdString(path)] {
						      return Translation::LoadStored(path);
					      }).share());
		}
	}
}

void ListenPage::Stop()
{
	const bool was = Listening();
	speech->Stop();
	levelTimer->stop();
	level->setValue(0);
	ShowPlan();
	audio->setEnabled(true);
	if (was) {
		KeepCopy();
		status->setText(!sessionFile.isEmpty() && !copyFailed
					? tr("Stopped. A copy without times is in Documents, LiveStudio Transcripts.")
					: tr("Stopped."));
		emit ListeningChanged(false);
	}
}

void ListenPage::UpdateLevel()
{
	/* In decibels: a quiet microphone still moves the bar visibly. */
	const float peak = speech->TakeLevel();
	const float decibels = peak > 0.0f ? 20.0f * std::log10(peak) : -100.0f;
	const int value = std::clamp(int((decibels + 60.0f) / 60.0f * 100.0f), 0, 100);
	level->setValue(std::max(value, level->value() - 6));

	const qint64 now = clock.elapsed();
	if (speech->Speaking()) {
		lastVoice = now;
	}
	QString text;
	if (!ready) {
		text = tr("Loading the speech model…");
	} else if (speech->Muted()) {
		text = tr("This source is muted. Unmute it in the Audio Mixer to be heard.");
	} else if (now - lastVoice > 12000 && value == 0) {
		text = tr("No sound from this source. Check the microphone or choose another one.");
	} else if (now - lastVoice > 12000) {
		text = tr("No speech heard for a while. The microphone may be far away or very quiet.");
	} else {
		text = speech->Speaking() ? tr("Hearing speech…") : tr("Listening");
	}
	if (status->text() != text) {
		status->setText(text);
	}
}

/* Follows the end, unless the reader has scrolled back or selected words. */
void ListenPage::ShowTranscript()
{
	const bool times = Options::Get().Bool("TranscriptTimes");
	QStringList lines;
	for (const Transcript::Line &line : shown.Lines()) {
		lines << (times ? line.time.toString("[HH:mm:ss] ") : QString()) + line.text;
	}
	transcript->setPlainText(lines.join('\n'));
	transcript->moveCursor(QTextCursor::End);
	transcript->ensureCursorVisible();
}

void ListenPage::OnHeard(const QString &text, bool revises)
{
	const QDateTime time = QDateTime::currentDateTime();
	const bool replace = revises && !shown.Empty();
	const QString previous = revises && !session.Empty() ? session.Lines().back().text : QString();
	shown.Add(text, revises, time);
	session.Add(text, revises, time);
	const QString line = (Options::Get().Bool("TranscriptTimes") ? shown.Lines().back().time.toString("[HH:mm:ss] ")
								     : QString()) +
			     text;
	if (replace) {
		QTextCursor last(transcript->document()->lastBlock());
		last.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
		last.insertText(line);
		QScrollBar *bar = transcript->verticalScrollBar();
		if (!transcript->textCursor().hasSelection() && bar->maximum() - bar->value() <= 4) {
			bar->setValue(bar->maximum());
		}
	} else {
		transcript->appendPlainText(line);
	}
	if (!copyTimer->isActive()) {
		copyTimer->start();
	}

	/* What this added. Commands and songs must not count twice when their
	 * line is corrected and continued. */
	const QStringList words = text.split(' ', Qt::SkipEmptyParts);
	const QString added = words.mid(previous.split(' ', Qt::SkipEmptyParts).size()).join(' ');
	if (revises) {
		spoken = spokenBefore;
	} else {
		spokenBefore = spoken;
		lineFound.clear();
	}

	const qint64 now = clock.elapsed();
	if (revises && !recent.empty()) {
		recent.pop_back();
	}
	recent.emplace_back(now, text);
	recent.erase(std::remove_if(recent.begin(), recent.end(),
				    [&](const auto &entry) { return now - entry.first > kRecentMs; }),
		     recent.end());
	QStringList window;
	for (size_t i = recent.size() > 3 ? recent.size() - 3 : 0; i < recent.size(); i++) {
		window << recent[i].second;
	}
	const QString joined = window.join(' ');

	const Mode verses = Mode(verseMode->currentIndex()), music = Mode(songMode->currentIndex());

	const Options &options = Options::Get();
	const qint64 hold = options.Int("HoldSeconds") * 1000;
	if (options.Bool("VoiceCommands") && verses == Mode::Show &&
	    presenter->OnAir().kind == Content::Kind::Scripture) {
		if (bible->SwitchBible(added)) {
			return;
		}
		if (const int step = SpokenStep(added)) {
			presenter->Step(step);
			return;
		}
	}

	/* A song on air keeps following on its own. */
	const bool singing = presenter->OnAir().kind == Content::Kind::Song;
	if (singing) {
		songs->Follow(joined);
	}

	SongLibrary::Detection song;
	if (music != Mode::Off) {
		song = songs->Library().Detect(joined);
		for (const QString &part : {text, added}) {
			const SongLibrary::Detection alone = songs->Library().Detect(part);
			if (alone.confidence > song.confidence) {
				song = alone;
			}
		}
	}
	/* Hymns quote the Bible. Whichever fits better is offered. */
	const bool verse = verses != Mode::Off && FindVerses(text, added, singing ? 2.0f : std::max(kListed, song.confidence));
	if (verse || song.confidence < kListed) {
		return;
	}
	const Song *entry = songs->Library().Find(song.id);
	const bool already = singing && presenter->OnAir().label.startsWith(entry->title + " · ");
	if (already) {
		return;
	}
	const bool show = music == Mode::Show && song.confidence >= options.Int("SongSure") / 100.0f &&
			  now - lastAutomatic > hold;
	const QString key = "song:" + song.id;
	auto *item = new QListWidgetItem(tr("♪ %1  (%2% match)\n%3")
						 .arg(entry->title)
						 .arg(int(song.confidence * 100))
						 .arg(entry->sections[song.section].text.section('\n', 0, 1)));
	item->setData(kKeyRole, key);
	item->setData(kKindRole, int(Content::Kind::Song));
	item->setData(kDataRole, QVariantList{song.id, song.section});
	for (int i = 0; i < detections->count(); i++) {
		if (detections->item(i)->data(kKeyRole).toString() == key) {
			delete detections->takeItem(i);
			break;
		}
	}
	detections->insertItem(0, item);
	emit Detected();
	if (show) {
		lastAutomatic = now;
		Activate(item, true);
	}
}

bool ListenPage::FindVerses(const QString &text, const QString &added, float atLeast)
{
	const Translation *translation = bible->Text();
	if (!translation) {
		return false;
	}
	std::vector<Detection> found = ParseSpoken(text, SpokenLanguage(), &spoken);
	if (found.empty()) {
		const QString before = recent.size() > 1 ? recent[recent.size() - 2].second + ' ' : QString();
		/* A quotation is found in the Bible of the language it was said in,
		 * and shown in the one that was chosen. */
		std::vector<const Translation *> texts{translation};
		for (const auto &loading : heardBibles) {
			if (loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready && loading.get()) {
				texts.push_back(loading.get().get());
			}
		}
		for (const Translation *searched : texts) {
			for (const QString &words : {before + text, text, added}) {
				std::vector<Detection> match = searched->Search(words, 1);
				if (!match.empty() && (found.empty() || match[0].confidence > found[0].confidence)) {
					found = match;
				}
			}
		}
	}
	const qint64 now = clock.elapsed();
	const float sureWords = Options::Get().Int("VerseSure") / 100.0f;
	const qint64 hold = Options::Get().Int("HoldSeconds") * 1000;
	bool any = false;
	QSet<QString> still;
	for (const Detection &detection : found) {
		if (detection.direct) {
			still.insert("verse:" + detection.reference.Text());
		}
	}
	/* Misheard at first: "Romans 8:2" that became "Romans 8:28". */
	for (int i = detections->count() - 1; i >= 0; i--) {
		const QString key = detections->item(i)->data(kKeyRole).toString();
		if (lineFound.contains(key) && detections->item(i)->text().contains(tr("(spoken)")) && !still.contains(key) &&
		    !detections->item(i)->isSelected()) {
			delete detections->takeItem(i);
		}
	}
	for (const Detection &detection : found) {
		const float needed = detection.direct ? kListed : atLeast;
		const QString passage = translation->Passage(detection.reference);
		if (detection.confidence < needed || passage.isEmpty()) {
			continue;
		}
		any = true;
		const Reference &r = detection.reference;
		const QString key = "verse:" + r.Text();
		if (lineFound.contains(key)) {
			continue;
		}
		lineFound.insert(key);
		if (!detections->count() || detections->item(0)->data(kKeyRole).toString() != key) {
			auto *item = new QListWidgetItem(
				(detection.direct ? tr("%1  (spoken)").arg(r.Text())
						  : tr("%1  (%2% match)").arg(r.Text()).arg(int(detection.confidence * 100))) +
				"\n" + passage);
			item->setData(kKeyRole, key);
			item->setData(kKindRole, int(Content::Kind::Scripture));
			item->setData(kDataRole, QVariantList{r.book, r.chapter, r.verse, r.lastVerse});
			detections->insertItem(0, item);
			while (detections->count() > 50) {
				delete detections->takeItem(detections->count() - 1);
			}
			emit Detected();
		}
		const bool sure = detection.confidence >= (detection.direct ? kSureReference : sureWords);
		const bool settled = detection.direct || now - lastAutomatic > hold;
		if (Mode(verseMode->currentIndex()) == Mode::Show && sure && settled &&
		    presenter->OnAir().label != r.Text()) {
			lastAutomatic = now;
			presenter->Show(bible->Passage(r));
		}
	}
	return any;
}

void ListenPage::Activate(QListWidgetItem *item, bool show)
{
	const QVariantList data = item->data(kDataRole).toList();
	Content content;
	if (item->data(kKindRole).toInt() == int(Content::Kind::Song)) {
		content = songs->Section(data[0].toString(), data[1].toInt());
	} else {
		content = bible->Passage({data[0].toInt(), data[1].toInt(), data[2].toInt(), data[3].toInt()});
	}
	if (show) {
		presenter->Show(content);
	} else if (content.Valid()) {
		presenter->Stage(content);
	}
}

static bool WriteText(const QString &path, const QString &text, QString *error)
{
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0 || !file.commit()) {
		*error = file.errorString();
		return false;
	}
	return true;
}

void ListenPage::SaveTranscript(bool times)
{
	if (shown.Empty()) {
		status->setText(tr("There is nothing to save yet."));
		return;
	}
	const QString name = "Transcript " + shown.Lines().front().time.toString("yyyy-MM-dd HH-mm") + ".txt";
	const QString path = QFileDialog::getSaveFileName(this, tr("Save transcript"), name, tr("Text (*.txt *.md)"));
	QString error;
	if (!path.isEmpty() && !WriteText(path, times ? shown.Timed() : shown.Plain(), &error)) {
		QMessageBox::warning(this, tr("Save transcript"), error);
	}
}

void ListenPage::KeepCopy()
{
	copyTimer->stop();
	if (session.Empty() || !Options::Get().Bool("KeepTranscripts")) {
		return;
	}
	if (sessionFile.isEmpty()) {
		QDir().mkpath(CopiesFolder());
		const QString base = CopiesFolder() + "/Transcript " +
				     session.Lines().front().time.toString("yyyy-MM-dd HH-mm");
		sessionFile = base + ".txt";
		for (int i = 2; QFileInfo::exists(sessionFile); i++) {
			sessionFile = base + QString(" (%1).txt").arg(i);
		}
	}
	QString error;
	copyFailed = !WriteText(sessionFile, session.Plain(), &error);
	if (copyFailed) {
		blog(LOG_WARNING, "[Live] The transcript copy could not be saved: %s", QT_TO_UTF8(error));
	}
}

void ListenPage::OpenCopies()
{
	QDir().mkpath(CopiesFolder());
	QDesktopServices::openUrl(QUrl::fromLocalFile(CopiesFolder()));
}

} // namespace Live
