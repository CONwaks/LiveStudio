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

#pragma once

#include "ScriptureLibrary.hpp"

#include <QHash>
#include <QObject>
#include <QSet>

#include <memory>
#include <vector>

class QComboBox;
class QWidget;

namespace Live {

struct Bible {
	QString id;
	QString name;  /* short, shown on screen */
	QString title; /* in full */
	QString language;
	QString notice; /* copyright and licence */
	QString path;
	bool own = false;    /* imported by the user */
	bool online = false; /* licensed, a chapter at a time from the website */
};

/* Every Bible that can be used: those that come with the app, the user's own
 * files, and the licensed ones of the account website. */
class BibleShelf : public QObject {
	Q_OBJECT

public:
	static BibleShelf &Get();

	const std::vector<Bible> &Bibles() const { return bibles; }
	const Bible *Find(const QString &id) const;
	/* The Bible used when nothing else was chosen. */
	QString DefaultId() const;
	std::shared_ptr<Translation> Load(const QString &id, bool searchable) const;

	/* Asks for a file and a name. Returns the new Bible's id, or empty. */
	QString Import(QWidget *parent);
	bool Remove(const QString &id);

	bool HasChapter(const QString &id, int book, int chapter) const;
	QString OnlineVerse(const QString &id, int book, int chapter, int verse) const;
	void FetchChapter(const QString &id, int book, int chapter);

	void Fill(QComboBox *box, const QString &selected, const QString &none = QString()) const;

signals:
	void Changed();
	void ChapterReady(const QString &id, int book, int chapter);
	void ChapterFailed(const QString &id);

private:
	std::vector<Bible> bibles;
	QHash<QString, QHash<int, QString>> chapters;
	QSet<QString> loading;

	BibleShelf();
	void Reload();
	void FetchList();
};

} // namespace Live
