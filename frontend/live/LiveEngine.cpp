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

#include "LiveEngine.hpp"
#include "Account.hpp"
#include "LiveOutputWindow.hpp"
#include "ScriptureSource.hpp"
#include "TimerStage.hpp"

#include <OBSApp.hpp>
#include <components/Multiview.hpp>
#include <utility/display-helpers.hpp>
#include <qt-wrappers.hpp>

#include <QGuiApplication>
#include <QScreen>

#include <algorithm>

#include "moc_LiveEngine.cpp"

namespace Live {

static constexpr const char *kConfigPath = "live-studio/outputs.json";

Engine::Engine(QObject *parent) : QObject(parent) {}

Engine::~Engine()
{
	Shutdown();
}

void Engine::Startup()
{
	if (started) {
		return;
	}
	started = true;

	Load();

	for (int i = 0; i < kOverlayCount; i++) {
		std::string name = "Live Overlay " + std::to_string(i + 1);
		OBSSourceAutoRelease transition =
			obs_source_create_private("fade_transition", name.c_str(), nullptr);
		if (!transition) {
			blog(LOG_ERROR, "[Live] Could not create overlay channel %d", i + 1);
			continue;
		}
		/* Outputs render the transition outside the main canvas, so it
		 * has to be kept showing regardless of the program routing. */
		obs_source_inc_showing(transition);
		overlays[i].transition = std::move(transition);
	}
	ResizeTransitions();

	scripture = obs_source_create_private(kScriptureSourceId, "Live Scripture Output", nullptr);
	/* A screen of its own always has the large timer. */
	OBSDataAutoRelease large = obs_data_create();
	obs_data_set_string(large, "theme", "full");
	timer = obs_source_create_private(kTimerSourceId, "Live Timer Output", large);
	RestoreSources();

	/* Follow monitors being plugged in and removed mid-service. */
	connect(qGuiApp, &QGuiApplication::screenAdded, this, [this] {
		for (int i = 0; i < kOutputCount; i++) {
			ApplyWindow(i);
		}
		emit OutputsChanged();
	});
	connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *screen) {
		for (int i = 0; i < kOutputCount; i++) {
			if (outputs[i].window && outputs[i].window->Target() == screen) {
				delete outputs[i].window;
				blog(LOG_WARNING, "[Live] Output %d lost its display", i + 1);
			}
		}
		emit OutputsChanged();
	});
}

void Engine::Shutdown()
{
	if (!started) {
		return;
	}
	started = false;
	Save();
	disconnect(qGuiApp, nullptr, this, nullptr);

	for (OutputState &output : outputs) {
		delete output.window;
	}
	ReleaseSources();
	for (int i = 0; i < kOverlayCount; i++) {
		obs_set_output_source(kOverlayBaseChannel + i, nullptr);
		if (overlays[i].transition) {
			obs_source_dec_showing(overlays[i].transition);
			overlays[i].transition = nullptr;
		}
	}
	scripture = nullptr;
	timer = nullptr;
	PublishRenderState();
}

void Engine::ReleaseSources()
{
	for (Overlay &overlay : overlays) {
		if (overlay.transition) {
			obs_transition_clear(overlay.transition);
		}
		overlay.showing = nullptr;
		overlay.assigned = nullptr;
		overlay.guest = nullptr;
		overlay.live = false;
	}
	for (OutputState &output : outputs) {
		if (output.held) {
			obs_source_dec_showing(output.held);
			output.held = nullptr;
		}
	}
	previewScene = nullptr;
	PublishRenderState();
	emit OverlaysChanged();
}

