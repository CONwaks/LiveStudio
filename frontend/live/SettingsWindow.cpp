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

#include "Account.hpp"
#include "BibleShelf.hpp"
#include "Options.hpp"
#include "ScriptureSource.hpp"
#include "SettingsWindow.hpp"
#include "Widgets.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QVBoxLayout>

#include "moc_SettingsWindow.cpp"

namespace Live {

void SettingsWindow::Open(QWidget *parent, Page page)
{
	static QPointer<SettingsWindow> window;
	if (!window) {
		window = new SettingsWindow(parent->window());
	}
	window->index->setCurrentRow(page);
	window->show();
	window->raise();
	window->activateWindow();
}

SettingsWindow::SettingsWindow(QWidget *parent) : QDialog(parent)
{
	setAttribute(Qt::WA_DeleteOnClose);
	setWindowTitle(tr("Worship Desk settings"));
	resize(820, 600);
	auto *layout = new QVBoxLayout(this);
	auto *row = new QHBoxLayout();
	index = new QListWidget();
	index->setAccessibleName(tr("Pages"));
	index->setFixedWidth(150);
	index->setSpacing(2);
	pages = new QStackedWidget();
	row->addWidget(index);
	row->addWidget(pages, 1);
	layout->addLayout(row, 1);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
	layout->addWidget(buttons);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
	connect(index, &QListWidget::currentRowChanged, pages, &QStackedWidget::setCurrentIndex);
	ScripturePage();
	ThemesPage();
	SongsPage();
	ListeningPage();
	AlignForms(this);
}

static QLabel *Note(const QString &text)
{
	auto *label = new QLabel(text);
	label->setWordWrap(true);
	label->setProperty("class", "text-muted");
	return label;
}

QFormLayout *SettingsWindow::AddPage(const QString &title)
{
	auto *page = new QWidget();
	auto *form = new QFormLayout(page);
	form->setContentsMargins(12, 4, 12, 12);
	form->setVerticalSpacing(10);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	auto *heading = new QLabel(title);
	heading->setProperty("class", "text-heading");
	form->addRow(heading);
	auto *scroll = new QScrollArea();
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setWidgetResizable(true);
	scroll->setWidget(page);
	pages->addWidget(scroll);
	index->addItem(title);
	return form;
}

/* Controls follow a change made elsewhere, such as on the page itself. */
void SettingsWindow::Check(QFormLayout *form, const char *key, const QString &label)
{
	auto *box = new QCheckBox(label);
	box->setChecked(Options::Get().Bool(key));
	connect(box, &QCheckBox::toggled, this, [key](bool on) { Options::Get().SetBool(key, on); });
	connect(&Options::Get(), &Options::Changed, box, [box, key](const QString &changed) {
		if (changed == key) {
			box->setChecked(Options::Get().Bool(key));
		}
	});
	form->addRow(box);
}

void SettingsWindow::Number(QFormLayout *form, const char *key, const QString &label, int low, int high,
			    const QString &suffix, const QString &lowest)
{
	auto *box = new QSpinBox();
	box->setRange(low, high);
	box->setSuffix(suffix);
	box->setSpecialValueText(lowest);
	box->setValue(Options::Get().Int(key));
	connect(box, &QSpinBox::valueChanged, this, [key](int value) { Options::Get().SetInt(key, value); });
	connect(&Options::Get(), &Options::Changed, box, [box, key](const QString &changed) {
		if (changed == key) {
			box->setValue(Options::Get().Int(key));
		}
	});
	form->addRow(label, box);
}

void SettingsWindow::Choice(QFormLayout *form, const char *key, const QString &label, const QStringList &names)
{
	auto *box = new QComboBox();
	box->addItems(names);
	box->setCurrentIndex(Options::Get().Int(key));
	connect(box, &QComboBox::activated, this, [key](int value) { Options::Get().SetInt(key, value); });
	connect(&Options::Get(), &Options::Changed, box, [box, key](const QString &changed) {
		if (changed == key) {
			box->setCurrentIndex(Options::Get().Int(key));
		}
	});
	form->addRow(label, box);
}

void SettingsWindow::Theme(QFormLayout *form, const char *key, const QString &label)
{
	auto *box = new QComboBox();
	auto fill = [box, key] {
		FillLooks(box, key ? Options::Get().Text(key) : ScriptureStage::Get().ActiveTheme(), key != nullptr);
	};
	fill();
	connect(box, &QComboBox::activated, this, [box, key] {
		if (key) {
			Options::Get().SetText(key, box->currentData().toString());
		} else {
			ScriptureStage::Get().SetActiveTheme(box->currentData().toString());
		}
	});
	connect(&Options::Get(), &Options::Changed, box, fill);
	connect(&ScriptureStage::Get(), &ScriptureStage::ThemesChanged, box, fill);
	connect(&ScriptureStage::Get(), &ScriptureStage::ActiveChanged, box, fill);
	form->addRow(label, box);
}

/* ------------------------------------------------------------------------- */

void SettingsWindow::ScripturePage()
{
	QFormLayout *form = AddPage(tr("Scripture"));
	bible = new QComboBox();
	second = new QComboBox();
	for (QComboBox *box : {bible, second}) {
		box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	}
	form->addRow(tr("Bible"), bible);
	form->addRow(tr("Second Bible"), second);
	notice = Note(QString());
	notice->setTextInteractionFlags(Qt::TextSelectableByMouse);
	form->addRow(notice);
	auto *row = new QHBoxLayout();
	auto *import = new QPushButton(tr("Import a Bible…"));
	import->setToolTip(tr("JSON, CSV, XML or text"));
	removeBible = new QPushButton(tr("Remove this Bible"));
	row->addWidget(import);
	row->addWidget(removeBible);
	row->addStretch();
	form->addRow(row);
	form->addRow(Note(Account::Get().Available()
				  ? tr("Licensed Bibles such as NKJV, NLT, MSG, GNT and AMP appear in the lists when you "
				       "are signed in and the LiveStudio website has a licence for them. They need the "
				       "internet. A Bible file your church may use can be imported here at any time.")
				  : tr("Bibles such as NIV, NKJV and NLT are under copyright. If your church has a licence "
				       "and a file, import it here.")));
	Number(form, "VersesPerSlide", tr("Verses on one screen"), 0, 20, QString(), tr("The whole passage"));
	Check(form, "VerseNumbers", tr("Number the verses of a longer passage"));
	Check(form, "BibleName", tr("Show the name of the Bible"));
	Check(form, "ShowOnClick", tr("Show a verse as soon as it is clicked"));
	Theme(form, nullptr, tr("Theme"));

	connect(bible, &QComboBox::activated, this,
		[this] { Options::Get().SetText("Translation", bible->currentData().toString()); });
	connect(second, &QComboBox::activated, this,
		[this] { Options::Get().SetText("SecondBible", second->currentData().toString()); });
	connect(import, &QPushButton::clicked, this, [this] {
		const QString id = BibleShelf::Get().Import(this);
		if (!id.isEmpty()) {
			Options::Get().SetText("Translation", id);
		}
	});
	connect(removeBible, &QPushButton::clicked, this, [this] {
		const Bible *chosen = BibleShelf::Get().Find(bible->currentData().toString());
		if (chosen && QMessageBox::question(this, tr("Remove Bible"),
						    tr("Move \"%1\" to the Recycle Bin?").arg(chosen->name)) ==
				      QMessageBox::Yes) {
			BibleShelf::Get().Remove(QString(chosen->id));
		}
	});
	connect(&BibleShelf::Get(), &BibleShelf::Changed, this, &SettingsWindow::FillBibles);
	connect(&Options::Get(), &Options::Changed, this, [this](const QString &key) {
		if (key == "Translation" || key == "SecondBible") {
			FillBibles();
		}
	});
	FillBibles();
}

void SettingsWindow::FillBibles()
{
	const BibleShelf &shelf = BibleShelf::Get();
	QString id = Options::Get().Text("Translation");
	if (!shelf.Find(id)) {
		id = shelf.DefaultId();
	}
	shelf.Fill(bible, id);
	shelf.Fill(second, Options::Get().Text("SecondBible"), tr("None"));
	QStringList notices;
	for (const QString &shown : {id, second->currentData().toString()}) {
		if (const Bible *entry = shelf.Find(shown)) {
			notices << entry->name + ": " + entry->notice;
		}
	}
	notices.removeDuplicates();
	notice->setText(notices.join("\n"));
	const Bible *chosen = shelf.Find(id);
	removeBible->setEnabled(chosen && chosen->own);
}

/* ------------------------------------------------------------------------- */

void SettingsWindow::ThemesPage()
{
	QFormLayout *form = AddPage(tr("Themes"));
	themes = new QListWidget();
	themes->setAccessibleName(tr("Themes"));
	themes->setViewMode(QListView::IconMode);
	themes->setIconSize(QSize(176, 99));
	themes->setGridSize(QSize(192, 152));
	themes->setResizeMode(QListView::Adjust);
	themes->setMovement(QListView::Static);
	themes->setWordWrap(true);
	themes->setMinimumHeight(330);
	form->addRow(themes);

	auto *uses = new QHBoxLayout();
	auto name = [this] {
		return themes->currentItem() ? themes->currentItem()->data(Qt::UserRole).toString() : QString();
	};
	auto use = [&](const QString &label, const char *key) {
		auto *button = new QPushButton(label);
		connect(button, &QPushButton::clicked, this, [name, key] {
			if (name().isEmpty()) {
				return;
			}
			if (key) {
				Options::Get().SetText(key, name());
			} else {
				ScriptureStage::Get().SetActiveTheme(name());
			}
		});
		uses->addWidget(button);
	};
	use(tr("Scripture"), nullptr);
	use(tr("Songs"), "SongLook");
	use(tr("Slides"), "SlideLook");
	use(tr("Excerpts"), "ExcerptLook");
	form->addRow(tr("Use it for"), uses);

	auto *row = new QHBoxLayout();
	auto *edit = new QPushButton(tr("Edit…"));
	auto *copy = new QPushButton(tr("Duplicate"));
	auto *remove = new QPushButton(tr("Delete"));
	auto *import = new QPushButton(tr("Import…"));
	auto *save = new QPushButton(tr("Export…"));
	for (QPushButton *button : {edit, copy, remove, import, save}) {
		row->addWidget(button);
	}
	form->addRow(row);
	form->addRow(Note(tr("The themes that come with LiveStudio stay as they are: editing one makes your own copy.")));

	auto change = [this, name] {
		const QString chosen = name();
		const QString saved = chosen.isEmpty() ? QString() : EditLook(this, chosen);
		if (!saved.isEmpty()) {
			FillThemes(saved);
		}
	};
	connect(edit, &QPushButton::clicked, this, change);
	connect(themes, &QListWidget::itemDoubleClicked, this, change);
	connect(copy, &QPushButton::clicked, this, [this, name] {
		if (name().isEmpty()) {
			return;
		}
		ScriptureStage &stage = ScriptureStage::Get();
		ScriptureTheme theme = stage.Theme(name());
		theme.name = stage.FreeName(tr("%1 copy").arg(theme.name));
		theme.builtIn = false;
		stage.SaveTheme(theme);
		FillThemes(theme.name);
	});
	connect(remove, &QPushButton::clicked, this, [this, name] {
		const QString chosen = name();
		if (!chosen.isEmpty() && QMessageBox::question(this, tr("Delete theme"), tr("Delete \"%1\"?").arg(chosen)) ==
						 QMessageBox::Yes) {
			ScriptureStage::Get().DeleteTheme(chosen);
		}
	});
	connect(import, &QPushButton::clicked, this, [this] {
		for (const QString &path :
		     QFileDialog::getOpenFileNames(this, tr("Import themes"), QString(), tr("Themes (*.json)"))) {
			const QString added = ScriptureStage::Get().Import(path);
			if (added.isEmpty()) {
				QMessageBox::warning(this, tr("Import themes"),
						     tr("This is not a LiveStudio theme:\n%1").arg(path));
			} else {
				FillThemes(added);
			}
		}
	});
	connect(save, &QPushButton::clicked, this, [this, name] {
		if (name().isEmpty()) {
			return;
		}
		QString file = name();
		file.replace(QRegularExpression("[\\\\/:*?\"<>|]"), " ");
		const QString path = QFileDialog::getSaveFileName(this, tr("Export theme"), file + ".json",
								  tr("Themes (*.json)"));
		if (!path.isEmpty() && !ScriptureStage::Export(ScriptureStage::Get().Theme(name()), path)) {
			QMessageBox::warning(this, tr("Export theme"), tr("The file could not be saved."));
		}
	});
	auto update = [this, name, remove] {
		remove->setEnabled(!name().isEmpty() && !ScriptureStage::Get().Theme(name()).builtIn);
	};
	connect(themes, &QListWidget::currentRowChanged, this, update);
	connect(&ScriptureStage::Get(), &ScriptureStage::ThemesChanged, this, [this] { FillThemes(); });
	connect(&ScriptureStage::Get(), &ScriptureStage::ActiveChanged, this, [this] { FillThemes(); });
	connect(&Options::Get(), &Options::Changed, this, [this](const QString &key) {
		if (key.endsWith("Look")) {
			FillThemes();
		}
	});
	FillThemes(ScriptureStage::Get().ActiveTheme());
	update();
}

void SettingsWindow::FillThemes(const QString &select)
{
	const ScriptureStage &stage = ScriptureStage::Get();
	const QString wanted = !select.isEmpty()       ? select
			       : themes->currentItem() ? themes->currentItem()->data(Qt::UserRole).toString()
						       : QString();
	themes->clear();
	for (const ScriptureTheme &theme : stage.Themes()) {
		QImage image = ScriptureStage::Paint(theme, QSize(704, 396), tr("Heading"),
						     tr("The words look like this on the screen"), QString());
		QPixmap back(image.size());
		back.fill(QColor(80, 80, 80));
		QPainter(&back).drawImage(0, 0, image);
		QStringList uses;
		if (theme.name == stage.ActiveTheme()) {
			uses << tr("Scripture");
		}
		for (const auto &[key, label] : {std::pair{"SongLook", tr("Songs")}, {"SlideLook", tr("Slides")},
						 {"ExcerptLook", tr("Excerpts")}}) {
			if (Options::Get().Text(key) == theme.name) {
				uses << label;
			}
		}
		auto *item = new QListWidgetItem(QIcon(back.scaled(176, 99, Qt::KeepAspectRatio, Qt::SmoothTransformation)),
						 uses.isEmpty() ? theme.name : theme.name + "\n" + uses.join(", "));
		item->setData(Qt::UserRole, theme.name);
		themes->addItem(item);
		if (theme.name == wanted) {
			themes->setCurrentItem(item);
		}
	}
}

/* ------------------------------------------------------------------------- */

void SettingsWindow::SongsPage()
{
	QFormLayout *form = AddPage(tr("Songs"));
	Number(form, "SongLines", tr("Lines on one screen"), 1, 8, QString());
	Theme(form, "SongLook", tr("Theme"));
	Check(form, "SongCredit", tr("Show the title and writer on the first screen"));
	Check(form, "SongPartName", tr("Show the name of the part, such as Chorus"));
	Check(form, "SongFollow", tr("While listening, follow the singing from line to line"));
	form->addRow(Note(tr("Many worship songs are under copyright. To show their words your church usually needs a "
			     "licence, for example from CCLI.")));
}

void SettingsWindow::ListeningPage()
{
	QFormLayout *form = AddPage(tr("Listening"));
	const QStringList modes{tr("Ignore"), tr("Suggest, I decide"), tr("Show when sure")};
	Choice(form, "VerseMode", tr("Verses"), modes);
	Number(form, "VerseSure", tr("Sure enough for a verse"), 50, 100, tr("% match"));
	Choice(form, "SongMode", tr("Songs"), modes);
	Number(form, "SongSure", tr("Sure enough for a song"), 50, 100, tr("% match"));
	Number(form, "HoldSeconds", tr("Leave a verse up for at least"), 0, 60, tr(" s"));
	Check(form, "KeepTranscripts", tr("Keep a copy of every transcript, without times"));
	form->addRow(Note(tr("The copies are text files in Documents, LiveStudio Transcripts.")));
	Check(form, "VoiceCommands", tr("Obey spoken commands"));
	form->addRow(Note(tr("While a verse is on air and verses are set to \"Show when sure\", the preacher can say "
			     "\"next verse\", \"previous verse\" or \"switch to King James Version\".")));
}

} // namespace Live
