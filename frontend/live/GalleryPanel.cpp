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

#include "GalleryPanel.hpp"
#include "LiveEngine.hpp"
#include "Widgets.hpp"

#include <OBSApp.hpp>
#include <components/Multiview.hpp>
#include <utility/display-helpers.hpp>
#include <widgets/OBSBasic.hpp>
#include <qt-wrappers.hpp>

#include <QContextMenuEvent>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSplitter>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "moc_GalleryPanel.cpp"

namespace Live {

static constexpr int kSmallest = 120;
static constexpr int kLargest = 420;
static constexpr int kGap = 6;

SceneTile::SceneTile(GalleryPanel *panel_, int number, obs_source_t *source, int width)
	: QFrame(panel_),
	  panel(panel_),
	  scene(OBSGetWeakRef(source))
{
	setObjectName("liveSceneTile");

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(4, 4, 4, 4);
	layout->setSpacing(3);

	title = new QLabel(QString("%1  %2").arg(number).arg(QT_UTF8(obs_source_get_name(source))));
	title->setToolTip(QT_UTF8(obs_source_get_name(source)));
	auto *header = new QHBoxLayout();
	header->setSpacing(3);
	title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	header->addWidget(title, 1);
	sources = new QToolButton();
	sources->setObjectName("liveSourcesButton");
	sources->setText(tr("Sources"));
	sources->setCheckable(true);
	sources->setToolTip(tr("Show or hide what is in this scene"));
	sources->setAccessibleName(tr("Sources in %1").arg(title->toolTip()));
	connect(sources, &QToolButton::clicked, this, [this] { panel->SourcesClicked(this); });
	header->addWidget(sources);
	layout->addLayout(header);

	display = new OBSQTDisplay(this);
	/* Let clicks on the thumbnail reach the tile. */
	display->setAttribute(Qt::WA_TransparentForMouseEvents);
	connect(display, &OBSQTDisplay::DisplayCreated, this, [this](OBSQTDisplay *created) {
		obs_display_add_draw_callback(created->GetDisplay(), Render, this);
		obs_display_set_background_color(created->GetDisplay(), 0x000000);
	});
	layout->addWidget(display);

	auto *row = new QHBoxLayout();
	row->setSpacing(3);
	for (int i = 0; i < kOverlayCount; i++) {
		auto *button = new QToolButton();
		button->setText(QString::number(i + 1));
		button->setObjectName("liveOverlayNumber");
		button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		button->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(button, &QToolButton::clicked, this, [this, i] {
			OBSSource source = Scene();
			panel->GetEngine()->ToggleOverlay(i, source);
		});
		connect(button, &QToolButton::customContextMenuRequested, this, [this, button, i](const QPoint &pos) {
			OpenOverlayMenu(panel->GetEngine(), i, Scene(), button->mapToGlobal(pos));
		});
		overlayButtons[i] = button;
		row->addWidget(button);
	}
	layout->addLayout(row);
	SetWidth(width);

	obs_source_inc_showing(source);
	UpdateOverlays();
	SetState(false, false);
}

void SceneTile::SetWidth(int width)
{
	setFixedWidth(width + 8);
	display->setFixedSize(width, width * 9 / 16);
}

SceneTile::~SceneTile()
{
	obs_display_remove_draw_callback(display->GetDisplay(), Render, this);
	OBSSource source = Scene();
	if (source) {
		obs_source_dec_showing(source);
	}
}

void SceneTile::DestroyDisplay()
{
	obs_display_remove_draw_callback(display->GetDisplay(), Render, this);
	display->DestroyDisplay();
}

void SceneTile::SetState(bool preview, bool program)
{
	int next = (preview ? 1 : 0) | (program ? 2 : 0);
	if (next == state) {
		return;
	}
	state = next;
	const char *color = program ? "#c8322e" : preview ? "#2f9e5b" : "transparent";
	setStyleSheet(QString("#liveSceneTile { border: 2px solid %1; border-radius: 4px; }").arg(color));
	/* Colour alone is not enough to tell the states apart. */
	setAccessibleDescription(program ? tr("On program") : preview ? tr("In preview") : QString());
}

void SceneTile::SetSourcesOpen(bool open)
{
	sources->setChecked(open);
}

void SceneTile::UpdateOverlays()
{
	OBSSource source = Scene();
	for (int i = 0; i < kOverlayCount; i++) {
		const OverlayState state = panel->GetEngine()->StateOf(i, source);
		QToolButton *button = overlayButtons[i];
		SetOverlayState(button, state);
		const QString now = state == OverlayState::Active     ? tr("On air. Click to take it off.")
				    : state == OverlayState::Assigned ? tr("Assigned, not on air. Click to show it.")
								      : tr("Click to show this scene over the program.");
		button->setToolTip(tr("Overlay %1").arg(i + 1) + "\n" + now + "\n" + tr("Right-click for more."));
		button->setAccessibleName(tr("Overlay %1").arg(i + 1) + ". " + now);
	}
}

void SceneTile::SetDrawing(bool drawing)
{
	if (display->GetDisplay()) {
		obs_display_set_enabled(display->GetDisplay(), drawing);
	}
}

void SceneTile::mousePressEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton) {
		panel->TileClicked(this);
	}
}

