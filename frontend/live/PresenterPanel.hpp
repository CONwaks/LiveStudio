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

class QLabel;
class QMenu;
class QPushButton;
class QToolButton;

namespace Live {

class BiblePage;
class Engine;
class ListenPage;
class MonitorView;
class Presenter;
class RailButton;
class SongsPage;

/* The sidebar: what is ready and on air at the top, pages below. */
class PresenterPanel : public QWidget {
	Q_OBJECT

public:
	PresenterPanel(Engine *engine, Presenter *presenter, QWidget *parent = nullptr);

	ListenPage *Listen() const { return listen; }
	/* Everything gets smaller when the window is low, see resizeEvent. */
	QSize minimumSizeHint() const override { return {QWidget::minimumSizeHint().width(), 470}; }

signals:
	void AddToScene(const char *sourceId, const QString &name);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	Engine *engine;
	Presenter *presenter;
	MonitorView *ready;
	MonitorView *onAir;
	QLabel *readyLabel;
	QLabel *onAirLabel;
	QPushButton *show;
	QPushButton *clear;
	QList<RailButton *> rail;
	ListenPage *listen;
	BiblePage *bible;
	SongsPage *songs;

	QWidget *desk;
	QWidget *locked;

	void Refresh();
	QWidget *LockedPage();
	/* Never takes away what is on air. */
	void ShowPlan();
};

/* "light", "dark" or "system" */
QString AppearanceMode();
void SetAppearanceMode(const QString &mode);
void FillAppearanceMenu(QMenu *menu);

} // namespace Live
