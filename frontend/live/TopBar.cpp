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

#include "TopBar.hpp"
#include "Account.hpp"
#include "PresenterPanel.hpp"
#include "Widgets.hpp"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QResizeEvent>
#include <QTimer>

#include <algorithm>

#include "moc_TopBar.cpp"

namespace Live {

static QString Clock(int seconds)
{
	return QString("%1:%2:%3")
		.arg(seconds / 3600, 2, 10, QChar('0'))
		.arg(seconds / 60 % 60, 2, 10, QChar('0'))
		.arg(seconds % 60, 2, 10, QChar('0'));
}

TopBar::TopBar(QMainWindow *window_) : QWidget(window_), window(window_)
{
	setObjectName("liveTopBar");
	auto *layout = new QHBoxLayout(this);
	layout->setContentsMargins(6, 5, 8, 5);
	layout->setSpacing(6);
	auto button = [&](Glyph glyph, const char *name) {
		auto *result = new GlyphButton(glyph, QString());
		result->setObjectName(name);
		result->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
		layout->addWidget(result);
		return result;
	};
	weak = button(Glyph::Weak, "liveWeak");
	weak->hide();
	connect(weak, &QToolButton::clicked, this, [this] {
		QMessageBox::information(window, tr("Weak internet"),
					 tr("The internet connection is too slow for the stream. LiveStudio lowers the picture "
					    "quality by itself, but viewers may still see it stop and jump.%1\n\n"
					    "What helps:\n"
					    "•  Connect the computer to the router with a cable, or move closer to it.\n"
					    "•  Lower the video bitrate in Settings, Output: 2500 Kbps is enough for 720p.\n"
					    "•  Stream to fewer platforms. Each one needs the full bitrate again.\n"
					    "•  Stop other downloads and uploads on this internet connection.")
						 .arg(lostPercent > 0 ? " " + tr("%1% of the pictures were lost in the last seconds.").arg(lostPercent)
								      : QString()));
	});
	plan = button(Glyph::Star, "liveTopButton");
	plan->setPopupMode(QToolButton::InstantPopup);
	auto *planMenu = new QMenu(plan);
	Account::Get().FillMenu(planMenu);
	plan->setMenu(planMenu);
	plan->setVisible(Account::Get().Available());
	connect(&Account::Get(), &Account::Changed, this, &TopBar::Refresh);
	look = button(Glyph::Moon, "liveTopButton");
	settings = button(Glyph::Settings, "liveTopButton");
	studio = button(Glyph::Studio, "liveTopButton");
	camera = button(Glyph::Camera, "liveTopButton");
	pause = button(Glyph::Pause, "liveTopButton");
	record = button(Glyph::Record, "liveRecord");
	stream = button(Glyph::Live, "liveStream");
	settings->SetTip(tr("Stream, recording and sound settings"));
	connect(look, &QToolButton::clicked, this,
		[] { SetAppearanceMode(AppearanceMode() == "light" ? "dark" : "light"); });
	connect(settings, &QToolButton::clicked, this, &TopBar::SettingsClicked);
	connect(studio, &QToolButton::clicked, this, &TopBar::StudioClicked);
	connect(camera, &QToolButton::clicked, this, &TopBar::CameraClicked);
	connect(pause, &QToolButton::clicked, this, &TopBar::PauseClicked);
	connect(record, &QToolButton::clicked, this, &TopBar::RecordClicked);
	connect(stream, &QToolButton::clicked, this, &TopBar::StreamClicked);

	clock = new QTimer(this);
	clock->setInterval(1000);
	connect(clock, &QTimer::timeout, this, [this] {
		streamSeconds += streaming == Phase::On;
		recordSeconds += recording == Phase::On && !obs_frontend_recording_paused();
		MeasureStream();
		Refresh();
	});
	window->installEventFilter(this);
	window->menuBar()->setCornerWidget(this, Qt::TopRightCorner);
	Refresh();
	show();
}

bool TopBar::eventFilter(QObject *object, QEvent *event)
{
	if (object == window && event->type() == QEvent::Resize) {
		Refresh();
	} else if (object == window && event->type() == QEvent::StyleChange) {
		/* The buttons take on the new style after the window. */
		QTimer::singleShot(0, this, &TopBar::Refresh);
	}
	return QWidget::eventFilter(object, event);
}

void TopBar::OnEvent(obs_frontend_event event)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_STREAMING_STARTING:
		streaming = Phase::Starting;
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
		streaming = Phase::On;
		streamSeconds = 0;
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPING:
		streaming = Phase::Stopping;
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		streaming = Phase::Off;
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STARTING:
		recording = Phase::Starting;
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STARTED:
		recording = Phase::On;
		recordSeconds = 0;
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STOPPING:
		recording = Phase::Stopping;
		break;
	case OBS_FRONTEND_EVENT_RECORDING_STOPPED:
		recording = Phase::Off;
		break;
	case OBS_FRONTEND_EVENT_RECORDING_PAUSED:
	case OBS_FRONTEND_EVENT_RECORDING_UNPAUSED:
	case OBS_FRONTEND_EVENT_VIRTUALCAM_STARTED:
	case OBS_FRONTEND_EVENT_VIRTUALCAM_STOPPED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
	case OBS_FRONTEND_EVENT_THEME_CHANGED:
	case OBS_FRONTEND_EVENT_PROFILE_CHANGED:
		break;
	default:
		return;
	}
	const bool running = streaming == Phase::On || recording == Phase::On;
	if (running != clock->isActive()) {
		running ? clock->start() : clock->stop();
	}
	Refresh();
}

