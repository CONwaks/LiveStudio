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

#include "SongsPage.hpp"
#include "Options.hpp"
#include "ScriptureSource.hpp"
#include "Widgets.hpp"

#include <OBSApp.hpp>
#include <qt-wrappers.hpp>
#include <utility/platform.hpp>

#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

#include <algorithm>

#include "moc_SongsPage.cpp"

namespace Live {

static const char *kSongLanguages[] = {"English", "Yoruba", "Igbo", "Hausa", "Pidgin", "Urhobo"};

SongsPage::SongsPage(Presenter *presenter_, QWidget *parent) : QWidget(parent), presenter(presenter_)
{
	Options &options = Options::Get();

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	search = new QLineEdit();
	search->setObjectName("liveSearch");
	search->setPlaceholderText(tr("Title, writer or a line from the song"));
	search->setAccessibleName(tr("Find a song"));
	search->setClearButtonEnabled(true);
	layout->addWidget(search);

	auto *top = new QHBoxLayout();
	language = new QComboBox();
	language->setAccessibleName(tr("Song language"));
	language->addItem(tr("All languages"), QString());
	for (const char *name : kSongLanguages) {
		language->addItem(tr(name), QString(name));
	}
	auto *create = new QPushButton(tr("New song…"));
	auto *import = new QPushButton(tr("Import…"));
	import->setToolTip(tr("OpenLyrics, OpenSong, ChordPro or text files"));
	top->addWidget(language, 1);
	top->addWidget(create);
	auto *hymnary = new QPushButton(tr("Hymnary…"));
	hymnary->setToolTip(tr("Look up the hymn typed above on Hymnary.org, in your browser"));
	top->addWidget(import);
	top->addWidget(hymnary);
	layout->addLayout(top);

	auto *splitter = new QSplitter(Qt::Vertical);
	splitter->setChildrenCollapsible(false);
	songs = new QListWidget();
	songs->setAccessibleName(tr("Songs"));
	songs->setUniformItemSizes(true);
	splitter->addWidget(songs);

	auto *detail = new QWidget();
	auto *detailLayout = new QVBoxLayout(detail);
	detailLayout->setContentsMargins(0, 4, 0, 0);
	auto *header = new QHBoxLayout();
	title = new QLabel(tr("Choose a song"));
	title->setProperty("class", "text-title");
	title->setWordWrap(true);
	online = new QPushButton(tr("Find words"));
	online->setToolTip(tr("Opens your browser. Copy the words there, then choose Paste words."));
	auto *places = new QMenu(online);
	online->setMenu(places);
	paste = new QPushButton(tr("Paste words"));
	paste->setToolTip(tr("Puts copied words into this song, for checking before it is saved"));
	edit = new QPushButton(tr("Edit…"));
	remove = new QPushButton(tr("Delete"));
	header->addWidget(title, 1);
	header->addWidget(online);
	header->addWidget(paste);
	header->addWidget(edit);
	header->addWidget(remove);
	detailLayout->addLayout(header);
	list = new QListWidget();
	list->setAccessibleName(tr("Slides of this song"));
	list->setWordWrap(true);
	list->setSpacing(1);
	detailLayout->addWidget(list, 1);
	splitter->addWidget(detail);
	splitter->setStretchFactor(0, 1);
	splitter->setStretchFactor(1, 1);
	splitter->setSizes({1000, 1000});
	layout->addWidget(splitter, 1);

	follow = new QCheckBox(tr("Follow the singing"));
	follow->setToolTip(tr("While listening, moves to the slide being sung"));
	follow->setChecked(options.Bool("SongFollow"));
	credit = new QCheckBox(tr("Writer on first slide"));
	credit->setChecked(options.Bool("SongCredit"));
	lines = new QSpinBox();
	lines->setRange(1, 8);
	lines->setPrefix(tr("Lines: "));
	lines->setAccessibleName(tr("Lines on each slide"));
	lines->setValue(options.Int("SongLines"));
	auto *checks = new QHBoxLayout();
	checks->addWidget(follow);
	checks->addWidget(credit, 1);
	checks->addWidget(lines);
	layout->addLayout(checks);

	auto *lookRow = new QHBoxLayout();
	looks = new QComboBox();
	looks->setAccessibleName(tr("Theme"));
	auto *editLook = new QPushButton(tr("Edit theme…"));
	lookRow->addWidget(new QLabel(tr("Theme")));
	lookRow->addWidget(looks, 1);
	lookRow->addWidget(editLook);
	layout->addLayout(lookRow);
	FillLooks(looks, options.Text("SongLook"), true);

	auto *delay = new QTimer(this);
	delay->setSingleShot(true);
	delay->setInterval(150);
	connect(delay, &QTimer::timeout, this, &SongsPage::RunSearch);
	connect(search, &QLineEdit::textChanged, delay, qOverload<>(&QTimer::start));
	connect(search, &QLineEdit::returnPressed, this, [this, delay] {
		delay->stop();
		RunSearch();
		songs->setCurrentRow(0);
	});
	connect(language, &QComboBox::activated, this, &SongsPage::RunSearch);
	connect(songs, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
		const Song *found = item ? library.Find(item->data(Qt::UserRole).toString()) : nullptr;
		if (found) {
			song = *found;
			LoadSlides();
		}
	});
	connect(songs, &QListWidget::itemDoubleClicked, this, [this] {
		if (slides.empty()) {
			Edit(song);
		} else {
			presenter->Show(SlideContent(0));
		}
	});
	connect(list, &QListWidget::itemClicked, this, [this] { presenter->Put(SlideContent(list->currentRow())); });
	connect(list, &QListWidget::itemDoubleClicked, this,
		[this] { presenter->Show(SlideContent(list->currentRow())); });
	connect(create, &QPushButton::clicked, this, [this] { Edit(Song()); });
	connect(edit, &QPushButton::clicked, this, [this] { Edit(song); });
	connect(import, &QPushButton::clicked, this, &SongsPage::Import);
	connect(remove, &QPushButton::clicked, this, [this] {
		if (QMessageBox::question(this, tr("Delete song"), tr("Delete \"%1\" from your library?").arg(song.title)) ==
			    QMessageBox::Yes &&
		    library.Delete(song.id)) {
			song = Song();
			LoadSlides();
			RunSearch();
		}
	});
	auto browse = [](const QString &site, const char *key, const QString &words) {
		QUrl url(site);
		QUrlQuery query;
		query.addQueryItem(key, words);
		url.setQuery(query);
		QDesktopServices::openUrl(url);
	};
	connect(hymnary, &QPushButton::clicked, this,
		[this, browse] { browse("https://hymnary.org/search", "qu", search->text().trimmed()); });
	places->addAction(tr("On Hymnary.org"), this,
			  [this, browse] { browse("https://hymnary.org/search", "qu", song.title); });
	places->addAction(tr("On the web"), this, [this, browse] {
		browse("https://www.google.com/search", "q", QString("%1 %2 lyrics").arg(song.title, song.author));
	});
	connect(paste, &QPushButton::clicked, this, [this] {
		const QString words = QGuiApplication::clipboard()->text().trimmed();
		if (words.isEmpty()) {
			QMessageBox::information(this, tr("Paste words"), tr("Copy the words of the song first."));
			return;
		}
		Song draft = song;
		draft.sections = Song::ParseText(words);
		Edit(draft);
	});
	connect(lines, &QSpinBox::valueChanged, this, [](int value) { Options::Get().SetInt("SongLines", value); });
	connect(follow, &QCheckBox::toggled, this, [](bool on) { Options::Get().SetBool("SongFollow", on); });
	connect(credit, &QCheckBox::toggled, this, [](bool on) { Options::Get().SetBool("SongCredit", on); });
	auto redraw = [this] {
		const Content &live = presenter->OnAir();
		if (live.kind == Content::Kind::Song && current >= 0 && current < int(slides.size())) {
			presenter->Show(SlideContent(current));
		} else if (presenter->Staged().kind == Content::Kind::Song && list->currentRow() >= 0) {
			presenter->Stage(SlideContent(list->currentRow()));
		}
	};
	connect(&options, &Options::Changed, this, [this, redraw](const QString &key) {
		const Options &options = Options::Get();
		if (key == "SongLines") {
			lines->setValue(options.Int("SongLines"));
			LoadSlides();
		} else if (key == "SongLook") {
			FillLooks(looks, options.Text("SongLook"), true);
			redraw();
		} else if (key == "SongFollow") {
			follow->setChecked(options.Bool("SongFollow"));
		} else if (key == "SongCredit") {
			credit->setChecked(options.Bool("SongCredit"));
			redraw();
		} else if (key == "SongPartName") {
			redraw();
		}
	});
	connect(looks, &QComboBox::activated, this,
		[this] { Options::Get().SetText("SongLook", looks->currentData().toString()); });
	connect(editLook, &QPushButton::clicked, this, [this, redraw] {
		const QString name = EditLook(this, looks->currentData().toString());
		if (!name.isEmpty()) {
			Options::Get().SetText("SongLook", name);
			FillLooks(looks, name, true);
			redraw();
		}
	});
	connect(&ScriptureStage::Get(), &ScriptureStage::ThemesChanged, this,
		[this] { FillLooks(looks, looks->currentData().toString(), true); });
	connect(presenter, &Presenter::Changed, this, [this] {
		if (presenter->OnAir().kind != Content::Kind::Song) {
			current = -1;
		}
		Mark(current);
	});

