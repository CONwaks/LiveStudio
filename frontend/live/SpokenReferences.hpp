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

#include "ScriptureLibrary.hpp"

#include <QString>

#include <vector>

namespace Live {

/* Bible references as they are said in Yoruba, Igbo and Hausa ("Johanu ori keta
 * ese kerindinlogun"), and in English. `language` is "en", "yo", "ig", "ha" or
 * "mixed". Works with and without tone marks and under-dots. */
std::vector<Detection> ParseSpoken(const QString &text, const QString &language, Reference *context = nullptr);

/* "Next verse" (1) and "previous verse" (-1) in any of these languages. */
int SpokenStep(const QString &text);

} // namespace Live
