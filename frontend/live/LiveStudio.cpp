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

#include "LiveStudio.hpp"
#include "ControlPanel.hpp"
#include "DockTitle.hpp"
#include "GalleryPanel.hpp"
#include "Account.hpp"
#include "AlertStage.hpp"
#include "ListenPage.hpp"
#include "LiveEngine.hpp"
#include "MultiStream.hpp"
#include "Presenter.hpp"
#include "PresenterPanel.hpp"
#include "ScriptureSource.hpp"
#include "SettingsWindow.hpp"
#include "TimerStage.hpp"
#include "TopBar.hpp"
#include "Widgets.hpp"

#include <dialogs/NameDialog.hpp>
#include <widgets/OBSBasic.hpp>
#include <qt-wrappers.hpp>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

#include <QDockWidget>
#include <QMenu>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>

#include "moc_LiveStudio.cpp"

namespace Live {

static constexpr const char *kHotkeyPath = "live-studio/hotkeys.json";
static constexpr const char *kScenesDock = "liveScenesDock";
static constexpr const char *kPresenterDock = "livePresenterDock";
static constexpr const char *kControlDock = "liveControlDock";
static constexpr const char *kStreamsDock = "liveStreamsDock";

/* Hotkey callbacks outlive nothing: they are unregistered in Shutdown(). */
struct HotkeyAction : public QObject {
	HotkeyAction(QObject *parent, std::function<void()> run_) : QObject(parent), run(std::move(run_)) {}
	std::function<void()> run;
};

void Studio::RegisterSources()
{
	RegisterScriptureSource();
	RegisterTimerSource();
	RegisterAlertSource();
}

Studio::Studio(OBSBasic *main_) : QObject(main_), main(main_)
{
	engine = new Engine(this);
	streams = new MultiStream(this);
	engine->Startup();
	presenter = new Presenter(engine, this);

	folder = new DockFolder(main);
	topBar = new TopBar(main);
	connect(topBar, &TopBar::StreamClicked, this, [this] { main->StreamActionTriggered(); });
	connect(topBar, &TopBar::RecordClicked, this, [this] { main->RecordActionTriggered(); });
	connect(topBar, &TopBar::PauseClicked, this,
		[] { obs_frontend_recording_pause(!obs_frontend_recording_paused()); });
	connect(topBar, &TopBar::CameraClicked, this, [this] { main->VirtualCamActionTriggered(); });
	connect(topBar, &TopBar::StudioClicked, this, [this] { main->TogglePreviewProgramMode(); });
	connect(topBar, &TopBar::SettingsClicked, this, [this] { main->on_action_Settings_triggered(); });

	/* The overlays sit between the pictures and the source's toolbar, with
	 * studio mode and without. */
	overlayBar = new OverlayBar(engine);
	if (auto *column = qobject_cast<QVBoxLayout *>(main->ui->centralwidget->layout())) {
		column->insertWidget(1, overlayBar);
	}

	/* Another theme picked in the settings is left alone. */
	config_t *config = App()->GetUserConfig();
	if (!config_has_user_value(config, "LiveStudio", "Appearance") || AppearanceMode() == "system") {
		SetAppearanceMode(AppearanceMode());
	}
	AddAppearanceMenu();
	if (Account::Get().Available()) {
		auto *menu = new QMenu(tr("Account"), main);
		main->menuBar()->insertMenu(main->ui->menuBasic_MainMenu_Help->menuAction(), menu);
		Account::Get().FillMenu(menu);
	}

	/* The scene list becomes the gallery dock. The sources open beside the
	 * scenes, from a button on each. */
	QListWidget *scenes = main->ui->scenes;
	main->ui->sourcesFrame->addAction(main->renameSource);
	gallery = new GalleryPanel(engine, scenes, main->ui->sourcesFrame);
	AddDock(kScenesDock, tr("Scene Gallery"), gallery, false);

	connect(gallery, &GalleryPanel::SceneSelected, this,
		[this](OBSSource scene) { main->SetCurrentScene(scene); });
	connect(gallery, &GalleryPanel::SceneCut, this, [this](OBSSource scene) {
		main->SetCurrentScene(scene);
		if (main->IsPreviewProgramMode()) {
			main->TransitionToScene(scene);
		}
	});
	connect(gallery, &GalleryPanel::SceneMenu, this, &Studio::SceneMenu);
	connect(gallery, &GalleryPanel::AddScene, this, [this] { main->on_actionAddScene_triggered(); });

	/* The scene list is the single source of truth for the gallery. Many
	 * changes arrive at once while loading, so rebuild once afterwards. */
	rebuildTimer = new QTimer(this);
	rebuildTimer->setSingleShot(true);
	connect(rebuildTimer, &QTimer::timeout, this, [this] {
		if (active) {
			gallery->Rebuild();
			UpdateActive();
			engine->DropRemoved();
		}
	});
	auto schedule = [this] {
		rebuildTimer->start(0);
	};
	QAbstractItemModel *model = scenes->model();
	connect(model, &QAbstractItemModel::rowsInserted, this, schedule);
	connect(model, &QAbstractItemModel::rowsRemoved, this, schedule);
	connect(model, &QAbstractItemModel::rowsMoved, this, schedule);
	connect(model, &QAbstractItemModel::modelReset, this, schedule);
	connect(model, &QAbstractItemModel::dataChanged, this, schedule);

	control = new ControlPanel(engine, scenes);
	panel = new PresenterPanel(engine, presenter);
	auto *streamPanel = new MultiStreamPanel(streams);
	destinations = streamPanel;
	AddDock(kPresenterDock, tr("Worship Desk"), panel, false);
	AddDock(kControlDock, tr("Overlays and Screens"), control);
	AddDock(kStreamsDock, tr("Multistream"), streamPanel);
	connect(panel, &PresenterPanel::AddToScene, this, &Studio::AddToScene);

	AddHotkey("Live.NextVerse", tr("Worship Desk: next verse or slide"), [this] { presenter->Step(1); });
	AddHotkey("Live.PreviousVerse", tr("Worship Desk: previous verse or slide"), [this] { presenter->Step(-1); });
	AddHotkey("Live.ShowVerse", tr("Worship Desk: show what is ready"), [this] { presenter->ShowStaged(); });
	AddHotkey("Live.HideVerse", tr("Worship Desk: clear"), [this] { presenter->Clear(); });
	ServiceTimer *timer = &TimerStage::Get().Timer();
	AddHotkey("Live.TimerToggle", tr("Timer: start or pause"),
		  [timer] { timer->Running() ? timer->Pause() : timer->Resume(); });
	AddHotkey("Live.TimerNext", tr("Timer: next part"), [timer] { timer->Next(); });
	AddHotkey("Live.TimerMore", tr("Timer: add a minute"), [timer] { timer->AddSeconds(60); });
	AddHotkey("Live.TimerLess", tr("Timer: take off a minute"), [timer] { timer->AddSeconds(-60); });
	AddHotkey("Live.TimerScreen", tr("Timer: show or hide"),
		  [this] { presenter->ShowTimer(!presenter->TimerShown()); });
	AddHotkey("Live.Alert", tr("Alert: show the last one, or take it off"), [this] {
		if (AlertStage::Get().Running()) {
			presenter->ClearAlert();
		} else {
			presenter->ShowAlert(AlertStage::Get().Current());
		}
	});
	AddHotkey("Live.ClearOverlays", tr("Clear all overlays"), [this] { engine->HideAllOverlays(); });
	for (int i = 0; i < kOverlayCount; i++) {
		std::string name = "Live.Overlay" + std::to_string(i + 1);
		AddHotkey(name.c_str(), tr("Overlay %1: show or take off").arg(i + 1), [this, i] {
			OBSSource scene = main->GetCurrentSceneSource();
			engine->PressOverlay(i, scene);
		});
	}
	LoadHotkeys();

	obs_frontend_add_event_callback(FrontendEvent, this);
	gallery->Rebuild();
	UpdateActive();
}

Studio::~Studio()
{
	Shutdown();
}

void Studio::Shutdown()
{
	if (!active) {
		return;
	}
	active = false;
	obs_frontend_remove_event_callback(FrontendEvent, this);
	disconnect(main->ui->scenes->model(), nullptr, this, nullptr);
	rebuildTimer->stop();

	SaveHotkeys();
	for (const auto &[name, id] : hotkeys) {
		obs_hotkey_unregister(id);
	}
	hotkeys.clear();

	streams->Release();
	/* The gallery itself stays: it holds the source list. */
	gallery->Clear();
	/* The docks stay as well so that their layout can still be saved. */
	delete destinations;
	delete control;
	engine->HideAllOverlays();
	engine->ReleaseSources();
	delete panel;
	delete overlayBar;
	presenter->Release();
	engine->Shutdown();
}

QDockWidget *Studio::AddDock(const char *id, const QString &title, QWidget *widget, bool scrolling)
{
	if (!scrolling) {
		obs_frontend_add_dock_by_id(id, QT_TO_UTF8(title), widget);
		return main->findChild<QDockWidget *>(id);
	}
	obs_frontend_add_dock_by_id(id, QT_TO_UTF8(title), new PageArea(widget));
	return main->findChild<QDockWidget *>(id);
}

void Studio::HideLegacyDocks()
{
	for (QDockWidget *dock : {static_cast<QDockWidget *>(main->ui->scenesDock),
				  static_cast<QDockWidget *>(main->ui->sourcesDock)}) {
		dock->hide();
		dock->toggleViewAction()->setVisible(false);
	}
}

void Studio::ResetLayout()
{
	folder->OpenAll();
	HideLegacyDocks();
	QDockWidget *previous = nullptr;
	auto *scenes = main->findChild<QDockWidget *>(kScenesDock);
	QDockWidget *mixer = main->ui->mixerDock;
	/* The controls are in the top bar and beside the preview now. Both stay in
	 * the menu under Docks. */
	for (QDockWidget *dock : {static_cast<QDockWidget *>(main->ui->transitionsDock),
				  static_cast<QDockWidget *>(main->controlsDock)}) {
		dock->hide();
	}
	main->setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);