	std::string bundled;
	GetDataFilePath("songs/library.json", bundled);
	BPtr<char> own = GetAppConfigPathPtr("live-studio/songs");
	library.Load(QString::fromStdString(bundled), QT_UTF8(own));
	RunSearch();
	LoadSlides();
}

void SongsPage::RunSearch()
{
	const QSignalBlocker blocker(songs);
	songs->clear();
	const QStringList found = library.Search(search->text().trimmed(), language->currentData().toString(), 0);
	for (const QString &id : found) {
		const Song *entry = library.Find(id);
		QString text = entry->title;
		if (!entry->author.isEmpty()) {
			text += "  ·  " + entry->author;
		}
		if (!entry->HasWords()) {
			text += tr("  (add words)");
		}
		auto *item = new QListWidgetItem(text);
		item->setData(Qt::UserRole, id);
		item->setToolTip(text);
		songs->addItem(item);
		if (id == song.id) {
			songs->setCurrentItem(item);
		}
	}
}

void SongsPage::Open(const QString &id)
{
	const Song *found = library.Find(id);
	if (!found || song.id == id) {
		return;
	}
	song = *found;
	LoadSlides();
	const QSignalBlocker blocker(songs);
	for (int i = 0; i < songs->count(); i++) {
		if (songs->item(i)->data(Qt::UserRole).toString() == id) {
			songs->setCurrentRow(i);
		}
	}
}

