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

#include "SlidesPage.hpp"
#include "DocumentImport.hpp"
#include "Options.hpp"
#include "ScriptureSource.hpp"
#include "SlideTemplates.hpp"
#include "Widgets.hpp"

#include <OBSApp.hpp>
#include <qt-wrappers.hpp>

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>
#include <QVBoxLayout>

#include "moc_SlidesPage.cpp"

namespace Live {

static QString DecksFolder()
{
	BPtr<char> path = GetAppConfigPathPtr("live-studio/slides");
	os_mkdirs(path);
	return QT_UTF8(path);
}

SlidesPage::SlidesPage(Presenter *presenter_, QWidget *parent) : QWidget(parent), presenter(presenter_)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);

	auto *top = new QHBoxLayout();
	decks = new QComboBox();
	decks->setAccessibleName(tr("Slide set"));
	decks->setPlaceholderText(tr("No slides yet"));
	auto *templates = new QPushButton(tr("Templates…"));
	templates->setToolTip(tr("Start a new slide from a ready design"));
	import = new QPushButton(tr("Import…"));
	import->setToolTip(tr("Pictures, PDF or PowerPoint"));
	top->addWidget(decks, 1);
	top->addWidget(templates);
	top->addWidget(import);
	layout->addLayout(top);

	list = new QListWidget();
	list->setAccessibleName(tr("Slides"));
	list->setViewMode(QListView::IconMode);
	list->setIconSize(QSize(160, 90));
	list->setGridSize(QSize(174, 116));
	list->setResizeMode(QListView::Adjust);
	list->setMovement(QListView::Static);
	list->setWordWrap(true);
	layout->addWidget(list, 1);

	auto *actions = new QHBoxLayout();
	auto *add = new QPushButton(tr("New slide…"));
	auto *edit = new QPushButton(tr("Edit…"));
	auto *up = new QPushButton(tr("Earlier"));
	auto *down = new QPushButton(tr("Later"));
	auto *remove = new QPushButton(tr("Remove"));
	for (QPushButton *button : {add, edit, up, down, remove}) {
		actions->addWidget(button);
	}
	layout->addLayout(actions);

	auto *lookRow = new QHBoxLayout();
	looks = new QComboBox();
	looks->setAccessibleName(tr("Theme of written slides"));
	auto *editLook = new QPushButton(tr("Edit theme…"));
	lookRow->addWidget(new QLabel(tr("Theme")));
	lookRow->addWidget(looks, 1);
	lookRow->addWidget(editLook);
	layout->addLayout(lookRow);
	FillLooks(looks, Options::Get().Text("SlideLook"), true);
	status = new QLabel();
	status->setWordWrap(true);
	status->hide();
	layout->addWidget(status);

	connect(decks, &QComboBox::activated, this, &SlidesPage::LoadDeck);
	connect(import, &QPushButton::clicked, this, &SlidesPage::Import);
	connect(list, &QListWidget::itemClicked, this, [this] { presenter->Put(SlideContent(list->currentRow())); });
	connect(list, &QListWidget::itemDoubleClicked, this,
		[this] { presenter->Show(SlideContent(list->currentRow())); });
	connect(add, &QPushButton::clicked, this, [this] { EditText(-1); });
	connect(templates, &QPushButton::clicked, this, [this] {
		SlideText chosen;
		if (ChooseTemplate(this, &chosen)) {
			EditText(-1, {chosen.title, chosen.body, QString(), chosen.look});
		}
	});
	connect(edit, &QPushButton::clicked, this, [this] {
		const int row = list->currentRow();
		if (row >= 0 && slides[row].picture.isEmpty()) {
			EditText(row);
		}
	});
	auto updateEdit = [this, edit, up, down, remove] {
		const int row = list->currentRow();
		edit->setEnabled(row >= 0 && slides[row].picture.isEmpty());
		up->setEnabled(row > 0);
		down->setEnabled(row >= 0 && row + 1 < int(slides.size()));
		remove->setEnabled(row >= 0);
	};
	connect(list, &QListWidget::currentRowChanged, this, updateEdit);
	updateEdit();
	auto move = [this](int by) {
		const int row = list->currentRow(), to = row + by;
		if (row >= 0 && to >= 0 && to < int(slides.size())) {
			std::swap(slides[row], slides[to]);
			SaveDeck();
			LoadDeck();
			list->setCurrentRow(to);
		}
	};
	connect(up, &QPushButton::clicked, this, [move] { move(-1); });
	connect(down, &QPushButton::clicked, this, [move] { move(1); });
	connect(remove, &QPushButton::clicked, this, [this] {
		const int row = list->currentRow();
		if (row < 0 || QMessageBox::question(this, tr("Remove slide"), tr("Remove slide %1?").arg(row + 1)) !=
				       QMessageBox::Yes) {
			return;
		}
		if (!slides[row].picture.isEmpty()) {
			/* The copy made at import, not the original file. */
			QFile::remove(QDir(Folder()).filePath(slides[row].picture));
		}
		slides.erase(slides.begin() + row);
		SaveDeck();
		LoadDeck();
	});
	connect(looks, &QComboBox::activated, this,
		[this] { Options::Get().SetText("SlideLook", looks->currentData().toString()); });
	connect(editLook, &QPushButton::clicked, this, [this] {
		const QString name = EditLook(this, looks->currentData().toString());
		if (!name.isEmpty()) {
			Options::Get().SetText("SlideLook", name);
		}
	});
	auto redraw = [this] {
		FillLooks(looks, Options::Get().Text("SlideLook"), true);
		const int row = list->currentRow();
		LoadDeck();
		list->setCurrentRow(row);
	};
	connect(&Options::Get(), &Options::Changed, this, [redraw](const QString &key) {
		if (key == "SlideLook") {
			redraw();
		}
	});
	connect(&ScriptureStage::Get(), &ScriptureStage::ThemesChanged, this, redraw);
	LoadDecks();
}

