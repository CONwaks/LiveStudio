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

#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

namespace Live {

class Engine;
class Presenter;

/* Running order and timer controls. */
class TimerPage : public QWidget {
	Q_OBJECT

public:
	TimerPage(Engine *engine, Presenter *presenter, QWidget *parent = nullptr);

private:
	Engine *engine;
	Presenter *presenter;
	QLabel *name;
	QLabel *digits;
	QPushButton *start;
	QPushButton *previous;
	QPushButton *next;
	QPushButton *reset;
	QPushButton *show;
	QComboBox *route;
	QTableWidget *table;
	QLineEdit *message;
	int shownState = -1;

	void Refresh();
	void LoadTable();
	void EditPart(int row);
	void PasteList();
	void EditTimerLook();
};

} // namespace Live
