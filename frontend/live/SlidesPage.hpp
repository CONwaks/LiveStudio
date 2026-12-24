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

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;

namespace Live {

/* Announcement and sermon slides: written here, or from pictures, PDF and
 * PowerPoint files. */
class SlidesPage : public QWidget {
	Q_OBJECT

public:
	explicit SlidesPage(Presenter *presenter, QWidget *parent = nullptr);
	~SlidesPage() override;
	/* A new set, from texts with a title in the first line, or without. */
	bool Make(const QString &name, const QStringList &texts, bool titled);

private:
	struct Slide {
		QString title;
		QString body;
		QString picture; /* file name inside the deck folder */
		QString look;    /* theme, empty for the usual one */
	};
	Presenter *presenter;
	std::vector<Slide> slides;
	std::thread worker;
	std::atomic<bool> cancel{false};

	QComboBox *decks;
	QListWidget *list;
	QComboBox *looks;
	QLabel *status;
	QPushButton *import;

	QString Folder() const;
	void LoadDecks(const QString &select = QString());
	void LoadDeck();
	void SaveDeck();
	QString NewDeck(const QString &suggestion);
	void EditText(int index, Slide slide = {});
	void Import();
	void ImportFinished(const QString &deck, const QString &error);
	Content SlideContent(int index);
};

} // namespace Live