	for (QDockWidget *dock : {scenes, mixer}) {
		if (dock) {
			if (dock->isFloating()) {
				dock->setFloating(false);
			}
			main->addDockWidget(Qt::BottomDockWidgetArea, dock);
			dock->show();
		}
	}

	for (const char *id : {kPresenterDock, kControlDock, kStreamsDock}) {
		auto *dock = main->findChild<QDockWidget *>(id);
		if (!dock) {
			continue;
		}
		if (dock->isFloating()) {
			dock->setFloating(false);
		}
		main->addDockWidget(Qt::RightDockWidgetArea, dock);
		dock->show();
		if (previous) {
			main->tabifyDockWidget(previous, dock);
		}
		previous = dock;
	}
	if (auto *dock = main->findChild<QDockWidget *>(kPresenterDock)) {
		dock->raise();
		const int desk = std::clamp(main->width() * 27 / 100, 400, 560);
		main->resizeDocks({dock}, {desk}, Qt::Horizontal);
		if (scenes) {
			main->resizeDocks({scenes, mixer}, {(main->width() - desk) * 74 / 100, (main->width() - desk) * 26 / 100},
					  Qt::Horizontal);
			main->resizeDocks({scenes, mixer}, {main->height() * 40 / 100, main->height() * 40 / 100},
					  Qt::Vertical);
		}
	}
}

