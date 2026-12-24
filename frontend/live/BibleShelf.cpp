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

#include <OBSApp.hpp>
#include <qt-wrappers.hpp>
#include <utility/platform.hpp>

#include <QComboBox>
#include <QDir>
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkReply>
#include <QRegularExpression>

#include <algorithm>

#include "moc_BibleShelf.cpp"

namespace Live {

static QString OwnFolder()
{
	BPtr<char> path = GetAppConfigPathPtr("live-studio/bibles");
	os_mkdirs(path);
	return QT_UTF8(path);
}

static QString ChapterKey(const QString &id, int book, int chapter)
{
	return QString("%1/%2/%3").arg(id).arg(book).arg(chapter);
}

BibleShelf &BibleShelf::Get()
{
	static BibleShelf shelf;
	return shelf;
}

BibleShelf::BibleShelf()
{
	Reload();
	connect(&Account::Get(), &Account::Changed, this, &BibleShelf::FetchList);
	FetchList();
}

void BibleShelf::Reload()
{
	bibles.erase(std::remove_if(bibles.begin(), bibles.end(), [](const Bible &bible) { return !bible.online; }),
		     bibles.end());
	std::vector<Bible> local;
	for (const QFileInfo &file : QDir(OwnFolder()).entryInfoList({"*.tsv"}, QDir::Files, QDir::Name)) {
		Bible bible;
		bible.id = bible.name = bible.title = file.completeBaseName();
		bible.path = file.absoluteFilePath();
		bible.notice = tr("Imported by you. Check that your church may show it.");
		bible.own = true;
		local.push_back(bible);
	}
	std::string catalog;
	if (GetDataFilePath("bibles/bibles.json", catalog)) {
		QFile file(QString::fromStdString(catalog));
		if (file.open(QIODevice::ReadOnly)) {
			const QDir folder = QFileInfo(file).dir();
			for (const QJsonValue &value : QJsonDocument::fromJson(file.readAll()).array()) {
				const QJsonObject entry = value.toObject();
				Bible bible;
				bible.id = "file:" + entry["file"].toString();
				bible.name = entry["short"].toString();
				bible.title = entry["name"].toString();
				bible.language = entry["language"].toString();
				bible.notice = entry["notice"].toString();
				const QString license = entry["license"].toString();
				if (license != "Public domain") {
					bible.notice += "\n" + tr("Licence: %1").arg(license);
				}
				bible.path = folder.filePath(entry["file"].toString());
				if (QFile::exists(bible.path)) {
					local.push_back(bible);
				}
			}
		}
	}
	bibles.insert(bibles.begin(), local.begin(), local.end());
}

const Bible *BibleShelf::Find(const QString &id) const
{
	for (const Bible &bible : bibles) {
		if (bible.id == id) {
			return &bible;
		}
	}
	return nullptr;
}

QString BibleShelf::DefaultId() const
{
	for (const Bible &bible : bibles) {
		if (bible.name == "KJV") {
			return bible.id;
		}
	}
	return bibles.empty() ? QString() : bibles.front().id;
}

std::shared_ptr<Translation> BibleShelf::Load(const QString &id, bool searchable) const
{
	const Bible *bible = Find(id);
	return bible && !bible->online ? Translation::LoadStored(bible->path, searchable) : nullptr;
}

QString BibleShelf::Import(QWidget *parent)
{
	const QString path = QFileDialog::getOpenFileName(parent, tr("Import Bible"), QString(),
							  tr("Bible files (*.json *.csv *.tsv *.xml *.txt)"));
	if (path.isEmpty()) {
		return {};
	}
	QString error;
	parent->setCursor(Qt::WaitCursor);
	auto imported = Translation::Import(path, &error);
	parent->unsetCursor();
	if (!imported) {
		QMessageBox::warning(parent, tr("Import Bible"), error);
		return {};
	}
	bool accepted = false;
	QString name = QInputDialog::getText(parent, tr("Import Bible"),
					     tr("%1 verses found. Name shown on screen:").arg(imported->VerseCount()),
					     QLineEdit::Normal, imported->name, &accepted)
			       .trimmed();
	name.remove(QRegularExpression("[\\\\/:*?\"<>|]"));
	if (!accepted || name.isEmpty()) {
		return {};
	}
	const QString target = QDir(OwnFolder()).filePath(name + ".tsv");
	if (QFile::exists(target) && QMessageBox::question(parent, tr("Import Bible"),
							   tr("Replace the existing \"%1\"?").arg(name)) !=
					     QMessageBox::Yes) {
		return {};
	}
	imported->name = name;
	if (!imported->Store(target)) {
		QMessageBox::warning(parent, tr("Import Bible"), tr("The file could not be saved."));
		return {};
	}
	Reload();
	emit Changed();
	return name;
}

bool BibleShelf::Remove(const QString &id)
{
	const Bible *bible = Find(id);
	if (!bible || !bible->own || !QFile::moveToTrash(bible->path)) {
		return false;
	}
	Reload();
	emit Changed();
	return true;
}

void BibleShelf::FetchList()
{
	auto clear = [this] {
		const auto online = std::remove_if(bibles.begin(), bibles.end(),
						   [](const Bible &bible) { return bible.online; });
		const bool any = online != bibles.end();
		bibles.erase(online, bibles.end());
		return any;
	};
	if (!Account::Get().SignedIn()) {
		chapters.clear();
		if (clear()) {
			emit Changed();
		}
		return;
	}
	QNetworkReply *reply = Account::Get().Fetch("bibles");
	connect(reply, &QNetworkReply::finished, this, [this, reply, clear] {
		if (reply->error() != QNetworkReply::NoError) {
			return;
		}
		clear();
		static const QRegularExpression safe("^[A-Za-z0-9-]+$");
		for (const QJsonValue &value : QJsonDocument::fromJson(reply->readAll()).object()["bibles"].toArray()) {
			const QJsonObject entry = value.toObject();
			const QString id = entry["id"].toString();
			if (!safe.match(id).hasMatch()) {
				continue;
			}
			Bible bible;
			bible.id = "web:" + id;
			bible.name = entry["abbreviation"].toString();
			bible.title = entry["name"].toString();
			bible.notice = entry["copyright"].toString();
			bible.online = true;
			bibles.push_back(bible);
		}
		emit Changed();
	});
}

bool BibleShelf::HasChapter(const QString &id, int book, int chapter) const
{
	return chapters.contains(ChapterKey(id, book, chapter));
}

QString BibleShelf::OnlineVerse(const QString &id, int book, int chapter, int verse) const
{
	return chapters.value(ChapterKey(id, book, chapter)).value(verse);
}

void BibleShelf::FetchChapter(const QString &id, int book, int chapter)
{
	const QString key = ChapterKey(id, book, chapter);
	if (chapters.contains(key) || loading.contains(key)) {
		return;
	}
	loading.insert(key);
	QNetworkReply *reply = Account::Get().Fetch(QString("bibles/%1/%2/%3").arg(id.mid(4)).arg(book).arg(chapter));
	connect(reply, &QNetworkReply::finished, this, [this, reply, key, id, book, chapter] {
		loading.remove(key);
		QHash<int, QString> verses;
		if (reply->error() == QNetworkReply::NoError) {
			for (const QJsonValue &value :
			     QJsonDocument::fromJson(reply->readAll()).object()["verses"].toArray()) {
				verses.insert(value["verse"].toInt(), value["text"].toString());
			}
		}
		if (verses.isEmpty()) {
			emit ChapterFailed(id);
			return;
		}
		/* Kept only while the app runs: publishers want it refreshed. */
		chapters.insert(key, verses);
		emit ChapterReady(id, book, chapter);
	});
}

void BibleShelf::Fill(QComboBox *box, const QString &selected, const QString &none) const
{
	const QSignalBlocker blocker(box);
	box->clear();
	if (!none.isEmpty()) {
		box->addItem(none, QString());
	}
	for (const Bible &bible : bibles) {
		const QString text = bible.title == bible.name || bible.title.startsWith(bible.name)
					     ? bible.title
					     : bible.name + "  ·  " + bible.title;
		box->addItem(text, bible.id);
		box->setItemData(box->count() - 1, bible.notice, Qt::ToolTipRole);
	}
	box->setCurrentIndex(std::max(0, box->findData(selected)));
}

} // namespace Live