void SceneTile::mouseDoubleClickEvent(QMouseEvent *event)
{
	if (event->button() == Qt::LeftButton) {
		emit panel->SceneCut(Scene());
	}
}

void SceneTile::contextMenuEvent(QContextMenuEvent *event)
{
	emit panel->SceneMenu(Scene(), event->globalPos());
}

void SceneTile::Render(void *data, uint32_t cx, uint32_t cy)
{
	auto *tile = static_cast<SceneTile *>(data);
	OBSSource source = OBSGetStrongRef(tile->scene);
	if (!source) {
		return;
	}
	uint32_t width = std::max(obs_source_get_width(source), 1u);
	uint32_t height = std::max(obs_source_get_height(source), 1u);
	int x, y;
	float scale;
	GetScaleAndCenterPos(width, height, cx, cy, x, y, scale);
	startRegion(x, y, int(scale * width), int(scale * height), 0.0f, float(width), 0.0f, float(height));
	obs_source_video_render(source);
	endRegion();
}

/* ------------------------------------------------------------------------- */

GalleryPanel::GalleryPanel(Engine *engine_, QListWidget *scenes_, QWidget *sources)
	: engine(engine_),
	  scenes(scenes_)
{
	config_t *config = App()->GetUserConfig();
	config_set_default_int(config, "LiveStudio", "SceneSize", 208);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(4, 4, 4, 4);
	layout->setSpacing(4);

	auto *bar = new QHBoxLayout();
	auto *add = new QPushButton(tr("Add scene"));
	connect(add, &QPushButton::clicked, this, &GalleryPanel::AddScene);
	size = new QSlider(Qt::Horizontal);
	size->setRange(kSmallest, kLargest);
	size->setValue(int(config_get_int(config, "LiveStudio", "SceneSize")));
	size->setFixedWidth(120);
	size->setAccessibleName(tr("Size of the scenes"));
	size->setToolTip(size->accessibleName());
	bar->addWidget(add);
	bar->addStretch();
	bar->addWidget(new QLabel(tr("Size")));
	bar->addWidget(size);
	layout->addLayout(bar);

	grid = new QWidget();
	gridLayout = new QGridLayout(grid);
	gridLayout->setContentsMargins(0, 0, 0, 0);
	gridLayout->setSpacing(kGap);
	gridLayout->setAlignment(Qt::AlignLeft | Qt::AlignTop);
	scroll = new QScrollArea();
	scroll->setWidgetResizable(true);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setWidget(grid);
	setMinimumSize(kSmallest + 40, 120);

	/* The sources sit beside the scenes, not over them. */
	drawer = new QWidget();
	auto *drawerLayout = new QVBoxLayout(drawer);
	drawerLayout->setContentsMargins(4, 0, 0, 0);
	auto *drawerHeader = new QHBoxLayout();
	drawerTitle = new QLabel();
	drawerTitle->setProperty("class", "text-title");
	drawerTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	auto *close = new QToolButton();
	close->setText("✕");
	close->setToolTip(tr("Hide the sources"));
	close->setAccessibleName(close->toolTip());
	connect(close, &QToolButton::clicked, this, [this] { ShowSources(false); });
	drawerHeader->addWidget(drawerTitle, 1);
	drawerHeader->addWidget(close);
	drawerLayout->addLayout(drawerHeader);
	drawerLayout->addWidget(sources, 1);
	sources->show();
	drawer->setMinimumWidth(220);
	splitter = new QSplitter(Qt::Horizontal);
	splitter->setChildrenCollapsible(false);
	splitter->addWidget(scroll);
	splitter->addWidget(drawer);
	splitter->setStretchFactor(0, 1);
	splitter->setStretchFactor(1, 0);
	splitter->setSizes({1000, 300});
	drawer->hide();
	layout->addWidget(splitter, 1);
	connect(splitter, &QSplitter::splitterMoved, this, [this] { Arrange(); });

	connect(size, &QSlider::valueChanged, this, [this](int value) {
		config_set_int(App()->GetUserConfig(), "LiveStudio", "SceneSize", value);
		for (SceneTile *tile : tiles) {
			tile->SetWidth(value);
		}
		columns = 0;
		Arrange();
	});

	connect(engine, &Engine::OverlaysChanged, this, [this] {
		for (SceneTile *tile : tiles) {
			tile->UpdateOverlays();
		}
	});

	/* Thumbnails take turns drawing so that the cost of the gallery stays
	 * constant no matter how many scenes there are. */
	drawTimer = new QTimer(this);
	connect(drawTimer, &QTimer::timeout, this, &GalleryPanel::DrawNext);
	drawTimer->start(40);
}

