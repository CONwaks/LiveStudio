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

#include <obs-frontend-api.h>

#include <QWidget>

#include <deque>
#include <utility>

class QMainWindow;
class QTimer;

namespace Live {

class GlyphButton;

/* The buttons that matter during a service, at the end of the menu bar. */
class TopBar : public QWidget {
	Q_OBJECT

public:
	explicit TopBar(QMainWindow *window);
	void OnEvent(obs_frontend_event event);

signals:
	void StreamClicked();
	void RecordClicked();
	void PauseClicked();
	void CameraClicked();
	void StudioClicked();
	void SettingsClicked();

protected:
	bool eventFilter(QObject *object, QEvent *event) override;

private:
	enum class Phase { Off, Starting, On, Stopping };

	QMainWindow *window;
	GlyphButton *studio;
	GlyphButton *camera;
	GlyphButton *pause;
	GlyphButton *record;
	GlyphButton *stream;
	GlyphButton *look;
	GlyphButton *settings;
	GlyphButton *plan;
	GlyphButton *weak;
	QTimer *clock;
	Phase streaming = Phase::Off;
	Phase recording = Phase::Off;
	int streamSeconds = 0;
	int recordSeconds = 0;
	/* Pictures sent and lost in all, one entry for each of the last
	 * seconds. */
	std::deque<std::pair<int, int>> sent;
	int lostPercent = 0;
	/* Whether the stream lagged in each of those seconds. With the automatic
	 * bitrate that comes long before pictures are lost. */
	std::deque<bool> lagged;
	bool TooSlow() const;

	void MeasureStream();

	void Refresh();
};

} // namespace Live
