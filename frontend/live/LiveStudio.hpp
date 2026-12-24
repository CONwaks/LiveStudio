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
#include <obs-frontend-api.h>

#include <QObject>
#include <QPointer>

#include <functional>
#include <map>
#include <string>

class OBSBasic;
class QDockWidget;
class QMenu;
class QTimer;

namespace Live {

class ControlPanel;
class DockFolder;
class Engine;
class GalleryPanel;
class MultiStream;
class OverlayBar;
class Presenter;
class PresenterPanel;
class TopBar;

/* Attaches the live production features to the main window. */
class Studio : public QObject {
	Q_OBJECT

public:
	/* Sources must exist before a scene collection using them is loaded. */
	static void RegisterSources();

	/* Call once scenes are loaded, before the dock layout is restored. */
	explicit Studio(OBSBasic *main);
	~Studio() override;

	/* Releases all displays and libobs references. */
	void Shutdown();
	void ResetLayout();
	void FillScreen();
	/* The Properties button for a selection that has no properties itself: a
	 * menu of what is inside it, or in the scene when nothing is selected. */
	void OpenProperties(obs_source_t *selected);
	static bool HasItems(obs_scene_t *scene);

private:
	OBSBasic *main;
	Engine *engine;
	DockFolder *folder;
	TopBar *topBar;
	MultiStream *streams;
	QPointer<GalleryPanel> gallery;
	QPointer<ControlPanel> control;
	Presenter *presenter;
	QPointer<PresenterPanel> panel;
	QPointer<OverlayBar> overlayBar;
	QPointer<QWidget> destinations;
	QTimer *rebuildTimer;
	std::map<std::string, obs_hotkey_id> hotkeys;
	bool active = true;

	QDockWidget *AddDock(const char *id, const QString &title, QWidget *widget, bool scrolling = true);
	void AddHotkey(const char *name, const QString &description, std::function<void()> action);
	void LoadHotkeys();
	void SaveHotkeys();
	void OnEvent(obs_frontend_event event);
	void UpdateActive();
	int AddPropertyActions(QMenu *menu, obs_scene_t *scene, int depth);
	void SceneMenu(OBSSource scene, QPoint position);
	void RenameScene(OBSSource scene);
	void AddToScene(const char *sourceId, const QString &name);
	void UpdateFrame();
	void AddAppearanceMenu();
	void HideLegacyDocks();

	static void FrontendEvent(obs_frontend_event event, void *data);
};

} // namespace Live
