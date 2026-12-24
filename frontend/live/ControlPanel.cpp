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

#include "ControlPanel.hpp"
#include "LiveOutputWindow.hpp"
#include "LiveEngine.hpp"
#include "Widgets.hpp"

#include <qt-wrappers.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScreen>
#include <QSpinBox>
#include <QVBoxLayout>

#include "moc_ControlPanel.cpp"

namespace Live {

ControlPanel::ControlPanel(Engine *engine_, QListWidget *scenes_, QWidget *parent)
	: QWidget(parent),
	  engine(engine_),
	  scenes(scenes_)
{
	auto *layout = new QVBoxLayout(this);

	auto *overlayBox = new QGroupBox(tr("Over program"));
	auto *grid = new QGridLayout(overlayBox);
	const QStringList headers = {QString(), tr("Scene"), tr("All"), tr("PGM"), "1", "2", "3", tr("Fade ms")};
	for (int i = 0; i < headers.size(); i++) {
		grid->addWidget(new QLabel(headers[i]), 0, i);
	}
	grid->setColumnStretch(1, 1);
	for (int i = 0; i < kOverlayCount; i++) {
		OverlayRow &row = overlayRows[i];
		row.off = new QPushButton(QString::number(i + 1));
		row.off->setObjectName("liveOverlayNumber");
		row.off->setFixedWidth(34);
		row.off->setContextMenuPolicy(Qt::CustomContextMenu);
		connect(row.off, &QWidget::customContextMenuRequested, this, [this, i](const QPoint &pos) {
			OpenOverlayMenu(engine, i, nullptr, overlayRows[i].off->mapToGlobal(pos));
		});
		row.source = new QLabel();
		row.source->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
		row.all = new QCheckBox();
		row.all->setAccessibleName(tr("Overlay %1 on all outputs").arg(i + 1));
		grid->addWidget(row.off, i + 1, 0);
		grid->addWidget(row.source, i + 1, 1);
		grid->addWidget(row.all, i + 1, 2);
		connect(row.off, &QPushButton::clicked, this, [this, i] { engine->PressOverlay(i, nullptr); });
		connect(row.all, &QCheckBox::clicked, this,
			[this, i](bool on) { engine->SetOverlayDestinations(i, on ? kDestAll : 0); });
		for (int d = 0; d <= kOutputCount; d++) {
			auto *box = new QCheckBox();
			QString name = d == 0 ? tr("program, stream and recording") : tr("output %1").arg(d);
			box->setToolTip(tr("Show overlay %1 on %2").arg(i + 1).arg(name));
			box->setAccessibleName(box->toolTip());
			connect(box, &QCheckBox::clicked, this, [this, i, d](bool on) {
				uint32_t current = engine->OverlayDestinations(i);
				engine->SetOverlayDestinations(i, on ? current | (1u << d) : current & ~(1u << d));
			});
			row.destinations[d] = box;
			grid->addWidget(box, i + 1, 3 + d);
		}
		auto *fade = new QSpinBox();
		fade->setRange(0, 5000);
		fade->setSingleStep(100);
		fade->setValue(engine->OverlayFade(i));
		connect(fade, &QSpinBox::valueChanged, this, [this, i](int ms) { engine->SetOverlayFade(i, ms); });
		grid->addWidget(fade, i + 1, 7);
	}
	auto *clear = new QPushButton(tr("Clear all overlays"));
	connect(clear, &QPushButton::clicked, engine, &Engine::HideAllOverlays);
	grid->addWidget(clear, kOverlayCount + 1, 0, 1, 8);
	layout->addWidget(overlayBox);

	auto *outputBox = new QGroupBox(tr("Screens"));
	auto *outputs = new QGridLayout(outputBox);
	outputs->addWidget(new QLabel(tr("Output")), 0, 0);
	outputs->addWidget(new QLabel(tr("Shows")), 0, 1);
	outputs->addWidget(new QLabel(tr("On display")), 0, 2);
	outputs->setColumnStretch(1, 1);
	outputs->setColumnStretch(2, 1);
	for (int i = 0; i < kOutputCount; i++) {
		OutputRow &row = outputRows[i];
		row.enabled = new QCheckBox(QString::number(i + 1));
		row.feed = new QComboBox();
		row.screen = new QComboBox();
		row.feed->setAccessibleName(tr("Output %1 content").arg(i + 1));
		row.screen->setAccessibleName(tr("Output %1 display").arg(i + 1));
		outputs->addWidget(row.enabled, i + 1, 0);
		outputs->addWidget(row.feed, i + 1, 1);
		outputs->addWidget(row.screen, i + 1, 2);
		connect(row.enabled, &QCheckBox::clicked, this, [this, i] { ApplyOutput(i); });
		connect(row.feed, &QComboBox::activated, this, [this, i] { ApplyOutput(i); });
		connect(row.screen, &QComboBox::activated, this, [this, i] { ApplyOutput(i); });
	}
	layout->addWidget(outputBox);
	layout->addStretch();

	connect(engine, &Engine::OverlaysChanged, this, &ControlPanel::Refresh);
	connect(engine, &Engine::OutputsChanged, this, &ControlPanel::Refresh);
	Refresh();
}

void ControlPanel::Refresh()
{
	refreshing = true;
	for (int i = 0; i < kOverlayCount; i++) {
		OverlayRow &row = overlayRows[i];
		uint32_t destinations = engine->OverlayDestinations(i);
		OBSSource source = engine->OverlaySource(i);
		const OverlayState state = engine->StateOf(i);
		const QString name = source ? QT_UTF8(obs_source_get_name(source)) : tr("Empty");
		row.source->setText(name);
		row.source->setToolTip(name);
		SetOverlayState(row.off, state);
		row.off->setToolTip(state == OverlayState::Active     ? tr("On air. Click to take it off.")
				    : state == OverlayState::Assigned ? tr("Assigned, not on air. Click to show it.")
								      : tr("Right-click to assign a scene."));
		row.off->setAccessibleName(tr("Overlay %1").arg(i + 1) + ". " + row.off->toolTip());
		row.all->setChecked(destinations == kDestAll);
		for (int d = 0; d <= kOutputCount; d++) {
			row.destinations[d]->setChecked((destinations & (1u << d)) != 0);
		}
	}
	for (int i = 0; i < kOutputCount; i++) {
		OutputRow &row = outputRows[i];
		const OutputConfig &config = engine->Output(i);
		row.enabled->setChecked(config.enabled);

		row.feed->clear();
		row.feed->addItem(tr("Program"), QVariantList{int(Feed::Program), QString()});
		row.feed->addItem(tr("Preview"), QVariantList{int(Feed::Preview), QString()});
		row.feed->addItem(tr("Scripture, songs and slides"),
				  QVariantList{int(Feed::Scripture), QString()});
		row.feed->addItem(tr("Timer"), QVariantList{int(Feed::Timer), QString()});
		for (int s = 0; s < scenes->count(); s++) {
			QString scene = scenes->item(s)->text();
			row.feed->addItem(tr("Scene: %1").arg(scene), QVariantList{int(Feed::Scene), scene});
		}
		for (int item = 0; item < row.feed->count(); item++) {
			QVariantList data = row.feed->itemData(item).toList();
			if (data[0].toInt() == int(config.feed) &&
			    (config.feed != Feed::Scene || data[1].toString() == config.scene)) {
				row.feed->setCurrentIndex(item);
			}
		}

		row.screen->clear();
		row.screen->addItem(tr("Window"), QString());
		for (QScreen *screen : QGuiApplication::screens()) {
			QSize size = screen->geometry().size() * screen->devicePixelRatio();
			QString label = QString("%1 (%2×%3)").arg(LiveOutputWindow::ScreenKey(screen)).arg(size.width()).arg(size.height());
			if (screen == QGuiApplication::primaryScreen()) {
				label += tr(", main display");
			}
			row.screen->addItem(label, LiveOutputWindow::ScreenKey(screen));
		}
		int index = row.screen->findData(config.screen);
		if (index < 0) {
			row.screen->addItem(tr("%1 (not connected)").arg(config.screen), config.screen);
			index = row.screen->count() - 1;
		}
		row.screen->setCurrentIndex(index);
	}
	refreshing = false;
}

void ControlPanel::ApplyOutput(int index)
{
	if (refreshing) {
		return;
	}
	const OutputRow &row = outputRows[index];
	OutputConfig config;
	config.enabled = row.enabled->isChecked();
	QVariantList data = row.feed->currentData().toList();
	config.feed = Feed(data[0].toInt());
	config.scene = data[1].toString();
	config.screen = row.screen->currentData().toString();

	bool covers = config.enabled && config.screen == LiveOutputWindow::ScreenKey(QGuiApplication::primaryScreen());
	bool already = engine->Output(index).enabled && engine->Output(index).screen == config.screen;
	if (covers && !already &&
	    QMessageBox::question(this, tr("Cover the main display?"),
				  tr("Output %1 will cover your main display, including these controls. "
				     "Press Escape on it to close it.")
					  .arg(index + 1)) != QMessageBox::Yes) {
		Refresh();
		return;
	}
	engine->SetOutput(index, config);
}

} // namespace Live