void GalleryPanel::Clear()
{
	for (SceneTile *tile : tiles) {
		delete tile;
	}
	tiles.clear();
	columns = 0;
	previewScene = nullptr;
	programScene = nullptr;
}

void GalleryPanel::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	Arrange();
}

void GalleryPanel::Arrange()
{
	const int side = drawer->isHidden() ? 0 : drawer->width() + splitter->handleWidth();
	const int room = width() - side - 12 - scroll->verticalScrollBar()->sizeHint().width();
	const int fit = std::max(1, (room + kGap) / (size->value() + 8 + kGap));
	if (fit == columns) {
		return;
	}
	columns = fit;
	for (int i = 0; i < int(tiles.size()); i++) {
		gridLayout->addWidget(tiles[i], i / columns, i % columns, Qt::AlignLeft | Qt::AlignTop);
	}
}

void GalleryPanel::Rebuild()
{
	const int position = scroll->verticalScrollBar()->value();
	for (SceneTile *tile : tiles) {
		delete tile;
	}
	tiles.clear();
	for (int i = 0; i < scenes->count(); i++) {
		OBSScene item = GetOBSRef<OBSScene>(scenes->item(i));
		if (!item) {
			continue;
		}
		auto *tile = new SceneTile(this, i + 1, obs_scene_get_source(item), size->value());
		tiles.push_back(tile);
	}
	columns = 0;
	Arrange();
	UpdateStates();
	scroll->verticalScrollBar()->setValue(position);
}

void GalleryPanel::SetActive(obs_source_t *preview, obs_source_t *program)
{
	previewScene = preview ? OBSGetWeakRef(preview) : OBSWeakSource();
	programScene = program ? OBSGetWeakRef(program) : OBSWeakSource();
	UpdateStates();
}

void GalleryPanel::UpdateStates()
{
	OBSSource preview = OBSGetStrongRef(previewScene);
	OBSSource program = OBSGetStrongRef(programScene);
	for (SceneTile *tile : tiles) {
		OBSSource source = tile->Scene();
		tile->SetState(source && source == preview, source && source == program);
		tile->SetSourcesOpen(!drawer->isHidden() && source && source == preview);
	}
	if (preview) {
		drawerTitle->setText(tr("Sources in %1").arg(QT_UTF8(obs_source_get_name(preview))));
	}
}

void GalleryPanel::TileClicked(SceneTile *tile)
{
	emit SceneSelected(tile->Scene());
}

void GalleryPanel::SourcesClicked(SceneTile *tile)
{
	OBSSource source = tile->Scene();
	const bool same = source == OBSGetStrongRef(previewScene);
	const bool open = drawer->isHidden() || !same;
	emit SceneSelected(source);
	ShowSources(open);
}

void GalleryPanel::ShowSources(bool show)
{
	drawer->setVisible(show);
	UpdateStates();
	/* Once the splitter has given the scenes their new width. */
	QTimer::singleShot(0, this, [this] {
		columns = 0;
		Arrange();
	});
}

void GalleryPanel::DrawNext()
{
	if (tiles.empty() || !isVisible()) {
		return;
	}
	for (SceneTile *tile : tiles) {
		tile->SetDrawing(false);
	}
	/* Skip thumbnails that are scrolled out of view. */
	for (size_t i = 0; i < tiles.size(); i++) {
		nextTile = (nextTile + 1) % tiles.size();
		if (!tiles[nextTile]->visibleRegion().isEmpty()) {
			tiles[nextTile]->SetDrawing(true);
			return;
		}
	}
}

/* ------------------------------------------------------------------------- */