SlidesPage::~SlidesPage()
{
	cancel = true;
	if (worker.joinable()) {
		worker.join();
	}
}

QString SlidesPage::Folder() const
{
	return decks->currentData().toString();
}

void SlidesPage::LoadDecks(const QString &select)
{
	decks->clear();
	for (const QFileInfo &info : QDir(DecksFolder()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
		if (QFile::exists(info.absoluteFilePath() + "/deck.json")) {
			decks->addItem(info.fileName(), info.absoluteFilePath());
		}
	}
	decks->setCurrentIndex(decks->count() ? std::max(0, decks->findText(select)) : -1);
	LoadDeck();
}

void SlidesPage::LoadDeck()
{
	slides.clear();
	list->clear();
	QFile file(Folder() + "/deck.json");
	if (Folder().isEmpty() || !file.open(QIODevice::ReadOnly)) {
		return;
	}
	for (const QJsonValue &value : QJsonDocument::fromJson(file.readAll()).object()["slides"].toArray()) {
		const QJsonObject entry = value.toObject();
		slides.push_back({entry["title"].toString(), entry["body"].toString(), entry["picture"].toString(),
				  entry["look"].toString()});
	}
	for (int i = 0; i < int(slides.size()); i++) {
		QImage thumbnail;
		if (slides[i].picture.isEmpty()) {
			thumbnail = SlideContent(i).Paint(QSize(480, 270)).scaled(160, 90, Qt::KeepAspectRatio,
										  Qt::SmoothTransformation);
		} else {
			/* Decoded small: a long deck of full pictures is slow. */
			QImageReader reader(QDir(Folder()).filePath(slides[i].picture));
			reader.setScaledSize(reader.size().scaled(160, 90, Qt::KeepAspectRatio));
			thumbnail = reader.read();
		}
		const QString label = slides[i].title.isEmpty() ? QString::number(i + 1)
								: QString("%1  %2").arg(i + 1).arg(slides[i].title);
		list->addItem(new QListWidgetItem(QIcon(QPixmap::fromImage(thumbnail)), label));
	}
}

void SlidesPage::SaveDeck()
{
	QJsonArray entries;
	for (const Slide &slide : slides) {
		entries.append(QJsonObject{{"title", slide.title}, {"body", slide.body}, {"picture", slide.picture},
					   {"look", slide.look}});
	}
	QSaveFile file(Folder() + "/deck.json");
	const QByteArray data = QJsonDocument(QJsonObject{{"slides", entries}}).toJson();
	if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
		QMessageBox::warning(this, tr("Slides"), file.errorString());
	}
}

QString SlidesPage::NewDeck(const QString &suggestion)
{
	bool accepted = false;
	QString name = QInputDialog::getText(this, tr("Slides"), tr("Name of the slide set:"), QLineEdit::Normal,
					     suggestion, &accepted);
	name = name.remove(QRegularExpression("[\\\\/:*?\"<>|]")).simplified();
	while (name.endsWith('.')) {
		name.chop(1);
	}
	if (!accepted || name.isEmpty()) {
		return {};
	}
	QString unique = name;
	for (int i = 2; QFile::exists(DecksFolder() + '/' + unique); i++) {
		unique = QString("%1 %2").arg(name).arg(i);
	}
	const QString folder = DecksFolder() + '/' + unique;
	if (!QDir().mkpath(folder)) {
		QMessageBox::warning(this, tr("Slides"), tr("The folder could not be created."));
		return {};
	}
	return folder;
}

bool SlidesPage::Make(const QString &name, const QStringList &texts, bool titled)
{
	const QString folder = NewDeck(name);
	if (folder.isEmpty()) {
		return false;
	}
	slides.clear();
	for (const QString &text : texts) {
		Slide slide;
		slide.title = titled ? text.section('\n', 0, 0).trimmed() : QString();
		slide.body = titled ? text.section('\n', 1).trimmed() : text.trimmed();
		slides.push_back(slide);
	}
	decks->addItem(QFileInfo(folder).fileName(), folder);
	decks->setCurrentIndex(decks->count() - 1);
	SaveDeck();
	LoadDeck();
	list->setCurrentRow(0);
	return true;
}