/* ------------------------------------------------------------------------- */

void Studio::AddHotkey(const char *name, const QString &description, std::function<void()> action)
{
	auto *entry = new HotkeyAction(this, std::move(action));
	hotkeys[name] = obs_hotkey_register_frontend(
		name, QT_TO_UTF8(description),
		[](void *data, obs_hotkey_id, obs_hotkey_t *, bool pressed) {
			auto *entry = static_cast<HotkeyAction *>(data);
			if (pressed) {
				QMetaObject::invokeMethod(entry, [entry] { entry->run(); }, Qt::QueuedConnection);
			}
		},
		entry);
}

void Studio::LoadHotkeys()
{
	BPtr<char> path = GetAppConfigPathPtr(kHotkeyPath);
	OBSDataAutoRelease root = obs_data_create_from_json_file_safe(path, "bak");
	if (!root) {
		return;
	}
	for (const auto &[name, id] : hotkeys) {
		OBSDataArrayAutoRelease keys = obs_data_get_array(root, name.c_str());
		obs_hotkey_load(id, keys);
	}
}

void Studio::SaveHotkeys()
{
	OBSDataAutoRelease root = obs_data_create();
	for (const auto &[name, id] : hotkeys) {
		OBSDataArrayAutoRelease keys = obs_hotkey_save(id);
		obs_data_set_array(root, name.c_str(), keys);
	}
	BPtr<char> path = GetAppConfigPathPtr(kHotkeyPath);
	obs_data_save_json_safe(root, path, "tmp", "bak");
}

