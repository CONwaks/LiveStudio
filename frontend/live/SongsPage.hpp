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
#include "SongLibrary.hpp"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;

namespace Live {

/* The song library and the slides of the chosen song. */
class SongsPage : public QWidget {
	Q_OBJECT

public:
	explicit SongsPage(Presenter *presenter, QWidget *parent = nullptr);

	const SongLibrary &Library() const { return library; }
	/* The first slide of a section of a song. */
	Content Section(const QString &id, int section);
	/* Selects a song so that its slides are listed. */
	void Open(const QString &id);
	/* Moves the slide on air along with the singing. */
	void Follow(const QString &heard);

private:
	Presenter *presenter;
	SongLibrary library;
	Song song;
	std::vector<SongSlide> slides;
	int current = -1;

	QLineEdit *search;
	QComboBox *language;
	QListWidget *songs;
	QLabel *title;
	QListWidget *list;
	QPushButton *edit;
	QPushButton *remove;
	QPushButton *online;
	QPushButton *paste;
	QSpinBox *lines;
	QComboBox *looks;
	QCheckBox *follow;
	QCheckBox *credit;

	void RunSearch();
	void LoadSlides();
	Content SlideContent(int index);
	void Mark(int index);
	bool Edit(Song song);
	void Import();
};

} // namespace Live
