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

#include "ExcerptsPage.hpp"
#include "Options.hpp"
#include "ScriptureSource.hpp"
#include "Widgets.hpp"

#include <OBSApp.hpp>
#include <qt-wrappers.hpp>

#include <QComboBox>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QVBoxLayout>

#include "moc_ExcerptsPage.cpp"

namespace Live {

static QString FilePath()
{
	BPtr<char> folder = GetAppConfigPathPtr("live-studio");
	os_mkdirs(folder);
	return QT_UTF8(folder) + "/excerpts.json";
}

ExcerptsPage::ExcerptsPage(Presenter *presenter_, QWidget *parent) : QWidget(parent), presenter(presenter_)
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	search = new QLineEdit();
	search->setObjectName("liveSearch");
	search->setPlaceholderText(tr("Words, speaker or source"));
	search->setAccessibleName(tr("Find an excerpt"));
	search->setClearButtonEnabled(true);
	layout->addWidget(search);
	auto *hint = new QLabel(tr("Keep a line from the sermon or a book, and show it whenever you like. On the Listen "
				   "page, select words in the transcript and choose Save as excerpt."));
	hint->setWordWrap(true);
	hint->setProperty("class", "text-muted");
	layout->addWidget(hint);
	list = new QListWidget();
	list->setAccessibleName(tr("Excerpts"));
	list->setWordWrap(true);
	list->setSpacing(1);
	layout->addWidget(list, 1);

	auto *row = new QHBoxLayout();
	auto *add = new QPushButton(tr("New excerpt…"));
	auto *edit = new QPushButton(tr("Edit…"));
	auto *remove = new QPushButton(tr("Delete"));
	auto *save = new QPushButton(tr("Save all as text…"));
	for (QPushButton *button : {add, edit, remove, save}) {
		row->addWidget(button);
	}
	layout->addLayout(row);
	auto *lookRow = new QHBoxLayout();
	looks = new QComboBox();
	looks->setAccessibleName(tr("Theme"));
	lookRow->addWidget(new QLabel(tr("Theme")));
	lookRow->addWidget(looks, 1);
	layout->addLayout(lookRow);

	auto fillLooks = [this] { FillLooks(looks, Options::Get().Text("ExcerptLook"), true); };
	fillLooks();
	connect(&ScriptureStage::Get(), &ScriptureStage::ThemesChanged, this, fillLooks);
	connect(looks, &QComboBox::activated, this,
		[this] { Options::Get().SetText("ExcerptLook", looks->currentData().toString()); });
	connect(&Options::Get(), &Options::Changed, this, [this, fillLooks](const QString &key) {
		if (key == "ExcerptLook") {
			fillLooks();
			if (list->currentRow() >= 0 && presenter->Staged().label.startsWith(tr("Excerpt"))) {
				presenter->Put(ExcerptContent(Current()));
			}
		}
	});
	auto update = [this, edit, remove, save] {
		edit->setEnabled(Current() >= 0);
		remove->setEnabled(Current() >= 0);
		save->setEnabled(!excerpts.empty());
	};
	connect(search, &QLineEdit::textChanged, this, [this] { Fill(); });
	connect(list, &QListWidget::currentRowChanged, this, update);
	connect(list, &QListWidget::itemClicked, this, [this] { presenter->Put(ExcerptContent(Current())); });
	connect(list, &QListWidget::itemDoubleClicked, this, [this] { presenter->Show(ExcerptContent(Current())); });
	connect(add, &QPushButton::clicked, this, [this] { Edit(-1); });
	connect(edit, &QPushButton::clicked, this, [this] { Edit(Current()); });
	connect(save, &QPushButton::clicked, this, &ExcerptsPage::ExportAll);
	connect(remove, &QPushButton::clicked, this, [this] {
		const int index = Current();
		if (index >= 0 && QMessageBox::question(this, tr("Delete excerpt"), tr("Delete this excerpt?")) ==
					  QMessageBox::Yes) {
			excerpts.erase(excerpts.begin() + index);
			Save();
			Fill();
		}
	});
	Load();
	Fill();
	update();
}

int ExcerptsPage::Current() const
{
	return list->currentItem() ? list->currentItem()->data(Qt::UserRole).toInt() : -1;
}

