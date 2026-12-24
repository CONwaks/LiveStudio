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

#include <QObject>
#include <QString>

namespace Live {

/* The choices of the Worship Desk, kept in the user's settings. Every change
 * is announced, so a page and the settings window never disagree. */
class Options : public QObject {
	Q_OBJECT

public:
	static Options &Get();

	int Int(const char *key) const;
	bool Bool(const char *key) const;
	QString Text(const char *key) const;
	void SetInt(const char *key, int value);
	void SetBool(const char *key, bool value);
	void SetText(const char *key, const QString &value);

signals:
	void Changed(const QString &key);

private:
	Options();
};

} // namespace Live