void SongsPage::LoadSlides()
{
	slides = SongLibrary::Slides(song, lines->value());
	current = -1;
	list->clear();
	for (const SongSlide &slide : slides) {
		list->addItem(slide.section + "\n" + slide.text);
	}
	const bool chosen = !song.title.isEmpty();
	title->setText(!chosen           ? tr("Choose a song")
		       : slides.empty() ? tr("%1: add the words to use this song").arg(song.title)
					: song.title);
	edit->setEnabled(chosen);
	edit->setText(chosen && slides.empty() ? tr("Add words…") : tr("Edit…"));
	online->setVisible(chosen && slides.empty());
	paste->setVisible(chosen && slides.empty());
	remove->setVisible(chosen && !song.builtIn);
}

Content SongsPage::SlideContent(int index)
{
	Content content;
	if (index < 0 || index >= int(slides.size())) {
		return content;
	}
	content.kind = Content::Kind::Song;
	content.label = song.title + " · " + slides[index].section;
	content.text = slides[index].text;
	content.look = looks->currentData().toString();
	if (Options::Get().Bool("SongPartName")) {
		content.caption = slides[index].section;
	}
	if (index == 0 && credit->isChecked()) {
		content.caption = song.title;
		content.credit = song.author;
		if (!song.copyright.isEmpty() && song.copyright != "Public domain") {
			content.credit += (content.credit.isEmpty() ? "© " : "  © ") + song.copyright;
		}
	}
	current = index;
	const QString id = song.id;
	content.step = [this, id, index](int direction) {
		/* Another song may have been opened while this one is on air. */
		Open(id);
		const Content next = SlideContent(index + direction);
		if (next.Valid()) {
			presenter->Put(next);
		}
	};
	return content;
}

Content SongsPage::Section(const QString &id, int section)
{
	Open(id);
	for (int i = 0; i < int(slides.size()); i++) {
		if (slides[i].sectionIndex == section) {
			return SlideContent(i);
		}
	}
	return SlideContent(0);
}