void SlidesPage::EditText(int index, Slide slide)
{
	if (index >= 0) {
		slide = slides[index];
	}
	SlideText words{QString(), slide.title, slide.body, slide.look};
	if (!EditSlide(this, index >= 0 ? tr("Edit slide") : tr("New slide"), &words, looks->currentData().toString())) {
		return;
	}
	slide.title = words.title;
	slide.body = words.body;
	slide.look = words.look;
	if (Folder().isEmpty()) {
		const QString folder = NewDeck(tr("Announcements"));
		if (folder.isEmpty()) {
			return;
		}
		slides = {slide};
		decks->addItem(QFileInfo(folder).fileName(), folder);
		decks->setCurrentIndex(decks->count() - 1);
		index = 0;
	} else if (index < 0) {
		slides.push_back(slide);
		index = int(slides.size()) - 1;
	} else {
		slides[index] = slide;
	}
	SaveDeck();
	LoadDeck();
	list->setCurrentRow(index);
}

void SlidesPage::Import()
{
	if (worker.joinable()) {
		if (!import->isEnabled()) {
			return;
		}
		worker.join();
	}
	const QStringList paths = QFileDialog::getOpenFileNames(
		this, tr("Import slides"), QString(),
		tr("Slides (*.pdf *.ppt *.pptx *.ppsx *.png *.jpg *.jpeg *.webp *.bmp)"));
	if (paths.isEmpty()) {
		return;
	}
	const QString folder = NewDeck(QFileInfo(paths[0]).completeBaseName());
	if (folder.isEmpty()) {
		return;
	}
	import->setEnabled(false);
	status->setText(tr("Importing slides…"));
	status->show();
	cancel = false;
	worker = std::thread([this, paths, folder] {
		QString error;
		QJsonArray entries;
		int number = 0;
		for (const QString &path : paths) {
			const QString type = QFileInfo(path).suffix().toLower();
			const bool pdf = type == "pdf", office = type.startsWith("pp");
			if (!pdf && !office) {
				/* A copy, so the slide survives the file being moved. */
				const QString name =
					QString("picture-%1.%2").arg(++number, 4, 10, QChar('0')).arg(type);
				if (QFile::copy(path, folder + '/' + name)) {
					entries.append(QJsonObject{{"picture", name}});
				} else {
					error = tr("%1 could not be copied.").arg(QFileInfo(path).fileName());
				}
				continue;
			}
			const QString pages = folder + '/' + QUuid::createUuid().toString(QUuid::Id128).left(8);
			QDir().mkpath(pages);
			const QString problem = pdf ? RenderPdf(path, pages, cancel) : RenderPowerPoint(path, pages, cancel);
			if (!problem.isEmpty()) {
				error = problem;
			}
			for (const QString &page : QDir(pages).entryList({"*.png"}, QDir::Files, QDir::Name)) {
				entries.append(QJsonObject{{"picture", QFileInfo(pages).fileName() + '/' + page}});
			}
		}
		if (!entries.isEmpty()) {
			QSaveFile file(folder + "/deck.json");
			if (file.open(QIODevice::WriteOnly)) {
				file.write(QJsonDocument(QJsonObject{{"slides", entries}}).toJson());
				file.commit();
			}
		} else if (error.isEmpty()) {
			error = tr("No slides were found in this file.");
		}
		QMetaObject::invokeMethod(
			this, [this, folder, error] { ImportFinished(folder, error); }, Qt::QueuedConnection);
	});
}

void SlidesPage::ImportFinished(const QString &folder, const QString &error)
{
	import->setEnabled(true);
	const QString name = QFileInfo(folder).fileName();
	if (QFile::exists(folder + "/deck.json")) {
		LoadDecks(name);
	}
	status->setText(error.isEmpty() ? tr("%1: %n slide(s) ready.", nullptr, int(slides.size())).arg(name) : error);
}

Content SlidesPage::SlideContent(int index)
{
	Content content;
	if (index < 0 || index >= int(slides.size())) {
		return content;
	}
	const Slide &slide = slides[index];
	if (slide.picture.isEmpty()) {
		content.caption = slide.body.isEmpty() ? QString() : slide.title;
		content.text = slide.body.isEmpty() ? slide.title : slide.body;
		content.look = slide.look.isEmpty() ? looks->currentData().toString() : slide.look;
	} else {
		content.picture.load(QDir(Folder()).filePath(slide.picture));
		if (content.picture.isNull()) {
			return content;
		}
	}
	content.kind = Content::Kind::Slide;
	content.label = tr("%1 · slide %2").arg(decks->currentText()).arg(index + 1);
	const QString folder = Folder();
	content.step = [this, folder, index](int direction) {
		const int deck = decks->findData(folder);
		if (deck >= 0 && deck != decks->currentIndex()) {
			decks->setCurrentIndex(deck);
			LoadDeck();
		}
		const Content next = SlideContent(index + direction);
		if (next.Valid()) {
			list->setCurrentRow(index + direction);
			presenter->Put(next);
		}
	};
	return content;
}

} // namespace Live