void ExcerptsPage::Load()
{
	QFile file(FilePath());
	if (!file.open(QIODevice::ReadOnly)) {
		return;
	}
	for (const QJsonValue &value : QJsonDocument::fromJson(file.readAll()).array()) {
		excerpts.push_back({value["text"].toString(), value["speaker"].toString(), value["source"].toString(),
				    value["date"].toString()});
	}
}

void ExcerptsPage::Save()
{
	QJsonArray entries;
	for (const Excerpt &e : excerpts) {
		entries.append(QJsonObject{{"text", e.text}, {"speaker", e.speaker}, {"source", e.source}, {"date", e.date}});
	}
	QSaveFile file(FilePath());
	const QByteArray data = QJsonDocument(entries).toJson();
	if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
		QMessageBox::warning(this, tr("Excerpts"), file.errorString());
	}
}

void ExcerptsPage::Fill(int select)
{
	list->clear();
	const QString wanted = search->text().trimmed();
	for (int i = int(excerpts.size()) - 1; i >= 0; i--) {
		const Excerpt &e = excerpts[i];
		if (!(e.text + ' ' + e.speaker + ' ' + e.source).contains(wanted, Qt::CaseInsensitive)) {
			continue;
		}
		QStringList from{e.speaker, e.source, e.date};
		from.removeAll(QString());
		auto *item = new QListWidgetItem(e.text + (from.isEmpty() ? QString() : "\n" + from.join("  ·  ")));
		item->setData(Qt::UserRole, i);
		list->addItem(item);
		if (i == select) {
			list->setCurrentItem(item);
		}
	}
	emit list->currentRowChanged(list->currentRow());
}

void ExcerptsPage::Add(const QString &text)
{
	Edit(-1, text);
}

void ExcerptsPage::Edit(int index, const QString &text)
{
	Excerpt excerpt = index >= 0 ? excerpts[index]
				     : Excerpt{text, lastSpeaker, lastSource,
					       QDate::currentDate().toString("d MMM yyyy")};
	QDialog dialog(this);
	dialog.setWindowTitle(index >= 0 ? tr("Edit excerpt") : tr("New excerpt"));
	dialog.resize(480, 320);
	auto *form = new QFormLayout(&dialog);
	auto *words = new QPlainTextEdit(excerpt.text);
	auto *speaker = new QLineEdit(excerpt.speaker);
	auto *source = new QLineEdit(excerpt.source);
	source->setPlaceholderText(tr("Sermon title or book"));
	form->addRow(tr("Words"), words);
	form->addRow(tr("Speaker or writer"), speaker);
	form->addRow(tr("From"), source);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	AlignForms(&dialog);
	if (dialog.exec() != QDialog::Accepted || words->toPlainText().trimmed().isEmpty()) {
		return;
	}
	excerpt.text = words->toPlainText().trimmed();
	excerpt.speaker = lastSpeaker = speaker->text().trimmed();
	excerpt.source = lastSource = source->text().trimmed();
	if (index < 0) {
		excerpts.push_back(excerpt);
		index = int(excerpts.size()) - 1;
	} else {
		excerpts[index] = excerpt;
	}
	Save();
	search->clear();
	Fill(index);
	presenter->Stage(ExcerptContent(index));
}

void ExcerptsPage::ExportAll()
{
	const QString path = QFileDialog::getSaveFileName(this, tr("Save excerpts"), "excerpts.txt", tr("Text (*.txt)"));
	if (path.isEmpty()) {
		return;
	}
	QString text;
	for (const Excerpt &e : excerpts) {
		QStringList from{e.speaker, e.source, e.date};
		from.removeAll(QString());
		text += e.text + "\n" + from.join(", ") + "\n\n";
	}
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0 || !file.commit()) {
		QMessageBox::warning(this, tr("Save excerpts"), file.errorString());
	}
}

Content ExcerptsPage::ExcerptContent(int index)
{
	Content content;
	if (index < 0 || index >= int(excerpts.size())) {
		return content;
	}
	const Excerpt &excerpt = excerpts[index];
	content.kind = Content::Kind::Slide;
	content.label = tr("Excerpt %1").arg(index + 1);
	content.text = "“" + excerpt.text + "”";
	content.caption = excerpt.speaker;
	content.credit = excerpt.source;
	content.look = Options::Get().Text("ExcerptLook");
	/* Newest first, as listed. */
	content.step = [this, index](int direction) {
		const Content next = ExcerptContent(index - direction);
		if (next.Valid()) {
			presenter->Put(next);
		}
	};
	return content;
}

} // namespace Live
