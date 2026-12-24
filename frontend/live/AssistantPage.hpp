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

#include <QPointer>
#include <QStringList>
#include <QWidget>

class QComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QNetworkReply;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QStackedWidget;

namespace Live {

class BiblePage;
class ListenPage;
class Presenter;

/* Writes sermon points, slides, announcements and translations from a text.
 * The text goes out only when the button is pressed. Finding the passages a
 * text mentions happens on this computer. */
class AssistantPage : public QWidget {
	Q_OBJECT

public:
	AssistantPage(Presenter *presenter, BiblePage *bible, ListenPage *listen, QWidget *parent = nullptr);

signals:
	void Excerpt(const QString &text);
	void Slides(const QString &name, const QStringList &texts, bool titled);
	void Announcement(const QString &text);

protected:
	void showEvent(QShowEvent *event) override;

private:
	Presenter *presenter;
	BiblePage *bible;
	QPointer<QNetworkReply> running;
	/* The task that the result belongs to. */
	QString done;

	QComboBox *task;
	QComboBox *language;
	QPlainTextEdit *text;
	QPushButton *write;
	QLabel *notice;
	QProgressBar *busy;
	QLabel *status;
	QStackedWidget *results;
	QPlainTextEdit *result;
	QListWidget *verses;
	QPushButton *slides;
	QPushButton *excerpt;
	QPushButton *alert;
	QPushButton *copy;
	QPushButton *save;

	QString Task() const;
	void Update();
	void CheckLeft();
	void Write();
	void Finish(const QString &answer);
	void FindMentioned();
	void AddVerses(const QString &reference, const QString &reason);
	void Use(QListWidgetItem *item, bool show);
	void MakeSlides();
	void Save();
	QString Answer() const;
};

} // namespace Live