/* ------------------------------------------------------------------------- */

/* A maximized window whose remembered normal size is smaller than its contents
 * need is opened at that minimum instead, and a little smaller every time. */
void Studio::FillScreen()
{
	if (!main->isMaximized()) {
		return;
	}
	const QRect screen = main->screen()->availableGeometry();
	const QSize usual = screen.size() * 3 / 4;
	if (main->width() >= screen.width() && main->height() >= screen.height() - 60 &&
	    main->normalGeometry().width() >= usual.width() / 2) {
		return;
	}
	main->showNormal();
	QRect normal(QPoint(), usual.expandedTo(main->minimumSizeHint()).boundedTo(screen.size()));
	normal.moveCenter(screen.center());
	main->setGeometry(normal);
	main->showMaximized();
}

void Studio::FrontendEvent(obs_frontend_event event, void *data)
{
	static_cast<Studio *>(data)->OnEvent(event);
}

void Studio::OnEvent(obs_frontend_event event)
{
	if (!active) {
		return;
	}
	topBar->OnEvent(event);
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		HideLegacyDocks();
		for (QDockWidget *dock : main->findChildren<QDockWidget *>()) {
			folder->Attach(dock);
		}
		panel->Listen()->RefreshAudioSources();
		QTimer::singleShot(0, this, &Studio::FillScreen);
		/* Sizes only hold once the window has its own. */
		QTimer::singleShot(200, this, [this] {
			config_t *config = App()->GetUserConfig();
			if (!config_get_bool(config, "LiveStudio", "LayoutReady3")) {
				config_set_bool(config, "LiveStudio", "LayoutReady3", true);
				ResetLayout();
			} else {
				/* Restored once already, while the window was too
				 * small for panels as tall as they were left. */
				main->restoreState(QByteArray::fromBase64(
					config_get_string(config, "BasicWindow", "DockState")));
				HideLegacyDocks();
			}
			folder->Restore();
			UpdateFrame();
		});
		break;
	case OBS_FRONTEND_EVENT_THEME_CHANGED:
		QTimer::singleShot(0, this, &Studio::UpdateFrame);
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_PREVIEW_SCENE_CHANGED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_ENABLED:
	case OBS_FRONTEND_EVENT_STUDIO_MODE_DISABLED:
		UpdateActive();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CLEANUP:
		panel->Listen()->Stop();
		presenter->Clear();
		presenter->ClearAlert();
		gallery->Clear();
		engine->ReleaseSources();
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		engine->RestoreSources();
		panel->Listen()->RefreshAudioSources();
		rebuildTimer->start(0);
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STARTED: {
		OBSOutputAutoRelease output = obs_frontend_get_streaming_output();
		streams->Start(output);
		break;
	}
	case OBS_FRONTEND_EVENT_STREAMING_STOPPING:
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		streams->Stop();
		break;
	default:
		break;
	}
}