void Engine::RestoreSources()
{
	if (!started) {
		return;
	}
	ResizeTransitions();
	for (int i = 0; i < kOverlayCount; i++) {
		ApplyChannel(i);
		for (const QString &uuid : overlays[i].saved) {
			OBSSourceAutoRelease scene = obs_get_source_by_uuid(QT_TO_UTF8(uuid));
			if (scene && !overlays[i].assigned) {
				overlays[i].assigned = OBSGetWeakRef(scene);
			}
		}
	}
	for (int i = 0; i < kOutputCount; i++) {
		ApplyFeed(i);
		ApplyWindow(i);
	}
	PublishRenderState();
	emit OverlaysChanged();
	emit OutputsChanged();
}

void Engine::ResizeTransitions()
{
	obs_video_info ovi;
	if (!obs_get_video_info(&ovi)) {
		return;
	}
	for (Overlay &overlay : overlays) {
		if (overlay.transition) {
			obs_transition_set_size(overlay.transition, ovi.base_width, ovi.base_height);
			obs_transition_set_alignment(overlay.transition, OBS_ALIGN_CENTER);
			obs_transition_set_scale_type(overlay.transition, OBS_TRANSITION_SCALE_ASPECT);
		}
	}
}

/* ------------------------------------------------------------------------- */

static OBSSource Existing(const OBSWeakSource &weak)
{
	OBSSource source = OBSGetStrongRef(weak);
	return source && !obs_source_removed(source) ? source : OBSSource();
}

void Engine::Remember(int index, obs_source_t *scene)
{
	Overlay &overlay = overlays[index];
	/* Those that cannot be found belong to other scene collections. */
	overlay.saved.removeIf([](const QString &uuid) {
		OBSSourceAutoRelease found = obs_get_source_by_uuid(QT_TO_UTF8(uuid));
		return found.Get() != nullptr;
	});
	overlay.assigned = scene ? OBSGetWeakRef(scene) : OBSWeakSource();
	if (scene) {
		overlay.saved.prepend(QT_UTF8(obs_source_get_uuid(scene)));
		overlay.saved = overlay.saved.mid(0, 20);
	}
	Save();
}

void Engine::AssignOverlay(int index, obs_source_t *scene)
{
	OBSSource before = AssignedScene(index);
	if (before == scene) {
		return;
	}
	if (before && overlays[index].live && OBSGetStrongRef(overlays[index].showing) == before) {
		HideOverlay(index);
	}
	Remember(index, scene);
	emit OverlaysChanged();
}

void Engine::ToggleOverlay(int index, obs_source_t *scene)
{
	if (StateOf(index, scene) == OverlayState::Active) {
		HideOverlay(index);
	} else {
		ShowOverlay(index, scene);
	}
}

void Engine::PressOverlay(int index, obs_source_t *scene)
{
	Overlay &overlay = overlays[index];
	if (overlay.live) {
		HideOverlay(index);
	} else if (OBSSource guest = Existing(overlay.guest)) {
		Start(index, guest);
	} else if (OBSSource assigned = AssignedScene(index)) {
		Start(index, assigned);
	} else {
		ShowOverlay(index, scene);
	}
}

void Engine::ShowOverlay(int index, obs_source_t *scene)
{
	if (scene && Start(index, scene)) {
		overlays[index].guest = nullptr;
		Remember(index, scene);
		emit OverlaysChanged();
	}
}

void Engine::ShowGuest(int index, obs_source_t *source)
{
	if (source && Start(index, source)) {
		overlays[index].guest = OBSGetWeakRef(source);
		emit OverlaysChanged();
	}
}

void Engine::DropGuest(int index, obs_source_t *source)
{
	if (!source || OBSGetStrongRef(overlays[index].guest) != source) {
		return;
	}
	if (OBSGetStrongRef(overlays[index].showing) == source) {
		HideOverlay(index);
	}
	overlays[index].guest = nullptr;
	emit OverlaysChanged();
}

void Engine::DropRemoved()
{
	for (int i = 0; i < kOverlayCount; i++) {
		if (overlays[i].live && !Existing(overlays[i].showing)) {
			HideOverlay(i);
		}
	}
	emit OverlaysChanged();
}

