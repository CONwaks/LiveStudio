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

#include <QColor>
#include <QImage>
#include <QObject>
#include <QString>

#include <memory>
#include <vector>

class QTimer;

namespace Live {

constexpr const char *kAlertSourceId = "live_alert_source";

struct Alert {
	QString text;
	QString label; /* in a box at the start, such as "Notice" */
	/* 0 information, 1 attention, 2 urgent */
	int level = 0;
};

struct AlertLook {
	QString font = "Segoe UI Semibold";
	/* Height of the bar and distance to the edge, as shares of the picture */
	double size = 0.085;
	double margin = 0.0;
	bool top = false;
	/* Scrolls from right to left, or stands still. */
	bool scroll = true;
	/* Picture widths in ten seconds */
	int speed = 10;
	/* Times it passes, 0 until it is taken off. */
	int passes = 3;
	/* Seconds, for one that stands still */
	int seconds = 15;
	/* Background of the three levels */
	QColor colors[3] = {QColor(18, 74, 158), QColor(176, 92, 8), QColor(178, 28, 36)};
};

/* A drawn alert. `words` may be wider than the picture and is cut into pieces
 * that a texture can hold. */
struct AlertPicture {
	QImage back;               /* the bar */
	std::vector<QImage> words; /* side by side */
	QImage front;              /* the label, over the words */
	QSize size;                /* of the whole picture */
	double left = 0.0;         /* where the words begin to be hidden */
	double wordsWidth = 0.0;
	double wordsTop = 0.0;
	double speed = 0.0; /* pixels a second, 0 stands still */
	uint64_t start = 0; /* os_gettime_ns() */

	double Offset(uint64_t now) const;
};

/* The alert that is running and the saved ones. UI thread only. */
class AlertStage : public QObject {
	Q_OBJECT

public:
	static AlertStage &Get();

	const Alert &Current() const { return current; }
	bool Running() const { return running; }
	void Start(const Alert &alert);
	void Stop();

	const AlertLook &Look() const { return look; }
	void SetLook(const AlertLook &look);
	const std::vector<Alert> &Saved() const { return saved; }
	void SetSaved(const std::vector<Alert> &alerts);

	std::shared_ptr<AlertPicture> Paint(const Alert &alert, const QSize &size) const;
	/* What the sources show, or null. */
	std::shared_ptr<AlertPicture> PaintCurrent(const QSize &size) const;
	/* One picture of it, for the preview: `offset` is how far it has moved. */
	static QImage Still(const AlertPicture &picture, double offset);

signals:
	void Changed();
	void SavedChanged();
	/* It has passed as often as asked. */
	void Finished();

private:
	AlertStage();
	void Load();
	void Save() const;
	void Schedule();

	Alert current;
	AlertLook look;
	std::vector<Alert> saved;
	QTimer *end;
	uint64_t started = 0;
	bool running = false;
};

void RegisterAlertSource();

} // namespace Live