void Studio::UpdateActive()
{
	OBSSource current = main->GetCurrentSceneSource();
	OBSSource program = main->IsPreviewProgramMode() ? main->GetProgramSource() : current;
	gallery->SetActive(current, program);
	engine->SetPreviewScene(current);
	if (overlayBar) {
		overlayBar->SetPreview(current);
	}
}

/* The title bar in the colour of the window, where Windows can (11). */
void Studio::UpdateFrame()
{
#ifdef _WIN32
	const QColor back = main->palette().color(QPalette::Window);
	const QColor ink = main->palette().color(QPalette::WindowText);
	const COLORREF caption = RGB(back.red(), back.green(), back.blue());
	const COLORREF text = RGB(ink.red(), ink.green(), ink.blue());
	const HWND window = reinterpret_cast<HWND>(main->winId());
	constexpr DWORD kCaptionColor = 35, kTextColor = 36;
	DwmSetWindowAttribute(window, kCaptionColor, &caption, sizeof(caption));
	DwmSetWindowAttribute(window, kTextColor, &text, sizeof(text));
#endif
}

void Studio::AddAppearanceMenu()
{
	FillAppearanceMenu(main->ui->viewMenu->addMenu(tr("Light or dark mode")));
	main->ui->viewMenu->addAction(tr("Worship Desk settings…"), this, [this] { SettingsWindow::Open(main); });
}

void Studio::SceneMenu(OBSSource scene, QPoint position)
{
	if (!scene) {
		return;
	}
	main->SetCurrentScene(scene);

	QMenu menu(main);
	menu.addAction(tr("Send to program"), this, [this, scene] { main->TransitionToScene(scene); });
	QMenu *overlays = menu.addMenu(tr("Show over program"));
	for (int i = 0; i < kOverlayCount; i++) {
		QMenu *channel = overlays->addMenu(tr("Overlay %1").arg(i + 1));
		auto show = [this, i, scene](uint32_t where) {
			engine->SetOverlayDestinations(i, where);
			engine->ShowOverlay(i, scene);
		};
		channel->addAction(tr("On all outputs"), this, [show] { show(kDestAll); });
		channel->addAction(tr("On program only"), this, [show] { show(kDestProgram); });
		for (int o = 0; o < kOutputCount; o++) {
			channel->addAction(tr("On output %1 only").arg(o + 1), this, [show, o] { show(DestOutput(o)); });
		}
		channel->addSeparator();
		channel->addAction(tr("Assign without showing"), this,
				   [this, i, scene] { engine->AssignOverlay(i, scene); });
		AddDestinations(channel->addMenu(tr("Where it shows")), engine, i);
	}
	menu.addSeparator();
	menu.addAction(tr("Rename…"), this, [this, scene] { RenameScene(scene); });
	menu.addAction(tr("Duplicate…"), this, [this] { main->DuplicateSelectedScene(); });
	menu.addAction(tr("Filters…"), this, [this] { main->OpenSceneFilters(); });
	menu.addAction(tr("Move left"), this, [this] { main->on_actionSceneUp_triggered(); });
	menu.addAction(tr("Move right"), this, [this] { main->on_actionSceneDown_triggered(); });
	menu.addSeparator();
	menu.addAction(tr("Remove"), this, [this] { main->on_actionRemoveScene_triggered(); });
	menu.exec(position);
}

bool Studio::HasItems(obs_scene_t *scene)
{
	bool any = false;
	obs_scene_enum_items(
		scene,
		[](obs_scene_t *, obs_sceneitem_t *, void *data) {
			*static_cast<bool *>(data) = true;
			return false;
		},
		&any);
	return any;
}