bool Engine::Start(int index, obs_source_t *source)
{
	Overlay &overlay = overlays[index];
	if (!overlay.transition) {
		return false;
	}
	int others = 0;
	for (int i = 0; i < kOverlayCount; i++) {
		others += i != index && overlays[i].live;
	}
	if (!Account::Get().Check(others < Account::Get().Allowed().overlays, tr("Showing more overlays at once"),
				  others < 3 ? "Silver" : "Gold")) {
		emit OverlaysChanged();
		return false;
	}
	ResizeTransitions();
	overlay.showing = OBSGetWeakRef(source);
	overlay.live = true;
	if (overlay.fadeMs > 0) {
		obs_transition_start(overlay.transition, OBS_TRANSITION_MODE_AUTO, overlay.fadeMs, source);
	} else {
		obs_transition_set(overlay.transition, source);
	}
	blog(LOG_INFO, "[Live] Overlay %d on: '%s'", index + 1, obs_source_get_name(source));
	emit OverlaysChanged();
	return true;
}

void Engine::HideOverlay(int index)
{
	Overlay &overlay = overlays[index];
	if (!overlay.live || !overlay.transition) {
		return;
	}
	overlay.live = false;
	if (overlay.fadeMs > 0) {
		obs_transition_start(overlay.transition, OBS_TRANSITION_MODE_AUTO, overlay.fadeMs, nullptr);
	} else {
		obs_transition_set(overlay.transition, nullptr);
	}
	blog(LOG_INFO, "[Live] Overlay %d off", index + 1);
	emit OverlaysChanged();
}

void Engine::HideAllOverlays()
{
	for (int i = 0; i < kOverlayCount; i++) {
		HideOverlay(i);
	}
}

OBSSource Engine::OverlaySource(int index) const
{
	const Overlay &overlay = overlays[index];
	if (overlay.live) {
		return OBSGetStrongRef(overlay.showing);
	}
	OBSSource guest = Existing(overlay.guest);
	return guest ? guest : AssignedScene(index);
}

OBSSource Engine::AssignedScene(int index) const
{
	return Existing(overlays[index].assigned);
}

OverlayState Engine::StateOf(int index) const
{
	return overlays[index].live     ? OverlayState::Active
	       : OverlaySource(index) ? OverlayState::Assigned
				      : OverlayState::Empty;
}

OverlayState Engine::StateOf(int index, obs_source_t *scene) const
{
	if (!scene) {
		return OverlayState::Empty;
	}
	if (overlays[index].live && OBSGetStrongRef(overlays[index].showing) == scene) {
		return OverlayState::Active;
	}
	return AssignedScene(index) == scene ? OverlayState::Assigned : OverlayState::Empty;
}

void Engine::SetOverlayDestinations(int index, uint32_t destinations)
{
	overlays[index].destinations = destinations & kDestAll;
	ApplyChannel(index);
	PublishRenderState();
	Save();
	emit OverlaysChanged();
}

uint32_t Engine::OverlayPlaces(int index) const
{
	uint32_t places = overlays[index].destinations;
	for (int i = 0; i < kOutputCount; i++) {
		if (!outputs[i].config.enabled) {
			places &= ~DestOutput(i);
		}
	}
	return places;
}

void Engine::SetOverlayFade(int index, int ms)
{
	overlays[index].fadeMs = std::clamp(ms, 0, 5000);
	Save();
}

void Engine::ApplyChannel(int index)
{
	const Overlay &overlay = overlays[index];
	bool onProgram = (overlay.destinations & kDestProgram) != 0;
	obs_set_output_source(kOverlayBaseChannel + index, onProgram ? overlay.transition.Get() : nullptr);
}

/* ------------------------------------------------------------------------- */

