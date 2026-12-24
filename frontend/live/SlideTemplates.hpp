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

#include <QString>

#include <vector>

class QWidget;

namespace Live {

struct SlideText {
	QString name; /* of the template */
	QString title;
	QString body;
	QString look; /* theme, empty for the one of all slides */
	bool own = false;
};

std::vector<SlideText> SlideTemplates();
bool SaveSlideTemplate(const SlideText &slide);

/* Shows all templates as pictures. False if none was chosen. */
bool ChooseTemplate(QWidget *parent, SlideText *slide);
/* Words and theme of a slide beside a picture of it. */
bool EditSlide(QWidget *parent, const QString &heading, SlideText *slide, const QString &usualLook);

} // namespace Live
