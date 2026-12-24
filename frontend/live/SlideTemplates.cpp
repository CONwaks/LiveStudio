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

#include "Presenter.hpp"
#include "ScriptureSource.hpp"
#include "SlideTemplates.hpp"
#include "Widgets.hpp"

#include <OBSApp.hpp>
#include <qt-wrappers.hpp>

#include <QComboBox>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QVBoxLayout>

#include <algorithm>

namespace Live {

static QString Tr(const char *text)
{
	return QCoreApplication::translate("Live", text);
}

static QString FilePath()
{
	BPtr<char> folder = GetAppConfigPathPtr("live-studio");
	os_mkdirs(folder);
	return QT_UTF8(folder) + "/slide-templates.json";
}

static std::vector<SlideText> OwnTemplates()
{
	std::vector<SlideText> result;
	QFile file(FilePath());
	if (file.open(QIODevice::ReadOnly)) {
		for (const QJsonValue &value : QJsonDocument::fromJson(file.readAll()).array()) {
			result.push_back({value["name"].toString(), value["title"].toString(), value["body"].toString(),
					  value["look"].toString(), true});
		}
	}
	return result;
}

static bool SaveOwn(const std::vector<SlideText> &templates)
{
	QJsonArray entries;
	for (const SlideText &t : templates) {
		entries.append(QJsonObject{{"name", t.name}, {"title", t.title}, {"body", t.body}, {"look", t.look}});
	}
	QSaveFile file(FilePath());
	const QByteArray data = QJsonDocument(entries).toJson();
	return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}

std::vector<SlideText> SlideTemplates()
{
	std::vector<SlideText> result = OwnTemplates();
	for (const SlideText &entry : std::initializer_list<SlideText>{
		     {Tr("Welcome"), Tr("Welcome home"), Tr("We are glad you are here.\nThe service begins shortly."),
		      "Royal Welcome"},
		     {Tr("Sermon title"), Tr("Sermon title"), Tr("Speaker's name\nMain scripture"), "Sermon Night"},
		     {Tr("Sermon points"), Tr("Key points"),
		      Tr("1.  First point\n2.  Second point\n3.  Third point"), "Notice Board"},
		     {Tr("Announcement"), Tr("Announcement"), Tr("What is happening\nDay, time and place"),
		      "Clean Paper"},
		     {Tr("Event"), Tr("Name of the event"),
		      Tr("Saturday 1 January, 10:00 am\nMain auditorium\nInvite a friend"), "Golden Hour"},
		     {Tr("Offering"), Tr("Giving"),
		      Tr("Bank: your bank\nAccount name: your church\nAccount number: 0000000000"), "Evergreen"},
		     {Tr("Prayer points"), Tr("Let us pray"),
		      Tr("•  For our families\n•  For our nation\n•  For the sick"), "Royal Welcome"},
		     {Tr("Order of service"), Tr("Order of service"),
		      Tr("Opening prayer\nPraise and worship\nThe Word\nOffering\nAnnouncements\nClosing"),
		      "Clean Paper"},
		     {Tr("Celebration"), Tr("Happy birthday!"), Tr("Name of the celebrant\nWith love from all of us"),
		      "Golden Hour"},
		     {Tr("Closing"), Tr("Thank you for coming"),
		      Tr("Join us again next Sunday\nFollow us online: @yourchurch"), "Evergreen"},
	     }) {
		result.push_back(entry);
	}
	return result;
}

bool SaveSlideTemplate(const SlideText &slide)
{
	std::vector<SlideText> own = OwnTemplates();
	own.erase(std::remove_if(own.begin(), own.end(), [&](const SlideText &t) { return t.name == slide.name; }),
		  own.end());
	own.push_back(slide);
	return SaveOwn(own);
}

static QPixmap Picture(const SlideText &slide, const QString &usualLook, const QSize &size)
{
	Content content;
	content.kind = Content::Kind::Slide;
	content.caption = slide.body.isEmpty() ? QString() : slide.title;
	content.text = slide.body.isEmpty() ? slide.title : slide.body;
	content.look = slide.look.isEmpty() ? usualLook : slide.look;
	QPixmap result(size);
	result.fill(QColor(80, 80, 80));
	QPainter painter(&result);
	painter.drawImage(0, 0, content.Paint(QSize(1280, 720)).scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation));
	return result;
}

