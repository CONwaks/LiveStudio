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

#include "Presenter.hpp"
#include "Account.hpp"
#include "AlertStage.hpp"
#include "LiveEngine.hpp"
#include "ScriptureSource.hpp"
#include "TimerStage.hpp"

#include <OBSApp.hpp>

#include <QTimer>

#include <algorithm>

#include "moc_Presenter.cpp"

namespace Live {

QImage Content::Paint(const QSize &size) const
{
	if (!Valid()) {
		return {};
	}
	if (!picture.isNull()) {
		return ScriptureStage::PaintPicture(picture, size);
	}
	const ScriptureStage &stage = ScriptureStage::Get();
	return ScriptureStage::Paint(stage.Theme(look.isEmpty() ? stage.ActiveTheme() : look), size, caption, text,
				     credit, rights);
}

Presenter::Presenter(Engine *engine_, QObject *parent) : QObject(parent), engine(engine_)
{
	config_t *config = App()->GetUserConfig();
	config_set_default_int(config, "LiveStudio", "ContentOverlay", 0);
	config_set_default_int(config, "LiveStudio", "TimerOverlay", 3);
	config_set_default_int(config, "LiveStudio", "AlertOverlay", 2);
	alertRoute = std::clamp(int(config_get_int(config, "LiveStudio", "AlertOverlay")), 0, kOverlayCount - 1);
	route = std::clamp(int(config_get_int(config, "LiveStudio", "ContentOverlay")), -1, kOverlayCount - 1);
	timerRoute = std::clamp(int(config_get_int(config, "LiveStudio", "TimerOverlay")), 0, kOverlayCount - 1);
	content = obs_source_create_private(kScriptureSourceId, "Scripture, songs and slides", nullptr);
	timer = obs_source_create_private(kTimerSourceId, "Timer", nullptr);
	alert = obs_source_create_private(kAlertSourceId, "Alert", nullptr);
	connect(engine, &Engine::OverlaysChanged, this, &Presenter::Changed);
	connect(&AlertStage::Get(), &AlertStage::Finished, this, &Presenter::ClearAlert);
}

void Presenter::Release()
{
	disconnect(engine, nullptr, this, nullptr);
	disconnect(&AlertStage::Get(), nullptr, this, nullptr);
	content = nullptr;
	timer = nullptr;
	alert = nullptr;
}

void Presenter::SetAlertRoute(int overlay)
{
	const bool running = AlertStage::Get().Running();
	if (overlay != alertRoute) {
		engine->DropGuest(alertRoute, alert);
	}
	alertRoute = std::clamp(overlay, 0, kOverlayCount - 1);
	config_set_int(App()->GetUserConfig(), "LiveStudio", "AlertOverlay", alertRoute);
	if (running && !Showing(alert, alertRoute)) {
		engine->ShowGuest(alertRoute, alert);
	}
	emit Changed();
}

void Presenter::ShowAlert(const Alert &next)
{
	if (next.text.trimmed().isEmpty() ||
	    !Account::Get().Check(Account::Get().Allowed().service, tr("Scrolling alerts"), "Silver")) {
		return;
	}
	AlertStage::Get().Start(next);
	if (!Showing(alert, alertRoute)) {
		engine->ShowGuest(alertRoute, alert);
	}
	emit Changed();
}

void Presenter::ClearAlert()
{
	engine->DropGuest(alertRoute, alert);
	AlertStage::Get().Stop();
	emit Changed();
}

bool Presenter::Showing(obs_source_t *source, int overlay) const
{
	return source && overlay >= 0 && engine->OverlayLive(overlay) && engine->OverlaySource(overlay) == source;
}

void Presenter::Stage(const Content &next)
{
	staged = next;
	emit Changed();
}

void Presenter::Show(const Content &next)
{
	if (!next.Valid() ||
	    !Account::Get().Check(Account::Get().Allowed().service, tr("Showing verses, songs and slides"), "Silver")) {
		return;
	}
	staged = live = next;
	ScriptureStage &stage = ScriptureStage::Get();
	if (next.picture.isNull()) {
		stage.Show(next.caption, next.text, next.credit, next.look, next.rights);
	} else {
		stage.ShowPicture(next.picture);
	}
	if (route >= 0 && !Showing(content, route)) {
		engine->ShowGuest(route, content);
	}
	TimerStage::Get().SetCompact(true);
	emit Changed();
}

void Presenter::Put(const Content &next)
{
	if (live.Valid()) {
		Show(next);
	} else {
		Stage(next);
	}
}

void Presenter::ShowStaged()
{
	Show(staged);
}

void Presenter::Clear()
{
	int delay = 0;
	for (int i = 0; i < kOverlayCount; i++) {
		if (Showing(content, i)) {
			delay = std::max(delay, engine->OverlayFade(i));
		}
		engine->DropGuest(i, content);
	}
	live = Content();
	TimerStage::Get().SetCompact(false);
	/* Keep the text up until the overlay has faded away. */
	QTimer::singleShot(delay, this, [this] {
		if (!live.Valid()) {
			ScriptureStage::Get().Hide();
		}
	});
	emit Changed();
}

void Presenter::Step(int direction)
{
	/* A copy: stepping replaces the content that owns the function. */
	const auto step = live.Valid() ? live.step : staged.step;
	if (step) {
		step(direction);
	}
}

void Presenter::SetRoute(int overlay)
{
	if (route >= 0 && overlay != route) {
		engine->DropGuest(route, content);
	}
	route = overlay;
	config_set_int(App()->GetUserConfig(), "LiveStudio", "ContentOverlay", route);
	if (route >= 0 && live.Valid() && !Showing(content, route)) {
		engine->ShowGuest(route, content);
	}
	emit Changed();
}

void Presenter::SetTimerRoute(int overlay)
{
	const bool showing = TimerShown();
	if (overlay != timerRoute) {
		engine->DropGuest(timerRoute, timer);
	}
	timerRoute = std::clamp(overlay, 0, kOverlayCount - 1);
	config_set_int(App()->GetUserConfig(), "LiveStudio", "TimerOverlay", timerRoute);
	if (showing) {
		ShowTimer(true);
	}
	emit Changed();
}

bool Presenter::TimerShown() const
{
	return Showing(timer, timerRoute);
}

void Presenter::ShowTimer(bool show)
{
	if (show && !TimerShown()) {
		if (!Account::Get().Check(Account::Get().Allowed().service, tr("The service timer"), "Silver")) {
			return;
		}
		engine->ShowGuest(timerRoute, timer);
	} else if (!show) {
		engine->DropGuest(timerRoute, timer);
	}
}

} // namespace Live
