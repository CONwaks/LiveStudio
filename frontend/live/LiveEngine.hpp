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

#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>

#include <array>
#include <mutex>

class LiveOutputWindow;

namespace Live {

constexpr int kOverlayCount = 4;
constexpr int kOutputCount = 3;

/* Overlays sit above the program transition (channel 0) and the six global
 * audio devices (channels 1-6) on the main canvas. */
constexpr int kOverlayBaseChannel = 10;

/* Destination bits. Program covers the stream, recording and virtual camera,
 * the remaining bits are the independent screen outputs. */
constexpr uint32_t kDestProgram = 1u << 0;
constexpr uint32_t DestOutput(int output)
{
	return 1u << (output + 1);
}
constexpr uint32_t kDestAll = (1u << (kOutputCount + 1)) - 1;

/* What an overlay button tells: nothing to show, something to show, showing. */
enum class OverlayState { Empty, Assigned, Active };

/* Saved as numbers: only add at the end. */
enum class Feed { Program, Preview, Scene, Scripture, Timer };

struct OutputConfig {
	bool enabled = false;
	Feed feed = Feed::Program;
	QString scene;
	/* QScreen::name(), or empty for a resizable window */
	QString screen;
};

/* Owns the overlay channels and the independent outputs. Everything except
 * RenderOutput() must be called from the UI thread. */
class Engine : public QObject {
	Q_OBJECT

public:
	explicit Engine(QObject *parent = nullptr);
	~Engine() override;

	void Startup();
	void Shutdown();
	/* Drops every reference to user sources (scene collection change). */
	void ReleaseSources();
	/* Re-resolves scenes by name after a scene collection was loaded. */
	void RestoreSources();

	/* Overlays. Each keeps the scene it was given after it is taken off, so
	 * that the same button shows it again. */
	void AssignOverlay(int index, obs_source_t *scene);
	/* Gives the overlay this scene and shows it, or takes it off. */
	void ToggleOverlay(int index, obs_source_t *scene);
	/* The overlay's own button: shows what it has, or takes it off. An empty
	 * one is given `scene`. */
	void PressOverlay(int index, obs_source_t *scene);
	void ShowOverlay(int index, obs_source_t *scene);
	/* A verse, the timer or an alert: in front of the scene of the overlay
	 * until it is dropped, without replacing it. */
	void ShowGuest(int index, obs_source_t *source);
	void DropGuest(int index, obs_source_t *source);
	void HideOverlay(int index);
	void HideAllOverlays();
	/* Forgets scenes that were deleted. */
	void DropRemoved();
	/* What is showing, or what the button would show. */
	OBSSource OverlaySource(int index) const;
	OBSSource AssignedScene(int index) const;
	OverlayState StateOf(int index) const;
	/* The state of one scene on an overlay. */
	OverlayState StateOf(int index, obs_source_t *scene) const;
	bool OverlayLive(int index) const { return overlays[index].live; }
	uint32_t OverlayDestinations(int index) const { return overlays[index].destinations; }
	void SetOverlayDestinations(int index, uint32_t destinations);
	/* Where it can be seen now: outputs that are off do not count. */
	uint32_t OverlayPlaces(int index) const;
	int OverlayFade(int index) const { return overlays[index].fadeMs; }
	void SetOverlayFade(int index, int ms);

	/* Outputs */
	const OutputConfig &Output(int index) const { return outputs[index].config; }
	void SetOutput(int index, const OutputConfig &config);
	void SetPreviewScene(obs_source_t *source);

	/* Graphics thread */
	void RenderOutput(int index, uint32_t cx, uint32_t cy);

	void Save() const;

signals:
	void OverlaysChanged();
	void OutputsChanged();

private:
	struct Overlay {
		OBSSourceAutoRelease transition;
		OBSWeakSource showing;
		OBSWeakSource assigned;
		OBSWeakSource guest;
		/* Assigned scenes, one for each scene collection. */
		QStringList saved;
		uint32_t destinations = kDestAll;
		int fadeMs = 300;
		bool live = false;
	};
	struct OutputState {
		OutputConfig config;
		QPointer<LiveOutputWindow> window;
		/* Source this output holds a "showing" reference on. */
		OBSSource held;
	};

	std::array<Overlay, kOverlayCount> overlays;
	std::array<OutputState, kOutputCount> outputs;
	OBSWeakSource previewScene;
	OBSSourceAutoRelease scripture;
	OBSSourceAutoRelease timer;

	/* What the graphics thread may read, guarded by renderMutex. */
	struct RenderState {
		std::array<OBSWeakSource, kOverlayCount> overlays;
		std::array<uint32_t, kOverlayCount> destinations{};
		std::array<OBSWeakSource, kOutputCount> feeds;
		std::array<Feed, kOutputCount> feedTypes{};
	} render;
	std::mutex renderMutex;
	bool started = false;

	void Load();
	bool Start(int index, obs_source_t *source);
	void Remember(int index, obs_source_t *scene);
	void ApplyChannel(int index);
	void ApplyFeed(int index);
	void ApplyWindow(int index);
	void PublishRenderState();
	void ResizeTransitions();
};

} // namespace Live