bool ChooseTemplate(QWidget *parent, SlideText *slide)
{
	QDialog dialog(parent);
	dialog.setWindowTitle(Tr("Slide templates"));
	dialog.resize(700, 560);
	auto *layout = new QVBoxLayout(&dialog);
	layout->addWidget(new QLabel(Tr("Choose a template, change its words, and save it as a new slide.")));
	auto *list = new QListWidget();
	list->setAccessibleName(Tr("Slide templates"));
	list->setViewMode(QListView::IconMode);
	list->setIconSize(QSize(192, 108));
	list->setGridSize(QSize(208, 140));
	list->setResizeMode(QListView::Adjust);
	list->setMovement(QListView::Static);
	layout->addWidget(list, 1);
	std::vector<SlideText> templates;
	auto fill = [&] {
		templates = SlideTemplates();
		list->clear();
		for (const SlideText &entry : templates) {
			list->addItem(new QListWidgetItem(QIcon(Picture(entry, QString(), QSize(192, 108))), entry.name));
		}
		list->setCurrentRow(0);
	};
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
	auto *use = buttons->addButton(Tr("Use template"), QDialogButtonBox::AcceptRole);
	auto *remove = buttons->addButton(Tr("Delete template"), QDialogButtonBox::DestructiveRole);
	use->setObjectName("livePrimary");
	layout->addWidget(buttons);
	QObject::connect(list, &QListWidget::currentRowChanged, &dialog, [&](int row) {
		use->setEnabled(row >= 0);
		remove->setVisible(row >= 0 && templates[row].own);
	});
	QObject::connect(list, &QListWidget::itemDoubleClicked, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
		const QString name = templates[list->currentRow()].name;
		if (QMessageBox::question(&dialog, Tr("Delete template"), Tr("Delete \"%1\"?").arg(name)) ==
		    QMessageBox::Yes) {
			std::vector<SlideText> own = OwnTemplates();
			own.erase(std::remove_if(own.begin(), own.end(),
						 [&](const SlideText &t) { return t.name == name; }),
				  own.end());
			SaveOwn(own);
			fill();
		}
	});
	fill();
	if (dialog.exec() != QDialog::Accepted || list->currentRow() < 0) {
		return false;
	}
	*slide = templates[list->currentRow()];
	return true;
}

bool EditSlide(QWidget *parent, const QString &heading, SlideText *slide, const QString &usualLook)
{
	QDialog dialog(parent);
	dialog.setWindowTitle(heading);
	auto *layout = new QVBoxLayout(&dialog);
	auto *row = new QHBoxLayout();
	auto *form = new QFormLayout();
	auto *title = new QLineEdit(slide->title);
	auto *body = new QPlainTextEdit(slide->body);
	body->setMinimumSize(300, 200);
	auto *look = new QComboBox();
	FillLooks(look, slide->look, true);
	look->setItemText(0, Tr("Same theme as other slides"));
	form->addRow(Tr("Heading"), title);
	form->addRow(Tr("Text"), body);
	form->addRow(Tr("Theme"), look);
	row->addLayout(form);
	auto *picture = new QLabel();
	picture->setFixedSize(480, 270);
	row->addWidget(picture, 0, Qt::AlignTop);
	layout->addLayout(row);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
	auto *save = buttons->addButton(Tr("Save slide"), QDialogButtonBox::AcceptRole);
	save->setObjectName("livePrimary");
	auto *keep = buttons->addButton(Tr("Save as template…"), QDialogButtonBox::ActionRole);
	layout->addWidget(buttons);

	auto update = [&] {
		slide->title = title->text().trimmed();
		slide->body = body->toPlainText().trimmed();
		slide->look = look->currentData().toString();
		save->setEnabled(!slide->title.isEmpty() || !slide->body.isEmpty());
		picture->setPixmap(Picture(*slide, usualLook, picture->size()));
	};
	QObject::connect(title, &QLineEdit::textChanged, &dialog, update);
	QObject::connect(body, &QPlainTextEdit::textChanged, &dialog, update);
	QObject::connect(look, &QComboBox::activated, &dialog, update);
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	QObject::connect(keep, &QPushButton::clicked, &dialog, [&] {
		bool accepted = false;
		SlideText copy = *slide;
		copy.name = QInputDialog::getText(&dialog, Tr("Save as template"), Tr("Name of the template:"),
						  QLineEdit::Normal, slide->title, &accepted)
				    .trimmed();
		if (accepted && !copy.name.isEmpty() && !SaveSlideTemplate(copy)) {
			QMessageBox::warning(&dialog, Tr("Save as template"), Tr("The file could not be saved."));
		}
	});
	update();
	return dialog.exec() == QDialog::Accepted;
}

} // namespace Live