void Engine::SetOutput(int index, const OutputConfig &config)
{
	if (config.enabled && !outputs[index].config.enabled) {
		int others = 0;
		for (const OutputState &output : outputs) {
			others += output.config.enabled;
		}
		static const char *plans[] = {"Silver", "Gold", "Diamond"};
		if (!Account::Get().Check(others < Account::Get().Allowed().outputs, tr("Using %n extra screen(s)", nullptr, others + 1),
					  plans[std::min(others, 2)])) {
			emit OutputsChanged();
			return;
		}
	}
	outputs[index].config = config;
	ApplyFeed(index);
	PublishRenderState();
	ApplyWindow(index);
	Save();
	emit OutputsChanged();
}

void Engine::SetPreviewScene(obs_source_t *source)
{
	previewScene = source ? OBSGetWeakRef(source) : OBSWeakSource();
	for (int i = 0; i < kOutputCount; i++) {
		if (outputs[i].config.feed == Feed::Preview) {
			ApplyFeed(i);
		}
	}
	PublishRenderState();
}

void Engine::ApplyFeed(int index)
{
	OutputState &output = outputs[index];
	OBSSource next;

	if (output.config.enabled) {
		switch (output.config.feed) {
		case Feed::Program:
			/* Read from the program channel at render time. */
			break;
		case Feed::Preview:
			next = OBSGetStrongRef(previewScene);
			break;
		case Feed::Scene: {
			OBSSourceAutoRelease scene = obs_get_source_by_name(QT_TO_UTF8(output.config.scene));
			next = scene.Get();
			break;
		}
		case Feed::Scripture:
			next = scripture.Get();
			break;
		case Feed::Timer:
			next = timer.Get();
			break;
		}
	}

	if (next == output.held) {
		return;
	}
	if (next) {
		obs_source_inc_showing(next);
	}
	if (output.held) {
		obs_source_dec_showing(output.held);
	}
	output.held = next;
}

void Engine::ApplyWindow(int index)
{
	OutputState &output = outputs[index];
	QScreen *target = nullptr;
	for (QScreen *screen : QGuiApplication::screens()) {
		if (!output.config.screen.isEmpty() && LiveOutputWindow::ScreenKey(screen) == output.config.screen) {
			target = screen;
		}
	}

	bool wanted = output.config.enabled && (target || output.config.screen.isEmpty());
	if (!wanted) {
		delete output.window;
		return;
	}
	if (output.window && output.window->Target() == target) {
		return;
	}
	delete output.window;
	output.window = new LiveOutputWindow(this, index, target);
	/* Closing the window turns the output off instead of leaving the
	 * controls claiming that it is still showing. */
	connect(output.window, &LiveOutputWindow::Closed, this, [this, index] {
		OutputConfig config = outputs[index].config;
		config.enabled = false;
		SetOutput(index, config);
	});
}

void Engine::PublishRenderState()
{
	RenderState next;
	for (int i = 0; i < kOverlayCount; i++) {
		if (overlays[i].transition) {
			next.overlays[i] = OBSGetWeakRef(overlays[i].transition);
		}
		next.destinations[i] = overlays[i].destinations;
	}
	for (int i = 0; i < kOutputCount; i++) {
		if (outputs[i].held) {
			next.feeds[i] = OBSGetWeakRef(outputs[i].held);
		}
		next.feedTypes[i] = outputs[i].config.feed;
	}
	std::lock_guard<std::mutex> lock(renderMutex);
	std::swap(render, next);
}