OverlayBar::OverlayBar(Engine *engine_, QWidget *parent) : QWidget(parent), engine(engine_)
{
	setObjectName("liveOverlayBar");
	setAttribute(Qt::WA_StyledBackground);
	auto *layout = new QHBoxLayout(this);
	/* The top 8 are the gap above the card. */
	layout->setContentsMargins(12, 14, 6, 6);
	layout->setSpacing(6);
	title = new QLabel(tr("Overlays"));
	title->setObjectName("liveSectionLabel");
	layout->addWidget(title);
	for (int i = 0; i < kOverlayCount; i++) {
		auto *button = new QToolButton();
		button->setObjectName("liveOverlayButton");
		button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
		button->setMinimumWidth(34);
		button->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(button, &QToolButton::clicked, this, [this, i] {
			OBSSource scene = OBSGetStrongRef(preview);
			engine->PressOverlay(i, scene);
		});
		connect(button, &QToolButton::customContextMenuRequested, this, [this, button, i](const QPoint &pos) {
			OBSSource scene = OBSGetStrongRef(preview);
			OpenOverlayMenu(engine, i, scene, button->mapToGlobal(pos));
		});
		buttons[i] = button;
		layout->addWidget(button, 1);
	}
	clear = new QToolButton();
	clear->setObjectName("liveOverlayClear");
	clear->setText(tr("Clear all"));
	clear->setToolTip(tr("Take every overlay off. They stay assigned."));
	connect(clear, &QToolButton::clicked, engine, &Engine::HideAllOverlays);
	layout->addWidget(clear);
	connect(engine, &Engine::OverlaysChanged, this, &OverlayBar::Refresh);
	connect(engine, &Engine::OutputsChanged, this, &OverlayBar::Refresh);
	Refresh();
}

void OverlayBar::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	title->setVisible(width() > 460);
	/* The buttons get their widths first. */
	QTimer::singleShot(0, this, &OverlayBar::Refresh);
}

void OverlayBar::SetPreview(obs_source_t *scene)
{
	preview = scene ? OBSGetWeakRef(scene) : OBSWeakSource();
	Refresh();
}

void OverlayBar::Refresh()
{
	OBSSource scene = OBSGetStrongRef(preview);
	const QString previewed = scene ? QT_UTF8(obs_source_get_name(scene)) : tr("the previewed scene");
	bool active = false;
	for (int i = 0; i < kOverlayCount; i++) {
		QToolButton *button = buttons[i];
		OBSSource source = engine->OverlaySource(i);
		const OverlayState state = engine->StateOf(i);
		const QString name = source ? QT_UTF8(obs_source_get_name(source)) : tr("Empty");
		/* Green, and yet nothing to see: say why. */
		const uint32_t places = engine->OverlayPlaces(i);
		const QString place = !source || (places & kDestProgram) ? QString()
				      : places                           ? tr(" · not on Program")
									 : tr(" · shown nowhere");
		const QString sign = state == OverlayState::Active ? "● " : state == OverlayState::Assigned ? "○ " : "";
		/* The name gives way first: the number, and that it cannot be seen, stay readable. */
		const QFontMetrics metrics = button->fontMetrics();
		const QString start = QString("%1%2  ").arg(sign).arg(i + 1);
		const int room = button->width() - 24 - metrics.horizontalAdvance(start);
		const int placeWidth = metrics.horizontalAdvance(place);
		const bool both = room - placeWidth >= 40;
		const QString label = start + metrics.elidedText(name, Qt::ElideRight, both ? room - placeWidth : room) +
				      (both ? place : QString());
		/* A number alone is clearer than a letter and dots. */
		button->setText(button->width() < 76 ? QString::number(i + 1) : QString(label).replace('&', "&&"));
		const QString now =
			state == OverlayState::Active     ? tr("%1 is on air. Click to take it off.").arg(name)
			: state == OverlayState::Assigned ? tr("%1 is assigned, not on air. Click to show it.").arg(name)
							  : tr("Nothing assigned. Click to show %1.").arg(previewed);
		const QString hidden =
			place.isEmpty() ? QString()
					: "\n" + tr("It does not appear on Program. Right-click and choose Show on Program.");
		button->setToolTip(tr("Overlay %1").arg(i + 1) + "\n" + now + hidden + "\n" + tr("Right-click for more."));
		button->setAccessibleName(tr("Overlay %1").arg(i + 1) + ". " + now + hidden);
		SetOverlayState(button, state);
		active |= state == OverlayState::Active;
	}
	clear->setEnabled(active);
}

} // namespace Live
