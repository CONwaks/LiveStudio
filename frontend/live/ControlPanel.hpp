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

#include <QWidget>

#include <array>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;

namespace Live {

class Engine;

/* Routing of the overlay channels and the three independent outputs. */
class ControlPanel : public QWidget {
	Q_OBJECT

public:
	ControlPanel(Engine *engine, QListWidget *scenes, QWidget *parent = nullptr);
	void Refresh();

private:
	struct OverlayRow {
		QLabel *source;
		QCheckBox *all;
		std::array<QCheckBox *, 4> destinations;
		QPushButton *off;
	};
	struct OutputRow {
		QCheckBox *enabled;
		QComboBox *feed;
		QComboBox *screen;
	};
	Engine *engine;
	QListWidget *scenes;
	std::array<OverlayRow, 4> overlayRows;
	std::array<OutputRow, 3> outputRows;
	bool refreshing = false;

	void ApplyOutput(int index);
};

} // namespace Live
