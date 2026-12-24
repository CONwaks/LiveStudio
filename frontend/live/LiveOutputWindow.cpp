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

#include "LiveOutputWindow.hpp"
#include "LiveEngine.hpp"

#include <OBSApp.hpp>

#include <QCloseEvent>
#include <QKeyEvent>
#include <QWindow>

#include <algorithm>

#include "moc_LiveOutputWindow.cpp"

LiveOutputWindow::LiveOutputWindow(Live::Engine *engine_, int index_, QScreen *target_)
	: OBSQTDisplay(nullptr, target_ ? (Qt::Window | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint) : Qt::Window),
	  engine(engine_),
	  index(index_),
	  target(target_)
{
	setWindowTitle(tr("Output %1").arg(index + 1));
	setAttribute(Qt::WA_QuitOnClose, false);
	/* An output appearing must never take keyboard focus from the operator. */
	setAttribute(Qt::WA_ShowWithoutActivating);
	windowHandle()->setProperty("isOBSProjectorWindow", true);

	connect(this, &OBSQTDisplay::DisplayCreated, this, [this] {
		obs_display_add_draw_callback(GetDisplay(), Render, this);
		obs_display_set_background_color(GetDisplay(), 0x000000);
	});
	App()->IncrementSleepInhibition();

	if (target) {
		setGeometry(target->geometry());
		setCursor(Qt::BlankCursor);
		showFullScreen();
	} else {
		/* Side by side as far as there is room, not on top of each other. */
		const QRect room = QGuiApplication::primaryScreen()->availableGeometry();
		const QSize size(640, 360);
		resize(size);
		move(room.left() + std::min(40 + index * (size.width() + 10), std::max(0, room.width() - size.width() - 10)),
		     room.top() + 60 + index * 40);
		show();
	}
}

QString LiveOutputWindow::ScreenKey(const QScreen *screen)
{
	/* Two of the same make have the same name. */
	int same = 1;
	for (const QScreen *other : QGuiApplication::screens()) {
		if (other == screen) {
			break;
		}
		same += other->name() == screen->name();
	}
	return same > 1 ? QString("%1 #%2").arg(screen->name()).arg(same) : screen->name();
}

LiveOutputWindow::~LiveOutputWindow()
{
	obs_display_remove_draw_callback(GetDisplay(), Render, this);
	App()->DecrementSleepInhibition();
}

void LiveOutputWindow::closeEvent(QCloseEvent *event)
{
	/* The engine owns and deletes this window. */
	event->ignore();
	QMetaObject::invokeMethod(this, &LiveOutputWindow::Closed, Qt::QueuedConnection);
}

void LiveOutputWindow::keyPressEvent(QKeyEvent *event)
{
	if (event->key() == Qt::Key_Escape) {
		QMetaObject::invokeMethod(this, &LiveOutputWindow::Closed, Qt::QueuedConnection);
		return;
	}
	OBSQTDisplay::keyPressEvent(event);
}

void LiveOutputWindow::Render(void *data, uint32_t cx, uint32_t cy)
{
	auto *window = static_cast<LiveOutputWindow *>(data);
	window->engine->RenderOutput(window->index, cx, cy);
}
