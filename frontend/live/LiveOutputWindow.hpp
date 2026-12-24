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

#include <widgets/OBSQTDisplay.hpp>

#include <QPointer>
#include <QScreen>

namespace Live {
class Engine;
}

/* A borderless full screen (or, without a target screen, resizable) window
 * showing one of the independent outputs. */
class LiveOutputWindow : public OBSQTDisplay {
	Q_OBJECT

public:
	LiveOutputWindow(Live::Engine *engine, int index, QScreen *target);
	~LiveOutputWindow() override;

	QScreen *Target() const { return target; }
	/* What a screen is remembered by. */
	static QString ScreenKey(const QScreen *screen);

signals:
	void Closed();

protected:
	void closeEvent(QCloseEvent *event) override;
	void keyPressEvent(QKeyEvent *event) override;

private:
	static void Render(void *data, uint32_t cx, uint32_t cy);

	Live::Engine *engine;
	int index;
	QPointer<QScreen> target;
};