void SongsPage::Mark(int index)
{
	for (int i = 0; i < list->count(); i++) {
		QFont font = list->font();
		font.setBold(i == index);
		list->item(i)->setFont(font);
	}
	if (index >= 0 && index < list->count()) {
		const QSignalBlocker blocker(list);
		list->setCurrentRow(index);
		list->scrollToItem(list->item(index));
	}
}

void SongsPage::Follow(const QString &heard)
{
	if (!follow->isChecked() || presenter->OnAir().kind != Content::Kind::Song || current < 0) {
		return;
	}
	const int showing = current;
	int next = SongLibrary::Follow(slides, heard, showing);
	if (next < 0) {
		return;
	}
	/* Singers read ahead: go on as the last words are sung. */
	if (next + 1 < int(slides.size()) && SongLibrary::AtEnd(slides[next], heard)) {
		next++;
	}
	if (next != showing) {
		presenter->Show(SlideContent(next));
	}
}

bool SongsPage::Edit(Song draft)
{
	QDialog dialog(this);
	dialog.setWindowTitle(draft.id.isEmpty() ? tr("New song") : tr("Edit song"));
	dialog.resize(560, 640);
	auto *layout = new QVBoxLayout(&dialog);
	auto *form = new QFormLayout();
	auto *name = new QLineEdit(draft.title);
	auto *author = new QLineEdit(draft.author);
	auto *rights = new QLineEdit(draft.copyright);
	auto *tongue = new QComboBox();
	tongue->setEditable(true);
	for (const char *entry : kSongLanguages) {
		tongue->addItem(entry);
	}
	tongue->setCurrentText(draft.language.isEmpty() ? "English" : draft.language);
	form->addRow(tr("Title"), name);
	form->addRow(tr("Writer or artist"), author);
	form->addRow(tr("Copyright"), rights);
	form->addRow(tr("Song language"), tongue);
	layout->addLayout(form);
	layout->addWidget(new QLabel(tr("Words. Leave a blank line between parts, and name them if you like: [Chorus]")));
	auto *words = new QPlainTextEdit(draft.Text());
	layout->addWidget(words, 1);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
		if (name->text().trimmed().isEmpty()) {
			QMessageBox::warning(&dialog, tr("Song"), tr("Give the song a title."));
			return;
		}
		dialog.accept();
	});
	AlignForms(&dialog);
	if (dialog.exec() != QDialog::Accepted) {
		return false;
	}
	draft.title = name->text().trimmed();
	draft.author = author->text().trimmed();
	draft.copyright = rights->text().trimmed();
	draft.language = tongue->currentText().trimmed();
	draft.sections = Song::ParseText(words->toPlainText());
	QString error;
	if (!library.Save(draft, &error)) {
		QMessageBox::warning(this, tr("Song"), error);
		return false;
	}
	song = draft;
	LoadSlides();
	RunSearch();
	return true;
}

void SongsPage::Import()
{
	const QStringList paths = QFileDialog::getOpenFileNames(
		this, tr("Import songs"), QString(),
		tr("Song files (*.xml *.txt *.pro *.cho *.chopro *.chordpro *.crd *.song *.json);;All files (*)"));
	if (paths.isEmpty()) {
		return;
	}
	if (paths.size() == 1) {
		/* One song opens for checking before it is saved. */
		QString error;
		std::vector<Song> found = SongLibrary::Import(paths[0], &error);
		if (found.size() == 1) {
			Edit(found[0]);
			return;
		}
	}
	int added = 0;
	QStringList failed;
	for (const QString &path : paths) {
		QString error;
		std::vector<Song> found = SongLibrary::Import(path, &error);
		for (Song &entry : found) {
			if (library.Save(entry, &error)) {
				added++;
			}
		}
		if (found.empty()) {
			failed << QFileInfo(path).fileName() + ": " + error;
		}
	}
	RunSearch();
	QString report = tr("%n song(s) added.", nullptr, added);
	if (!failed.isEmpty()) {
		report += "\n\n" + tr("Not imported:") + "\n" + failed.mid(0, 10).join('\n');
	}
	QMessageBox::information(this, tr("Import songs"), report);
}

} // namespace Live