void Engine::RenderOutput(int index, uint32_t cx, uint32_t cy)
{
	obs_video_info ovi;
	if (!cx || !cy || !obs_get_video_info(&ovi)) {
		return;
	}

	OBSSource feed;
	std::array<OBSSource, kOverlayCount> layers;
	{
		std::lock_guard<std::mutex> lock(renderMutex);
		if (render.feedTypes[index] != Feed::Program) {
			feed = OBSGetStrongRef(render.feeds[index]);
		}
		for (int i = 0; i < kOverlayCount; i++) {
			if (render.destinations[i] & DestOutput(index)) {
				layers[i] = OBSGetStrongRef(render.overlays[i]);
			}
		}
		if (render.feedTypes[index] == Feed::Program) {
			/* Program without overlays: these are added per output. */
			OBSSourceAutoRelease program = obs_get_output_source(0);
			feed = program.Get();
		}
	}

	int x, y;
	float scale;
	GetScaleAndCenterPos(ovi.base_width, ovi.base_height, cx, cy, x, y, scale);
	startRegion(x, y, int(scale * ovi.base_width), int(scale * ovi.base_height), 0.0f, float(ovi.base_width), 0.0f,
		    float(ovi.base_height));
	if (feed) {
		obs_source_video_render(feed);
	}
	for (const OBSSource &layer : layers) {
		if (layer) {
			obs_source_video_render(layer);
		}
	}
	endRegion();
}

/* ------------------------------------------------------------------------- */

void Engine::Save() const
{
	OBSDataAutoRelease root = obs_data_create();
	OBSDataArrayAutoRelease overlayArray = obs_data_array_create();
	OBSDataArrayAutoRelease outputArray = obs_data_array_create();

	for (const Overlay &overlay : overlays) {
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_int(item, "destinations", overlay.destinations);
		obs_data_set_int(item, "fade", overlay.fadeMs);
		obs_data_set_string(item, "scenes", QT_TO_UTF8(overlay.saved.join(' ')));
		obs_data_array_push_back(overlayArray, item);
	}
	for (const OutputState &output : outputs) {
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_bool(item, "enabled", output.config.enabled);
		obs_data_set_int(item, "feed", int(output.config.feed));
		obs_data_set_string(item, "scene", QT_TO_UTF8(output.config.scene));
		obs_data_set_string(item, "screen", QT_TO_UTF8(output.config.screen));
		obs_data_array_push_back(outputArray, item);
	}
	obs_data_set_array(root, "overlays", overlayArray);
	obs_data_set_array(root, "outputs", outputArray);

	BPtr<char> path = GetAppConfigPathPtr(kConfigPath);
	if (!obs_data_save_json_safe(root, path, "tmp", "bak")) {
		blog(LOG_WARNING, "[Live] Could not save %s", path.Get());
	}
}

void Engine::Load()
{
	BPtr<char> path = GetAppConfigPathPtr(kConfigPath);
	OBSDataAutoRelease root = obs_data_create_from_json_file_safe(path, "bak");
	if (!root) {
		return;
	}
	OBSDataArrayAutoRelease overlayArray = obs_data_get_array(root, "overlays");
	OBSDataArrayAutoRelease outputArray = obs_data_get_array(root, "outputs");

	for (int i = 0; i < kOverlayCount && size_t(i) < obs_data_array_count(overlayArray); i++) {
		OBSDataAutoRelease item = obs_data_array_item(overlayArray, i);
		overlays[i].destinations = uint32_t(obs_data_get_int(item, "destinations")) & kDestAll;
		overlays[i].fadeMs = std::clamp(int(obs_data_get_int(item, "fade")), 0, 5000);
		overlays[i].saved = QT_UTF8(obs_data_get_string(item, "scenes")).split(' ', Qt::SkipEmptyParts);
	}
	for (int i = 0; i < kOutputCount && size_t(i) < obs_data_array_count(outputArray); i++) {
		OBSDataAutoRelease item = obs_data_array_item(outputArray, i);
		OutputConfig &config = outputs[i].config;
		config.enabled = obs_data_get_bool(item, "enabled");
		config.feed = Feed(std::clamp(int(obs_data_get_int(item, "feed")), 0, int(Feed::Timer)));
		config.scene = QT_UTF8(obs_data_get_string(item, "scene"));
		config.screen = QT_UTF8(obs_data_get_string(item, "screen"));
	}
}

} // namespace Live
