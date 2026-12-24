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

#include "ServiceTimer.hpp"

#include <QColor>
#include <QImage>
#include <QObject>

class QVariantAnimation;

namespace Live {

constexpr const char *kTimerSourceId = "live_timer_source";

struct TimerLook {
	QString font = "Segoe UI Semibold";
	QColor normal = QColor(246, 241, 231);
	QColor warning = QColor(255, 184, 54);
	QColor over = QColor(255, 75, 69);
	QColor background = QColor(18, 38, 58);
	/* Lets the timer be keyed over video. */
	bool transparent = false;
	bool showName = true;
	bool showBar = true;
	/* 0 top left, 1 top right, 2 bottom left, 3 bottom right */
	int corner = 1;
	/* Move to the corner while scripture, a song or a slide is shown. */
	bool glide = true;
	/* Digit height as a share of the picture */
	double size = 0.34;
};

/* The running order, its look and where the timer sits. UI thread only. */
class TimerStage : public QObject {
	Q_OBJECT

public:
	static TimerStage &Get();

	ServiceTimer &Timer() { return *timer; }
	const TimerLook &Look() const { return look; }
	void SetLook(const TimerLook &look);
	void SetParts(const std::vector<TimerPart> &parts);
	/* Something else went on screen, or was cleared. */
	void SetCompact(bool compact);
	/* A short note under the digits, for the speaker. */
	void SetMessage(const QString &message);
	QString Message() const { return message; }

	/* `place`: "" follows the stage, "full" stays large, "corner" small. */
	QImage Render(const QString &place, const QSize &size) const;

signals:
	void Changed();

private:
	TimerStage();
	void Load();
	void Save() const;

	ServiceTimer *timer;
	TimerLook look;
	QString message;
	QVariantAnimation *glide;
	double position = 0.0; /* 0 full, 1 corner */
	bool compact = false;
};

void RegisterTimerSource();

} // namespace Live
