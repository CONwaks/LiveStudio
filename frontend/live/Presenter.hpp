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

#include <obs.hpp>

#include <QImage>
#include <QObject>
#include <QString>

#include <functional>

namespace Live {

class Engine;
struct Alert;

/* Something that can be put on screen: a verse, a lyric or a slide. */
struct Content {
	enum class Kind { None, Scripture, Song, Slide };

	Kind kind = Kind::None;
	QString label;   /* for the operator */
	QString caption; /* shown with the text */
	QString text;
	QString credit;
	QString rights; /* a licensed text's copyright line, in small print */
	QString look; /* theme, empty for the active one */
	QImage picture;
	/* Moves to the next (1) or previous (-1) item. */
	std::function<void(int)> step;

	bool Valid() const { return kind != Kind::None; }
	QImage Paint(const QSize &size) const;
};

/* What is ready and what is on air, and on which overlay it is shown. The
 * pages of the sidebar only hand over content. */
class Presenter : public QObject {
	Q_OBJECT

public:
	explicit Presenter(Engine *engine, QObject *parent = nullptr);
	/* Drops the sources before libobs shuts down. */
	void Release();

	const Content &Staged() const { return staged; }
	const Content &OnAir() const { return live; }
	void Stage(const Content &content);
	void Show(const Content &content);
	void ShowStaged();
	/* Shows it if something is on air already, otherwise makes it ready. */
	void Put(const Content &content);
	void Clear();
	void Step(int direction);

	/* Overlay channel, or -1 to only feed sources placed in scenes. */
	int Route() const { return route; }
	void SetRoute(int overlay);
	int TimerRoute() const { return timerRoute; }
	void SetTimerRoute(int overlay);
	bool TimerShown() const;
	void ShowTimer(bool show);
	int AlertRoute() const { return alertRoute; }
	void SetAlertRoute(int overlay);
	void ShowAlert(const Alert &alert);
	void ClearAlert();

signals:
	void Changed();

private:
	Engine *engine;
	Content staged;
	Content live;
	OBSSourceAutoRelease content;
	OBSSourceAutoRelease timer;
	OBSSourceAutoRelease alert;
	int route = 0;
	int timerRoute = 3;
	int alertRoute = 2;

	bool Showing(obs_source_t *source, int overlay) const;
};

} // namespace Live
