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
#include "Transcript.hpp"

#include <QElapsedTimer>
#include <QSet>
#include <QWidget>

#include <utility>
#include <future>
#include <memory>
#include <vector>

class QComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QTimer;

namespace Live {

class BiblePage;
class SongsPage;
class SpeechListener;

/* Listens to an audio source and finds the verses and songs in it. */
class ListenPage : public QWidget {
	Q_OBJECT

public:
	ListenPage(Presenter *presenter, BiblePage *bible, SongsPage *songs, QWidget *parent = nullptr);
	~ListenPage() override;

	void Stop();
	bool Listening() const;
	/* What was said, without the times. */
	QString Said() const;
	void RefreshAudioSources();

signals:
	void ListeningChanged(bool listening);
	/* Something new is waiting in the list. */
	void Detected();
	void Excerpt(const QString &text);

private:
	enum class Mode { Off, Suggest, Show };

	Presenter *presenter;
	BiblePage *bible;
	SongsPage *songs;
	SpeechListener *speech;

	QComboBox *audio;
	QComboBox *language;
	QPushButton *listen;
	QProgressBar *level;
	QLabel *status;
	QComboBox *verseMode;
	QComboBox *songMode;
	QListWidget *detections;
	QPlainTextEdit *transcript;
	QTimer *levelTimer;

	Transcript shown, session;
	QString sessionFile;
	QTimer *copyTimer;
	bool copyFailed = false;

	/* The last reference, and the one before the current line: a line is
	 * searched again when it is corrected. */
	Reference spoken, spokenBefore;
	/* Found in the current line already. */
	QSet<QString> lineFound;
	QElapsedTimer clock;
	std::vector<std::pair<qint64, QString>> recent;
	qint64 lastAutomatic = -100000;
	qint64 lastVoice = 0;
	bool ready = false;

	void Toggle();
	void ShowPlan();
	void OnHeard(const QString &text, bool revises);
	bool FindVerses(const QString &text, const QString &added, float atLeast);
	void ShowTranscript();
	QString SpokenLanguage() const;
	void LoadHeardBibles();
	QString heardLanguage;
	std::vector<std::shared_future<std::shared_ptr<Translation>>> heardBibles;
	void Activate(QListWidgetItem *item, bool show);
	void UpdateLevel();
	void SaveTranscript(bool times);
	/* A copy without times of what was said since listening started. */
	void KeepCopy();
	static void OpenCopies();
};

} // namespace Live