void TopBar::MeasureStream()
{
	OBSOutputAutoRelease output = streaming == Phase::On ? obs_frontend_get_streaming_output() : nullptr;
	if (!output) {
		sent.clear();
		lagged.clear();
		lostPercent = 0;
		return;
	}
	const std::pair<int, int> now{obs_output_get_total_frames(output), obs_output_get_frames_dropped(output)};
	/* Both start again after a reconnect. */
	if (!sent.empty() && (now.first < sent.back().first || now.second < sent.back().second)) {
		sent.clear();
	}
	sent.push_back(now);
	if (sent.size() > 15) {
		sent.pop_front();
	}
	lagged.push_back(obs_output_get_congestion(output) > 0.5f);
	if (lagged.size() > 15) {
		lagged.pop_front();
	}
	const int lost = now.second - sent.front().second;
	const int all = now.first - sent.front().first + lost;
	lostPercent = all > 60 ? lost * 100 / all : 0;
}

bool TopBar::TooSlow() const
{
	return streaming == Phase::On && (lostPercent >= 3 || std::count(lagged.begin(), lagged.end(), true) >= 5);
}

void TopBar::Refresh()
{
	const int width = window->width();
	const bool words = width >= 1240;
	const bool some = width >= 900;
	auto label = [](GlyphButton *button, const QString &text, bool shown) {
		/* The space keeps the words off the icon. */
		button->setText(shown && !text.isEmpty() ? " " + text : QString());
		button->setToolButtonStyle(shown ? Qt::ToolButtonTextBesideIcon : Qt::ToolButtonIconOnly);
	};
	auto state = [](GlyphButton *button, Phase phase) {
		SetState(button, phase == Phase::On ? "on" : phase == Phase::Off ? "off" : "busy");
	};
	weak->setVisible(TooSlow());
	label(weak, tr("Weak internet"), some);
	weak->SetTip(lostPercent >= 3 ? tr("%1% of the pictures are lost. Click for what helps.").arg(lostPercent)
				      : tr("The stream falls behind. Click for what helps."));
	if (Account::Get().Available()) {
		const QString name = Account::Get().PlanName();
		label(plan, name, some);
		plan->SetTip(tr("Your plan: %1").arg(name));
	}
	const bool dark = AppearanceMode() != "light";
	look->SetGlyph(dark ? Glyph::Sun : Glyph::Moon);
	look->SetTip(dark ? tr("Light mode") : tr("Dark mode"));

	const bool studioOn = obs_frontend_preview_program_mode_active();
	label(studio, tr("Studio mode"), words);
	studio->SetTip(studioOn ? tr("Studio mode is on: scenes go to the preview first")
				: tr("Studio mode is off: scenes go straight on air"));
	SetState(studio, studioOn ? "on" : "off");

	const bool cameraOn = obs_frontend_virtualcam_active();
	label(camera, tr("Virtual camera"), words);
	camera->SetTip(cameraOn ? tr("Stop the virtual camera") : tr("Start the virtual camera, for Zoom and similar"));
	SetState(camera, cameraOn ? "on" : "off");

	const bool paused = recording == Phase::On && obs_frontend_recording_paused();
	OBSOutputAutoRelease output = recording == Phase::On ? obs_frontend_get_recording_output() : nullptr;
	pause->setVisible(output && obs_output_can_pause(output));
	pause->SetGlyph(paused ? Glyph::Play : Glyph::Pause);
	pause->SetTip(paused ? tr("Continue recording") : tr("Pause recording"));
	label(pause, QString(), false);

	const QString recordText = recording == Phase::Off        ? tr("Record")
				   : recording == Phase::Starting ? tr("Starting…")
				   : recording == Phase::Stopping ? tr("Saving…")
				   : paused                       ? tr("Paused")
								  : Clock(recordSeconds);
	label(record, recordText, some || recording != Phase::Off);
	record->SetGlyph(recording == Phase::On ? Glyph::Stop : Glyph::Record);
	record->SetTip(recording == Phase::On ? tr("Stop recording") : tr("Start recording"));
	state(record, recording);

	const QString streamText = streaming == Phase::Off        ? tr("Go live")
				   : streaming == Phase::Starting ? tr("Connecting…")
				   : streaming == Phase::Stopping ? tr("Stopping…")
								  : tr("Live") + "  " + Clock(streamSeconds);
	label(stream, streamText, some || streaming != Phase::Off);
	stream->SetTip(streaming == Phase::On ? tr("Stop streaming") : tr("Start streaming"));
	state(stream, streaming);

	/* The menu bar only lays out its corner when its own size changes. */
	for (GlyphButton *button : {weak, plan, look, settings, studio, camera, pause, record, stream}) {
		button->ensurePolished();
		button->updateGeometry();
	}
	layout()->invalidate();
	const QSize wanted = sizeHint();
	if (wanted != size()) {
		adjustSize();
		QResizeEvent resized(window->menuBar()->size(), window->menuBar()->size());
		QCoreApplication::sendEvent(window->menuBar(), &resized);
	}
}

} // namespace Live