int Studio::AddPropertyActions(QMenu *menu, obs_scene_t *scene, int depth)
{
	std::vector<OBSSource> sources;
	obs_scene_enum_items(
		scene,
		[](obs_scene_t *, obs_sceneitem_t *item, void *data) {
			static_cast<std::vector<OBSSource> *>(data)->emplace_back(obs_sceneitem_get_source(item));
			return true;
		},
		&sources);
	int added = 0;
	/* The one in front first, as in the source list. */
	for (auto entry = sources.rbegin(); entry != sources.rend(); ++entry) {
		const OBSSource source = *entry;
		const QString name = QString(QT_UTF8(obs_source_get_name(source))).replace('&', "&&");
		obs_scene_t *inside = obs_scene_from_source(source);
		if (!inside) {
			inside = obs_group_from_source(source);
		}
		if (inside && depth < 4) {
			auto *deeper = new QMenu(name, menu);
			if (AddPropertyActions(deeper, inside, depth + 1)) {
				menu->addMenu(deeper);
				added++;
			} else {
				delete deeper;
			}
		} else if (obs_source_configurable(source)) {
			menu->addAction(main->GetSourceIcon(obs_source_get_id(source)), name, this,
					[this, source] { main->CreatePropertiesWindow(source); });
			added++;
		}
	}
	return added;
}

void Studio::OpenProperties(obs_source_t *selected)
{
	QMenu menu(main);
	const OBSSource source = selected;
	obs_scene_t *inside = obs_scene_from_source(source);
	const bool isScene = inside != nullptr;
	if (!inside) {
		inside = obs_group_from_source(source);
	}
	const QString name = source ? QString(QT_UTF8(obs_source_get_name(source))).replace('&', "&&") : QString();
	if (!source || inside) {
		menu.addSection(source ? tr("Properties of what is in %1").arg(name) : tr("Properties of"));
		if (!AddPropertyActions(&menu, source ? inside : main->GetCurrentScene().Get(), 0)) {
			menu.addAction(tr("Nothing here has properties"))->setEnabled(false);
		}
	}
	if (source) {
		menu.addSeparator();
		if (isScene) {
			menu.addAction(tr("Open %1").arg(name), this, [this, source] { main->SetCurrentScene(source); });
		}
		menu.addAction(tr("Size and position…"), this, [this] { main->on_actionEditTransform_triggered(); });
		if (OBSSceneItem item = main->GetCurrentSceneItem()) {
			main->AddOutlineMenu(menu.addMenu(tr("Outline")), item);
		}
		menu.addAction(tr("Filters…"), this, [this, source] { main->OpenFilters(source); });
	}
	/* With the keyboard the pointer can be anywhere. */
	QWidget *button = main->ui->sourcePropertiesButton;
	menu.exec(button->isVisible() && button->hasFocus() ? button->mapToGlobal(QPoint(0, button->height() + 4))
							    : QCursor::pos());
}

void Studio::RenameScene(OBSSource scene)
{
	std::string name;
	QString current = QT_UTF8(obs_source_get_name(scene));
	if (!NameDialog::AskForName(main, tr("Rename scene"), tr("Scene name"), name, current)) {
		return;
	}
	OBSSourceAutoRelease existing = obs_get_source_by_name(name.c_str());
	if (existing && existing.Get() == scene.Get()) {
		return;
	}
	if (name.empty() || existing) {
		OBSMessageBox::warning(main, tr("Rename scene"), tr("Choose a name that is not in use."));
		return;
	}
	obs_source_set_name(scene, name.c_str());
}

void Studio::AddToScene(const char *sourceId, const QString &name)
{
	OBSScene scene = main->GetCurrentScene();
	if (!scene) {
		return;
	}
	/* One shared source per kind; a new name if this one is taken. */
	OBSSourceAutoRelease source = obs_get_source_by_name(QT_TO_UTF8(name));
	if (!source || strcmp(obs_source_get_id(source), sourceId) != 0) {
		QString unique = name;
		for (int i = 2; source; i++) {
			unique = QString("%1 %2").arg(name).arg(i);
			source = obs_get_source_by_name(QT_TO_UTF8(unique));
		}
		source = obs_source_create(sourceId, QT_TO_UTF8(unique), nullptr, nullptr);
	}
	if (!obs_scene_find_source(scene, obs_source_get_name(source))) {
		obs_scene_add(scene, source);
	}
}

} // namespace Live
