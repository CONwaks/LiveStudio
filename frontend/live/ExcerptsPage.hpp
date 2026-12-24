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

#include "Presenter.hpp"

#include <QWidget>

#include <vector>

class QComboBox;
class QLineEdit;
class QListWidget;

namespace Live {

/* Quotations from sermons and books, kept to be shown again. */
class ExcerptsPage : public QWidget {
	Q_OBJECT

public:
	explicit ExcerptsPage(Presenter *presenter, QWidget *parent = nullptr);
	/* Opens a new excerpt with this text for checking. */
	void Add(const QString &text);

private:
	struct Excerpt {
		QString text;
		QString speaker;
		QString source;
		QString date;
	};
	Presenter *presenter;
	std::vector<Excerpt> excerpts;
	QLineEdit *search;
	QListWidget *list;
	QComboBox *looks;
	QString lastSpeaker;
	QString lastSource;

	void Load();
	void Save();
	void Fill(int select = -1);
	void Edit(int index, const QString &text = QString());
	void ExportAll();
	int Current() const;
	Content ExcerptContent(int index);
};

} // namespace Live
