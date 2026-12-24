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

#include "AlertStage.hpp"

#include <QWidget>

class QButtonGroup;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace Live {

class Engine;
class Presenter;

/* A strip that shows how the alert will look and move. */
class AlertPreview : public QWidget {
	Q_OBJECT

public:
	explicit AlertPreview(QWidget *parent = nullptr);
	void SetAlert(const Alert &alert);
	QSize sizeHint() const override { return {320, 56}; }

protected:
	void paintEvent(QPaintEvent *event) override;
	void timerEvent(QTimerEvent *event) override;
	void showEvent(QShowEvent *event) override;
	void hideEvent(QHideEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;

private:
	Alert alert;
	std::shared_ptr<AlertPicture> picture;
	uint64_t since = 0;
	int timer = 0;

	void Redraw();
};

/* Announcements that run along the edge of the picture. */
class AlertsPage : public QWidget {
	Q_OBJECT

public:
	AlertsPage(Engine *engine, Presenter *presenter, QWidget *parent = nullptr);
	/* Puts in a text to look over, for example from the assistant. */
	void Suggest(const QString &text);

private:
	Engine *engine;
	Presenter *presenter;
	QPlainTextEdit *text;
	QLineEdit *label;
	QButtonGroup *levels;
	AlertPreview *preview;
	QPushButton *show;
	QPushButton *stop;
	QListWidget *list;

	Alert Typed() const;
	void Fill();
	void Refresh();
	void EditAlertLook();
};

} // namespace Live
