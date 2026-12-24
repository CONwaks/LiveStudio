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

#include <QWidget>

#include <functional>

class QListWidget;
class QStackedWidget;
class QToolButton;

namespace Live {

/* Book, then chapter, then verses: finds a passage without typing. */
class VersePicker : public QWidget {
	Q_OBJECT

public:
	/* `last` gives the last verse of a chapter, 0 if there is none. */
	VersePicker(std::function<int(int, int)> last, std::function<QString(const Reference &)> text,
		    QWidget *parent = nullptr);
	/* After another Bible was chosen, or a chapter arrived. */
	void Refresh();
	void Open(const Reference &reference);

signals:
	void Picked(const Reference &reference);
	void Activated(const Reference &reference);
	void ChapterOpened(int book, int chapter);

private:
	std::function<int(int, int)> last;
	std::function<QString(const Reference &)> text;
	QToolButton *allBooks;
	QToolButton *bookButton;
	QToolButton *earlier;
	QToolButton *later;
	QStackedWidget *pages;
	QListWidget *books;
	QListWidget *chapters;
	QListWidget *verses;
	int book = 0;
	int chapter = 0;

	void FillBooks();
	void OpenBook(int book);
	void OpenChapter(int chapter);
	void FillVerses();
	void Turn(int direction);
	Reference Selected() const;
};

} // namespace Live
