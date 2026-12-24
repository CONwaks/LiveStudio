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
#include "ScriptureLibrary.hpp"

#include <QWidget>

#include <memory>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;

namespace Live {

class VersePicker;

/* Finds Bible passages by reference or by words. */
class BiblePage : public QWidget {
	Q_OBJECT

public:
	explicit BiblePage(Presenter *presenter, QWidget *parent = nullptr);

	const Translation *Text() const { return translation.get(); }
	/* Obeys "switch to King James Version". */
	bool SwitchBible(const QString &spoken);
	/* Not valid when this Bible does not have the passage. */
	Content Passage(const Reference &reference, int from = 0);

private:
	Presenter *presenter;
	/* Searched, and shown unless the chosen Bible is an online one. */
	std::shared_ptr<Translation> translation;
	std::shared_ptr<Translation> secondText;
	QString mainId, secondId, localId;
	QComboBox *translations;
	QComboBox *seconds;
	VersePicker *picker;
	QLineEdit *search;
	QListWidget *results;
	QListWidget *queue;
	QCheckBox *follow;
	QComboBox *looks;
	QLabel *status;
	Reference picked;

	void LoadBibles();
	void Redraw();
	void Fetch(int book, int chapter);
	QString MainText(const Reference &reference) const;
	void RunSearch();
	void AddItem(QListWidget *list, const Reference &reference);
	void Pick(const Reference &reference);
	void ConnectList(QListWidget *list);
};

} // namespace Live
