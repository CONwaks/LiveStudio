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

#include <QFrame>

#include <array>
#include <vector>

class QGridLayout;
class QLabel;
class QListWidget;
class QScrollArea;
class QSlider;
class QSplitter;
class QTimer;
class QToolButton;

namespace Live {

class Engine;
class GalleryPanel;

/* One scene in the gallery: a live thumbnail with overlay buttons. */
class SceneTile : public QFrame {
	Q_OBJECT

public:
	SceneTile(GalleryPanel *panel, int number, obs_source_t *scene, int width);
	~SceneTile() override;

	OBSSource Scene() const { return OBSGetStrongRef(scene); }
	void SetWidth(int width);
	void SetState(bool preview, bool program);
	void SetSourcesOpen(bool open);
	void UpdateOverlays();
	/* Displays only draw while enabled and keep the last frame otherwise. */
	void SetDrawing(bool drawing);
	void DestroyDisplay();

protected:
	void mousePressEvent(QMouseEvent *event) override;
	void mouseDoubleClickEvent(QMouseEvent *event) override;
	void contextMenuEvent(QContextMenuEvent *event) override;

private:
	static void Render(void *data, uint32_t cx, uint32_t cy);

	GalleryPanel *panel;
	OBSWeakSource scene;
	OBSQTDisplay *display;
	QLabel *title;
	QToolButton *sources;
	std::array<QToolButton *, 4> overlayButtons{};
	int state = -1;
};

/* All scenes as live thumbnails that wrap to the size of the dock. */
class GalleryPanel : public QWidget {
	Q_OBJECT

public:
	GalleryPanel(Engine *engine, QListWidget *scenes, QWidget *sources);

	Engine *GetEngine() const { return engine; }
	void Rebuild();
	void Clear();
	void SetActive(obs_source_t *preview, obs_source_t *program);

signals:
	void SceneSelected(OBSSource scene);
	void SceneCut(OBSSource scene);
	void SceneMenu(OBSSource scene, QPoint position);
	void AddScene();

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	friend class SceneTile;

	Engine *engine;
	QListWidget *scenes;
	QScrollArea *scroll;
	QWidget *grid;
	QGridLayout *gridLayout;
	QSlider *size;
	QSplitter *splitter;
	QWidget *drawer;
	QLabel *drawerTitle;
	QTimer *drawTimer;
	std::vector<SceneTile *> tiles;
	size_t nextTile = 0;
	int columns = 0;
	OBSWeakSource previewScene;
	OBSWeakSource programScene;

	void TileClicked(SceneTile *tile);
	void SourcesClicked(SceneTile *tile);
	void ShowSources(bool show);
	void Arrange();
	void DrawNext();
	void UpdateStates();
};

/* The four overlays, below the pictures of preview and program. */
class OverlayBar : public QWidget {
	Q_OBJECT

public:
	explicit OverlayBar(Engine *engine, QWidget *parent = nullptr);
	void SetPreview(obs_source_t *scene);

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	Engine *engine;
	OBSWeakSource preview;
	QLabel *title;
	QToolButton *clear;
	std::array<QToolButton *, 4> buttons{};

	void Refresh();
};

} // namespace Live
